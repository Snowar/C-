#include "IconButton.h"
#include "Icon.h"
#include "Theme.h"

#include <QPainter>

IconButton::IconButton(const QString &iconName, const QString &tooltip, int buttonSize, int iconSize,
                       QWidget *parent)
    : QAbstractButton(parent)
    , m_icon(iconName)
    , m_btnSize(buttonSize)
    , m_iconSize(iconSize)
{
    setToolTip(tooltip);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setFixedSize(buttonSize, buttonSize);
    setAttribute(Qt::WA_Hover, true);
}

void IconButton::setIconName(const QString &name, const QString &checkedName)
{
    m_icon = name;
    m_checkedIcon = checkedName;
    update();
}

void IconButton::setIconSize(int size)
{
    m_iconSize = size;
    update();
}

void IconButton::setButtonSize(int size)
{
    m_btnSize = size;
    setFixedSize(size, size);
    update();
}

void IconButton::setVariant(Variant v)
{
    m_variant = v;
    update();
}

void IconButton::setAccentBackground(bool on)
{
    m_accentBg = on;
    update();
}

void IconButton::setCornerRadius(int radius)
{
    m_radius = radius;
    update();
}

void IconButton::setIconColorOverride(const QColor &on, const QColor &off)
{
    m_hasColorOverride = true;
    m_onColor = on;
    m_offColor = off;
    update();
}

QSize IconButton::sizeHint() const
{
    return QSize(m_btnSize, m_btnSize);
}

void IconButton::enterEvent(QEnterEvent *event)
{
    QAbstractButton::enterEvent(event);
    update();
}

void IconButton::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    update();
}

void IconButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();

    const bool hover = underMouse() || (isDown() && !isCheckable());
    const bool chk = isChecked();
    QColor bg(Qt::transparent);
    QColor fg = c.subText;

    switch (m_variant) {
    case Variant::Solid:
        bg = (hover || isDown()) ? c.accentHover : c.accent;
        fg = c.onAccent;
        break;
    case Variant::DangerHover:
        if (hover || isDown()) {
            bg = c.danger;
            fg = QColor(Qt::white);
        } else {
            fg = c.subText;
        }
        break;
    case Variant::Ghost:
    default:
        if (chk) {
            bg = m_accentBg ? c.accent : c.accentSoft;
            fg = m_accentBg ? c.onAccent : c.accent;
            if (hover && m_accentBg)
                bg = c.accentHover;
        } else if (hover) {
            bg = c.hover;
            fg = c.text;
        }
        break;
    }

    if (!isEnabled())
        fg = c.muted;

    if (m_hasColorOverride) {
        if (chk)
            fg = m_onColor;
        else if (!hover)
            fg = m_offColor;
    }

    if (bg.alpha() > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        const QRectF r = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        const qreal rad = (m_radius < 0) ? r.height() / 2.0 : qreal(m_radius);
        p.drawRoundedRect(r, rad, rad);
    }

    const QString iconName = (chk && !m_checkedIcon.isEmpty()) ? m_checkedIcon : m_icon;
    const QPixmap pm = Icon::pixmap(iconName, fg, m_iconSize, devicePixelRatioF());
    const qreal x = (width() - m_iconSize) / 2.0;
    const qreal y = (height() - m_iconSize) / 2.0;
    p.drawPixmap(QPointF(x, y), pm);
}
