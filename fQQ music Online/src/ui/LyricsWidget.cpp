#include "LyricsWidget.h"

#include "Art.h"
#include "Icon.h"
#include "LyricPaint.h"
#include "Theme.h"

#include <QFontMetricsF>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPropertyAnimation>

namespace {
constexpr qreal kLineHeight = 54.0;
constexpr qreal kFadeHeight = 56.0;
constexpr qreal kActiveFontPx = 19.0;
}

LyricsWidget::LyricsWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumHeight(180);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_anim = new QPropertyAnimation(this, "scrollPos", this);
    m_anim->setDuration(340);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    m_placeholder = QStringLiteral("暂无歌词");
}

void LyricsWidget::setScrollPos(qreal v)
{
    m_scroll = v;
    update();
}

qreal LyricsWidget::centerY() const
{
    return height() * 0.46;
}

void LyricsWidget::setLyrics(const Lyrics &lyrics)
{
    m_anim->stop();
    m_lyrics = lyrics;
    m_hasLyrics = !lyrics.isEmpty();
    m_current = -1;
    m_timeMs = 0;
    m_scroll = 0.0;
    setCursor(m_hasLyrics ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void LyricsWidget::setPlaceholder(const QString &text)
{
    m_placeholder = text;
    update();
}

void LyricsWidget::setPosition(qint64 ms)
{
    if (!m_hasLyrics)
        return;
    m_timeMs = ms;
    const int idx = m_lyrics.indexAt(ms);
    const int target = idx < 0 ? 0 : idx;
    if (target != m_current) {
        m_current = target;
        m_anim->stop();
        m_anim->setStartValue(m_scroll);
        m_anim->setEndValue(qreal(target));
        m_anim->start();
    }
    update(); // 逐字进度随每次位置更新刷新
}

int LyricsWidget::lineAtY(qreal y) const
{
    if (!m_hasLyrics)
        return -1;
    const int idx = qRound(m_scroll + (y - centerY()) / kLineHeight);
    return qBound(0, idx, m_lyrics.count() - 1);
}

void LyricsWidget::mousePressEvent(QMouseEvent *event)
{
    if (!m_hasLyrics || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const int idx = lineAtY(event->position().y());
    if (idx >= 0 && idx < m_lyrics.count())
        emit lineSeekRequested(m_lyrics.line(idx).timeMs);
    event->accept();
}

void LyricsWidget::paintActiveLine(QPainter &p, const LyricLine &line, qreal y, qreal W) const
{
    const ThemePalette &c = ThemeManager::inst().palette();

    QFont f = font();
    f.setPixelSize(int(kActiveFontPx));
    f.setBold(true);
    const QFontMetricsF fm(f);
    const qreal availW = W - 48.0;
    const qreal fullW = fm.horizontalAdvance(line.text);
    const bool elided = fullW > availW;
    const QString shown = elided ? Util::elide(line.text, f, int(availW)) : line.text;
    const qreal totalW = fm.horizontalAdvance(shown);
    const qreal x0 = (W - totalW) / 2.0;
    const qreal yBase = y + (kLineHeight - fm.height()) / 2.0 + fm.ascent();

    // 行级回退用的行区间：本行起点 → 下一行起点（最多 8 秒）
    const int lineIdx = m_current < 0 ? 0 : m_current;
    int lineEnd = line.timeMs + 6000;
    if (lineIdx + 1 < m_lyrics.count())
        lineEnd = m_lyrics.line(lineIdx + 1).timeMs;
    lineEnd = qMin(lineEnd, line.timeMs + 8000);
    if (lineEnd <= line.timeMs)
        lineEnd = line.timeMs + 6000;

    qreal filled = LyricPaint::filledWidthPx(f, line.text, line.words, line.timeMs, lineEnd, m_timeMs);
    if (elided && fullW > 0.0)
        filled = totalW * (filled / fullW); // 超长行按比例映射（近似）
    filled = qBound<qreal>(0.0, filled, totalW);

    p.setFont(f);
    // 1) 整行先画“未唱到”的灰色底
    p.setPen(c.subText);
    p.drawText(QPointF(x0, yBase), shown);
    // 2) 再把左侧已唱到的部分裁剪出来，用主题色叠画
    if (filled > 0.5) {
        p.save();
        p.setClipRect(QRectF(x0, y, filled + 0.75, kLineHeight));
        p.setPen(c.accent);
        p.drawText(QPointF(x0, yBase), shown);
        p.restore();
    }
}

void LyricsWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();
    const qreal W = width();
    const qreal H = height();

    if (!m_hasLyrics) {
        const QPixmap pm = Icon::pixmap(QStringLiteral("lyrics"), c.muted, 34, devicePixelRatioF());
        p.setOpacity(0.65);
        p.drawPixmap(QPointF(W / 2.0 - 17, H / 2.0 - 66), pm);
        p.setOpacity(1.0);

        QFont f = font();
        f.setPixelSize(14);
        p.setFont(f);
        p.setPen(c.muted);
        p.drawText(QRectF(40, H / 2.0 - 18, W - 80, 90), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   m_placeholder);
        return;
    }

    p.setClipRect(rect());
    const qreal cy = centerY();
    const qreal scroll = m_scroll;
    const int active = m_current < 0 ? 0 : m_current;

    const int first = qMax(0, int(scroll) - 3);
    const int last = qMin(m_lyrics.count() - 1, int(scroll) + 3 + int(H / kLineHeight));
    for (int i = first; i <= last; ++i) {
        const qreal y = cy - kLineHeight / 2.0 + (i - scroll) * kLineHeight;
        if (y + kLineHeight < -kFadeHeight || y > H + kFadeHeight)
            continue;

        const LyricLine &line = m_lyrics.line(i);
        if (i == active) {
            paintActiveLine(p, line, y, W);
            continue;
        }

        QFont f = font();
        f.setPixelSize(15);
        p.setFont(f);
        QColor col = c.subText;
        const qreal dist = qAbs(qreal(i - active));
        col.setAlphaF(qBound(0.28, 1.0 - dist * 0.22, 1.0));
        p.setPen(col);
        p.drawText(QRectF(24, y, W - 48, kLineHeight), Qt::AlignCenter,
                   Util::elide(line.text, f, int(W - 48)));
    }

    // 上下与页面底色融合的渐隐
    QLinearGradient top(0, 0, 0, kFadeHeight);
    top.setColorAt(0.0, c.surface);
    QColor clearCol = c.surface;
    clearCol.setAlpha(0);
    top.setColorAt(1.0, clearCol);
    p.fillRect(QRectF(0, 0, W, kFadeHeight), top);

    QLinearGradient bottom(0, H - kFadeHeight, 0, H);
    bottom.setColorAt(0.0, clearCol);
    bottom.setColorAt(1.0, c.surface);
    p.fillRect(QRectF(0, H - kFadeHeight, W, kFadeHeight), bottom);
}
