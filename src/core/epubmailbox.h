#pragma once

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <unistd.h>

// The InkPad mounts /var in RAM and links /tmp to /var/tmp. Only the
// trusted parent may be an alias. Never follow a handler-created symlink.
inline QString epubMailbox(const QString &dir, const QString &root = QStringLiteral("/tmp"))
{
    static const QRegularExpression name(R"(\Apbo-epub-[A-Za-z0-9]{6}\z)");
    const QFileInfo info(dir);
    if (!name.match(info.fileName()).hasMatch() || dir != root + '/' + info.fileName()
            || info.isSymLink() || !info.isDir() || info.ownerId() != geteuid()
            || (info.permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup
                                   | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther)))
        return {};
    const auto parent = QDir(root).canonicalPath();
    const auto canonical = info.canonicalFilePath();
    if (parent.isEmpty() || canonical != parent + '/' + info.fileName())
        return {};
    return canonical;
}
