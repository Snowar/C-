#include "SeekSlider.h"
#include "Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

namespace {
constexpr qreal kMargin = 7.0; // 两侧给 handle 留出的空间
}

SeekSlider::SeekSlider(Qt::Orientation orientation, QWidget *parent)
    : QSlider(orientation, parent)
{
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    setRange(0, 0);
    if (orientation == Qt::Horizontal)
        setFixedHeight(22);
    else
        setFixedWidth(22);
}

QRectF SeekSlider::grooveRect() const
{
    if (orientation() == Qt::Horizontal) {
        const qreal h = 4.0;
        return QRectF(kMargin, (height() - h) / 2.0, qMax(0.0, width() - 2 * kMargin), h);
    }
    const qreal w = 4.0;
    return QRectF((width() - w) / 2.0, kMargin, w, qMax(0.0, height() - 2 * kMargin));
}

int SeekSlider::valueFromPos(const QPoint &pos) const
{
    const QRectF g = grooveRect();
    const int span = qMax(1, maximum() - minimum());
    if (orientation() == Qt::Horizontal) {
        if (g.width() <= 0)
            return minimum();
        const qreal ratio = qBound(0.0, (pos.x() - g.left()) / g.width(), 1.0);
        return minimum() + qRound(ratio * span);
    }
    if (g.height() <= 0)
        return minimum();
    const qreal ratio = qBound(0.0, (g.bottom() - pos.y()) / g.height(), 1.0);
    return minimum() + qRound(ratio * span);
}

void SeekSlider::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();

    if (!isEnabled())
        p.setOpacity(0.45);

    const QRectF g = grooveRect();
    const qreal rad = (orientation() == Qt::Horizontal ? g.height() : g.width()) / 2.0;

    // 轨道
    p.setPen(Qt::NoPen);
    p.setBrush(c.scroll);
    p.drawRoundedRect(g, rad, rad);

    const int span = qMax(1, maximum() - minimum());
    const qreal ratio = qBound(0.0, double(value() - minimum()) / double(span), 1.0);

    // 已播放/已调节部分
    if (ratio > 0.0) {
        QRectF fill = g;
        if (orientation() == Qt::Horizontal)
            fill.setWidth(qMax(rad * 2.0, g.width() * ratio));
        else
            fill.setTop(g.bottom() - qMax(rad * 2.0, g.height() * ratio));
        p.setBrush(c.accent);
        p.drawRoundedRect(fill, rad, rad);
    }

    // 滑块圆点
    const qreal hr = (m_hover || m_dragging) ? 6.5 : 5.0;
    QPointF center;
    if (orientation() == Qt::Horizontal)
        center = QPointF(g.left() + g.width() * ratio, g.center().y());
    else
        center = QPointF(g.center().x(), g.bottom() - g.height() * ratio);

    if (m_hover || m_dragging) {
        QColor halo = c.accent;
        halo.setAlpha(m_dragging ? 70 : 45);
        p.setBrush(halo);
        p.setPen(Qt::NoPen);
        p.drawEllipse(center, hr + 4.0, hr + 4.0);
    }
    p.setBrush(c.accent);
    p.setPen(Qt::NoPen);
    p.drawEllipse(center, hr, hr);
}

void SeekSlider::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || maximum() <= minimum()) {
        event->ignore();
        return;
    }
    m_dragging = true;
    setValue(valueFromPos(event->pos()));
    update();
    event->accept();
}

void SeekSlider::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging) {
        event->ignore();
        return;
    }
    setValue(valueFromPos(event->pos()));
    update();
    event->accept();
}

void SeekSlider::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_dragging || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    m_dragging = false;
    setValue(valueFromPos(event->pos()));
    update();
    emit seekRequested(value());
    event->accept();
}

void SeekSlider::wheelEvent(QWheelEvent *event)
{
    event->ignore(); // 滚轮不改变进度/音量，避免误触
}

void SeekSlider::enterEvent(QEnterEvent *event)
{
    QSlider::enterEvent(event);
    m_hover = true;
    update();
}

void SeekSlider::leaveEvent(QEvent *event)
{
    QSlider::leaveEvent(event);
    m_hover = false;
    update();
}
