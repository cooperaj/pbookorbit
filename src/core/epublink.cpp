#include "core/epublink.h"

#include "core/bookfinder.h"
#include "core/database.h"
#include "core/session.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkReply>

namespace {
constexpr qint64 Limit = 16 * 1024 * 1024;
constexpr qint64 Chunk = 64 * 1024;
}

EpubLink::EpubLink(QObject *parent, Session *session, Database *db)
    : QObject(parent), m_session(session), m_db(db)
{
    connect(session, &Session::ended, this, [this] { finish("account"); });
}

EpubLink::~EpubLink()
{
    cancelDownload();
}

void EpubLink::cancelDownload()
{
    if (!m_reply)
        return;
    auto *reply = m_reply.data();
    m_reply = nullptr;
    disconnect(reply, nullptr, this, nullptr);
    reply->deleteLater();
    if (reply->isRunning())
        reply->abort();
}

void EpubLink::finish(const QString &code)
{
    if (!m_running)
        return;
    m_running = false;
    cancelDownload();
    m_file.close();
    emit finished(code);
}

QString EpubLink::invalidReason() const
{
    if (m_owner.isEmpty() || m_session->downloadAccount() != m_owner || m_db->hasEpubSource(m_path))
        return "account";
    const QFileInfo file(m_path);
    if (m_bookId <= 0 || !m_db->bookFiles(m_bookId).contains(m_path) || !file.isFile()
            || file.isSymLink() || file.suffix().toLower() != "epub")
        return "file";
    if (m_size > Limit)
        return "size";
    if (m_size <= 0 || file.size() != m_size)
        return "file";
    return {};
}

void EpubLink::start(int bookId, const QString &path, const QString &owner)
{
    if (!m_path.isNull())
        return;
    m_running = true;
    m_bookId = bookId;
    m_path = path;
    m_owner = owner;
    m_size = QFileInfo(path).size();
    const auto reason = invalidReason();
    if (!reason.isEmpty())
        return finish(reason);
    if (!m_session->online())
        return finish("offline");
    m_hash = bookFileHash(path);
    if (m_hash.isEmpty())
        return finish("file");

    const QPointer<EpubLink> self(this);
    m_session->guardedRequest("GET", QString("/books/%1").arg(bookId), {},
        [self](const QByteArray &data) {
            if (self && self->m_running)
                self->details(data);
        },
        [self](int status, const QString &) {
            if (self)
                self->finish(status ? "metadata" : "offline");
        },
        [self] { return self && self->m_running && self->invalidReason().isEmpty(); });
}

void EpubLink::details(const QByteArray &data)
{
    const auto reason = invalidReason();
    if (!reason.isEmpty())
        return finish(reason);

    const auto book = QJsonDocument::fromJson(data).object();
    const auto files = book.value("files").toArray();
    if ((book.contains("id") && book.value("id").toInt() != m_bookId) || files.isEmpty())
        return finish("metadata");

    QJsonObject match;
    for (const auto &value : files) {
        const auto file = value.toObject();
        if (file.value("fileHash").toString() != m_hash)
            continue;
        if (!match.isEmpty())
            return finish("ambiguous");
        match = file;
    }
    if (match.isEmpty())
        return finish("mismatch");
    m_fileId = match.value("id").toInt();
    if (m_fileId <= 0 || (match.contains("format") && match.value("format").toString().toLower() != "epub"))
        return finish("metadata");
    if (match.contains("sizeBytes") && match.value("sizeBytes").toInteger() != m_size)
        return finish("mismatch");

    const QPointer<EpubLink> self(this);
    m_session->startStream(QString("/books/files/%1/download").arg(m_fileId),
        [self](QNetworkReply *reply) {
            if (self && self->m_running)
                self->compare(reply);
            else {
                reply->abort();
                reply->deleteLater();
            }
        },
        [self](int, const QString &) {
            if (self)
                self->finish(self->m_session->online() ? "download" : "offline");
        },
        [self] { return self && self->m_running && self->invalidReason().isEmpty(); });
}

void EpubLink::compare(QNetworkReply *reply)
{
    m_reply = reply;
    m_file.setFileName(m_path);
    if (!m_file.open(QIODevice::ReadOnly))
        return finish("file");
    reply->setReadBufferSize(Chunk);
    connect(reply, &QNetworkReply::readyRead, this, &EpubLink::consume);
    connect(reply, &QNetworkReply::finished, this, [this] {
        if (m_reply->error() != QNetworkReply::NoError
                || m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            return finish("download");
        const QPointer<EpubLink> self(this);
        consume();
        if (self && self->m_running)
            self->save();
    });
}

void EpubLink::consume()
{
    while (m_reply->bytesAvailable() > 0) {
        if (m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            return finish("download");
        const auto bytes = m_reply->read(Chunk);
        if (bytes.isEmpty() || bytes.size() > m_size - m_file.pos())
            return finish("mismatch");
        if (bytes != m_file.read(bytes.size()))
            return finish("mismatch");
        m_digest.addData(bytes);
    }
}

void EpubLink::save()
{
    const auto reason = invalidReason();
    if (!reason.isEmpty())
        return finish(reason);
    if (m_file.pos() != m_size)
        return finish("mismatch");

    // Reopen by name to catch a file replaced during the comparison.
    m_file.close();
    QCryptographicHash current(QCryptographicHash::Sha256);
    if (!m_file.open(QIODevice::ReadOnly) || !current.addData(&m_file)
            || current.result() != m_digest.result() || bookFileHash(m_path) != m_hash)
        return finish("mismatch");

    const auto sha = QString::fromLatin1(current.result().toHex());
    m_db->transaction([&] {
        m_db->recordEpubSource(m_path, m_owner, m_fileId);
        if (m_db->epubFileId(m_bookId, m_path, m_owner) == m_fileId)
            m_db->saveReaderCheck(m_path, "download", "source", {{"sha256", sha}});
    });
    const bool saved = m_db->epubFileId(m_bookId, m_path, m_owner) == m_fileId
        && m_db->readerCheck(m_path, "download", "source").value("sha256").toString() == sha;
    finish(saved ? "linked" : "database");
}
