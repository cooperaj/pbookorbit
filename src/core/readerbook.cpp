#include "core/readerbook.h"
#include "core/zipreader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtEndian>

namespace readerbook {
namespace {

constexpr int MiB = 1024 * 1024;

// zip::read limits each entry to 64 MiB. Check the same directory first
// for tighter limits on the device, including duplicate names and total work.
bool bounded(const QByteArray &zip)
{
    const auto *bytes = zip.constData();
    const auto u16 = [bytes](int i) { return qFromLittleEndian<quint16>(bytes + i); };
    const auto u32 = [bytes](int i) { return qFromLittleEndian<quint32>(bytes + i); };
    int end = int(zip.size()) - 22;
    while (end >= 0 && end >= zip.size() - 22 - 65535 && u32(end) != 0x06054b50)
        --end;
    if (end < 0 || end + 22 + u16(end + 20) != zip.size() || u32(end + 16) > quint32(end))
        return false;

    const int count = u16(end + 10);
    if (!count || count > 2048)
        return false;
    int at = int(u32(end + 16));
    QSet<QString> seen;
    qint64 unpacked = 0, packed = 0;
    for (int i = 0; i < count; ++i) {
        if (at + 46 > end || u32(at) != 0x02014b50 || (u16(at + 8) & 1)
            || u32(at + 42) >= quint32(end))
            return false;
        const int length = u16(at + 28);
        if (!length || length > 512 || at + 46 + length > end || u32(at + 24) > 4 * MiB)
            return false;
        const auto name = QString::fromUtf8(bytes + at + 46, length);
        if (seen.contains(name))
            return false;
        seen.insert(name);
        packed += u32(at + 20);
        unpacked += u32(at + 24);
        if (packed > zip.size() || unpacked > 32 * MiB)
            return false;
        at += 46 + length + u16(at + 30) + u16(at + 32);
    }
    return at == end;
}

QByteArray entry(const QByteArray &archive, const QString &name)
{
    return zip::read(archive, {name}).value(name);
}

bool safeToken(const QXmlStreamReader &xml)
{
    return !xml.isEntityReference() && (!xml.isDTD() || xml.text().trimmed() == QStringLiteral("<!DOCTYPE html>"));
}

bool localName(const QString &path)
{
    return !path.isEmpty() && !path.startsWith('/') && !path.contains(':') && !path.contains('\\')
        && !path.contains(QChar::Null) && !path.split('/').contains("..") && QDir::cleanPath(path) == path;
}

QStringList readingOrder(const QByteArray &archive)
{
    QXmlStreamReader container(entry(archive, "META-INF/container.xml"));
    QString package;
    while (!container.atEnd()) {
        container.readNext();
        if (!safeToken(container))
            return {};
        if (container.isStartElement() && container.name() == QStringLiteral("rootfile")) {
            if (!package.isEmpty())
                return {};
            package = container.attributes().value("full-path").toString();
            if (!localName(package))
                return {};
        }
    }
    if (container.hasError() || package.isEmpty())
        return {};

    const QString folder = package.left(package.lastIndexOf('/') + 1);
    QXmlStreamReader xml(entry(archive, package));
    QHash<QString, QString> items;
    QStringList order;
    int depth = 0, section = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!safeToken(xml))
            return {};
        if (xml.isEndElement())
            --depth;
        if (!xml.isStartElement())
            continue;
        const auto name = xml.name();
        if (++depth == 1 && name != QStringLiteral("package"))
            return {};
        if (depth == 2) {
            ++section;
            if ((section == 2 && name != QStringLiteral("manifest"))
                || (section == 3 && name != QStringLiteral("spine")))
                return {};
        }
        if (depth != 3)
            continue;
        const auto attrs = xml.attributes();
        if (section == 2 && name == QStringLiteral("item")) {
            const QString id = attrs.value("id").toString();
            if (id.isEmpty() || items.contains(id) || items.size() >= 2048)
                return {};
            QString path;
            if (attrs.value("media-type") == QStringLiteral("application/xhtml+xml")) {
                const auto href = QUrl::fromPercentEncoding(attrs.value("href").toUtf8());
                if (localName(href))
                    path = folder + href;
            }
            items.insert(id, path);
        } else if (section == 3) {
            const auto path = items.value(attrs.value("idref").toString());
            if (name != QStringLiteral("itemref") || path.isEmpty() || order.contains(path) || order.size() >= 512)
                return {};
            order.append(path);
        }
    }
    return xml.hasError() ? QStringList{} : order;
}

struct Progress {
    int total = 0;
    int at = -1;
};

// Element steps are even. The text between two elements has the odd step
// between them. Consecutive Characters tokens can belong to one text node.
bool chapter(const QByteArray &data, const QList<int> &target, const QStringList &assertions,
             int offset, Progress &progress)
{
    QXmlStreamReader xml(data);
    QList<int> steps;
    QStringList ids;
    int depth = 0, children = 0;
    bool body = false, found = false;
    QString text;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!safeToken(xml))
            return false;
        if (xml.isStartElement()) {
            if (++depth > 64 || (depth == 1 && xml.name() != QStringLiteral("html")))
                return false;
            if (depth == 2) {
                ++children;
                body = xml.name() == QStringLiteral("body");
                if (body && (children != 2 || found))
                    return false;
                found |= body;
            }
            if (body) {
                if (!steps.isEmpty())
                    ++steps.last();
                if (!assertions.isEmpty() && depth > 2)
                    ids.append(xml.attributes().value("id").toString());
                steps.append(1);
            }
        } else if (xml.isEndElement()) {
            if (body) {
                if (!assertions.isEmpty() && depth > 2)
                    ids.removeLast();
                steps.removeLast();
                if (steps.isEmpty())
                    body = false;
                else
                    ++steps.last();
            }
            --depth;
        } else if (body && xml.isCharacters()) {
            if (steps == target) {
                for (int i = 0; i < assertions.size(); ++i)
                    if (!assertions[i].isEmpty() && ids.value(i) != assertions[i])
                        return false;
                if (text.isEmpty())
                    progress.at = progress.total;
                text += xml.text();
            }
            progress.total += int(xml.text().size());
        }
    }
    if (!target.isEmpty() && (text.trimmed().isEmpty() || offset > text.size()
                              || (offset < text.size() && text.at(offset).isLowSurrogate())))
        return false;
    return found && !xml.hasError();
}

}

Location locate(const QString &path, const QString &position)
{
    static const QRegularExpression pattern(
        R"(\A(?:pbr:/webkit\?##)?epubcfi\(/6/([1-9][0-9]{0,3})!/4((?:/[1-9][0-9]{0,6}(?:\[[A-Za-z0-9_.:-]+\])?)+)(?::(0|[1-9][0-9]{0,6}))?\)\z)");
    if (position.size() > 512)
        return {};
    const auto match = pattern.match(position);
    if (!match.hasMatch())
        return {};
    const int spine = match.captured(1).toInt();
    const int offset = match.captured(3).toInt();
    const auto parts = match.captured(2).mid(1).split('/');
    QList<int> steps;
    QStringList assertions;
    QString numeric;
    for (const auto &part : parts) {
        const auto bracket = part.indexOf('[');
        const auto number = part.left(bracket);
        const int step = number.toInt();
        const bool last = steps.size() + 1 == parts.size();
        if ((step % 2 == 1) != last)
            return {};
        if (last && bracket >= 0)
            return {}; // text assertions need different validation
        if (!last)
            assertions.append(bracket < 0 ? QString{} : part.mid(bracket + 1, part.size() - bracket - 2));
        numeric += '/' + number;
        steps.append(step);
    }

    if (!position.contains('['))
        assertions.clear();
    QFile file(path);
    if (spine % 2 || !QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)
        || file.size() <= 0 || file.size() > 16 * MiB)
        return {};
    const auto archive = file.read(qMin<qint64>(file.size(), 16 * MiB));
    if (archive.size() != file.size() || !bounded(archive)
        || entry(archive, "mimetype") != "application/epub+zip")
        return {};

    const auto order = readingOrder(archive);
    if (spine / 2 > order.size())
        return {};
    Progress progress;
    for (int i = 0; i < order.size(); ++i) {
        const bool selected = i + 1 == spine / 2;
        if (!chapter(entry(archive, order[i]), selected ? steps : QList<int>{},
                     selected ? assertions : QStringList{}, offset, progress))
            return {};
    }
    if (progress.at < 0 || !progress.total)
        return {};
    const QString cfi = QString("epubcfi(/6/%1!/4%2:%3)").arg(spine).arg(numeric).arg(offset);
    return {cfi, 100.0 * (progress.at + offset) / progress.total};
}

}
