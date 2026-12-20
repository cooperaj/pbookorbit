#pragma once

#include <QHash>
#include <QString>

namespace readerdevice {

struct Snapshot {
    QString profile;
    QString position;
    bool reader = false;
    bool active = false;
    qint64 suspendMs = -1;
    QString issue = {};
    qint64 utcMs = -1;
    qint64 awakeMs = -1;
};

QString handlerStatus(const QString &path);
QString issueMessage(const QString &issue);
// Change hints only. Verify each candidate with readEpub before syncing.
QHash<QString, QString> libraryPositions(QString *issue);
Snapshot readEpub(const QString &path);

}
