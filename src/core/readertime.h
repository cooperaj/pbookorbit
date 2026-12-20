#pragma once

#include <QString>
#include <optional>

// One instance per book and profile. Supply UTC and CLOCK_MONOTONIC
// milliseconds from the same observation. No time is inferred across gaps.
class ReaderTime
{
public:
    struct Span {
        qint64 startMs;
        qint64 endMs;
        QString startPosition;
        QString endPosition;
    };

    static bool laterText(const QString &local, const QString &remote);
    static bool textPosition(const QString &position);

    // If a late save belongs to the preceding session, never count it twice.
    bool hasMeasuredInterval() const { return m_span && m_span->endMs - m_span->startMs >= 10000; }
    void rebase(const QString &position)
    {
        if (m_span)
            m_span->startPosition = m_span->endPosition = position;
    }

    std::optional<Span> observe(qint64 utcMs, qint64 awakeMs, bool active, const QString &position);

private:
    std::optional<Span> m_span;
    qint64 m_awakeMs = 0;
};
