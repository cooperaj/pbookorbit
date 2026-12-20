#include "core/readertime.h"

#include <QRegularExpression>

// The caller verifies the edition and resolves the offsets before upload.
// Accept only numeric paths to a text node, as reported by readerdevice.
bool ReaderTime::textPosition(const QString &position)
{
    static const QRegularExpression cfi(
        R"(\Aepubcfi\(/6/([1-9][0-9]{0,3})!/4((?:/[1-9][0-9]{0,6})+)(?::(?:0|[1-9][0-9]{0,6}))?\)\z)");
    if (position.size() > 512)
        return false;
    const auto match = cfi.match(position);
    if (!match.hasMatch() || match.captured(1).toInt() % 2)
        return false;
    const auto steps = match.captured(2).mid(1).split('/');
    for (int i = 0; i < steps.size(); ++i) {
        const bool text = steps.at(i).toInt() % 2 == 1;
        if (text != (i == steps.size() - 1))
            return false;
    }
    return true;
}

// Compare numeric device CFIs from one EPUB. Uploads also verify the file and resolve both endpoints.
// Compare spine, child steps and text offset numerically. A valid text
// node ends in an odd step, so neither path can be the other's ancestor.
bool ReaderTime::laterText(const QString &local, const QString &remote)
{
    if (!ReaderTime::textPosition(local) || !ReaderTime::textPosition(remote))
        return false;
    static const QRegularExpression number("[0-9]+");
    auto here = number.globalMatch(local);
    auto there = number.globalMatch(remote);
    while (here.hasNext() && there.hasNext()) {
        const int a = here.next().captured().toInt();
        const int b = there.next().captured().toInt();
        if (a != b)
            return a > b;
    }
    return false;
}

std::optional<ReaderTime::Span> ReaderTime::observe(qint64 utcMs, qint64 awakeMs, bool active,
                                                   const QString &position)
{
    constexpr qint64 maxGapMs = 15000;
    constexpr qint64 maxDriftMs = 500;
    const bool valid = utcMs >= 0 && awakeMs >= 0 && textPosition(position);
    std::optional<Span> ended;
    if (m_span) {
        bool continuous = false;
        if (valid && utcMs >= m_span->endMs && awakeMs >= m_awakeMs) {
            const auto elapsed = utcMs - m_span->endMs;
            const auto awake = awakeMs - m_awakeMs;
            continuous = elapsed <= maxGapMs && awake <= maxGapMs
                      && qAbs(elapsed - awake) <= maxDriftMs;
        }

        // The firmware often saves the page only on losing focus. Use that
        // position, but stop the clock at the last confirmed active sample.
        if (continuous) {
            m_span->endPosition = position;
            if (active)
                m_span->endMs = utcMs;
        }
        if (!continuous || !active) {
            if (m_span->endMs > m_span->startMs)
                ended = m_span;
            m_span.reset();
        }
    }

    if (valid && active && !m_span)
        m_span = Span{utcMs, utcMs, position, position};
    m_awakeMs = awakeMs;
    return ended;
}
