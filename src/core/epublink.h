#pragma once

#include <QCryptographicHash>
#include <QFile>
#include <QObject>
#include <QPointer>

class Database;
class QNetworkReply;
class Session;

// One explicit selection of an already registered EPUB. Never writes the file.
class EpubLink : public QObject
{
    Q_OBJECT
public:
    EpubLink(QObject *parent, Session *session, Database *db);
    ~EpubLink() override;
    void start(int bookId, const QString &path, const QString &owner);

signals:
    void finished(const QString &code);

private:
    QString invalidReason() const;
    void details(const QByteArray &data);
    void compare(QNetworkReply *reply);
    void consume();
    void save();
    void cancelDownload();
    void finish(const QString &code);

    Session *m_session;
    Database *m_db;
    int m_bookId = -1;
    int m_fileId = -1;
    QString m_owner, m_path, m_hash;
    qint64 m_size = 0;
    bool m_running = false;
    QFile m_file;
    QPointer<QNetworkReply> m_reply;
    QCryptographicHash m_digest{QCryptographicHash::Sha256};
};
