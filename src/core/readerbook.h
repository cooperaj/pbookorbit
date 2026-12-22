#pragma once

#include <QString>

namespace readerbook {

struct Location {
    QString cfi;
    double percentage = -1;
    QString issue = {};
    QString rangeEnd = {};
};

// Validates element IDs and returns a numeric text CFI within one EPUB. Callers must establish edition
// identity separately. Percentage estimates the fraction of body text read.
Location locate(const QString &path, const QString &position);

}
