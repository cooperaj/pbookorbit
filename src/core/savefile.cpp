#include "core/savefile.h"

#include <QCoreApplication>
#include <QSaveFile>

QString saveFile(const QString &path, const QByteArray &bytes)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
        return QString();
    return QCoreApplication::translate("saveFile", "Can't write %1: %2").arg(path, file.errorString());
}
