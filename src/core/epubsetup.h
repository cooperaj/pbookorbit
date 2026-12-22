#pragma once

#include <QString>

// The root is the device's internal storage, e.g. /mnt/ext1.
class EpubSetup
{
public:
    explicit EpubSetup(const QString &root);

    // Installs only the executable. Does not enable the EPUB association.
    QString ensureHandler() const;

    // status() also reports on-missing for a configured but absent handler.
    QString status() const;
    QString setEnabled(bool enable);

private:
    QString m_root;
};
