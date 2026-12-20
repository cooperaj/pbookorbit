#pragma once

#include "core/readerbook.h"
#include "core/readertime.h"
#include <QDateTime>
#include <QUuid>
#include <QVariantMap>

// Resolve the two local text positions in a verified EPUB. Keep the actual CFIs out of this request.
inline QVariantMap readerPayload(const QString &path, const ReaderTime::Span &span,
                                 const QString &id = QUuid::createUuid().toString(QUuid::WithoutBraces),
                                 bool *noProgress = nullptr)
{
    if (noProgress)
        *noProgress = false;
    if (span.endMs - span.startMs < 10000)
        return {};
    const auto iso = [](qint64 ms) {
        return QDateTime::fromMSecsSinceEpoch(ms).toUTC().toString(Qt::ISODateWithMs);
    };
    QVariantMap body{
        {"sessionId", id},
        {"startedAt", iso(span.startMs)}, {"endedAt", iso(span.endMs)},
        {"durationSeconds", (span.endMs - span.startMs) / 1000},
        {"sessionType", "read"}
    };
    const auto start = readerbook::locate(path, span.startPosition);
    const auto end = readerbook::locate(path, span.endPosition);
    if (start.cfi.isEmpty() || end.cfi.isEmpty())
        return {};
    const int last = qRound(end.percentage * 100);
    const int delta = last - qRound(start.percentage * 100);
    if (delta <= 0 || !ReaderTime::laterText(end.cfi, start.cfi)) {
        if (noProgress)
            *noProgress = true;
        return {};
    }
    body.insert("endProgress", last / 100.0);
    body.insert("progressDelta", delta / 100.0);
    return body;
}
