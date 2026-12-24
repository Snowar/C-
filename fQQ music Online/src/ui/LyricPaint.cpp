#include "LyricPaint.h"

#include <QFontMetricsF>

namespace LyricPaint {

qreal filledWidthPx(const QFont &font, const QString &text, const QList<LyricWord> &words,
                    int lineStartMs, int lineEndMs, qint64 ms)
{
    const QFontMetricsF fm(font);
    const qreal totalW = fm.horizontalAdvance(text);
    if (totalW <= 0.0)
        return 0.0;

    if (!words.isEmpty()) {
        qreal acc = 0.0;
        for (const LyricWord &w : words) {
            const qreal ww = fm.horizontalAdvance(w.text);
            if (ms >= qint64(w.timeMs) + qint64(w.durationMs)) {
                acc += ww; // 该字已唱完
                continue;
            }
            if (ms <= w.timeMs)
                break; // 还没到这个字
            const qreal frac = double(ms - w.timeMs) / double(qMax(1, w.durationMs));
            acc += ww * qBound(0.0, frac, 1.0); // 正在唱这个字：字内渐变
            break;
        }
        return qBound<qreal>(0.0, acc, totalW);
    }

    const double span = qMax(1, lineEndMs - lineStartMs);
    const double frac = qBound(0.0, double(ms - lineStartMs) / span, 1.0);
    return totalW * frac;
}

} // namespace LyricPaint
