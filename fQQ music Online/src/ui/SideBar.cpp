#include "SideBar.h"

#include "Icon.h"
#include "Theme.h"

#include <QEnterEvent>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

// ----------------------------------------------------------------- NavButton

NavButton::NavButton(const QString &iconName, const QString &text, QWidget *parent)
    : QAbstractButton(parent)
    , m_icon(iconName)
    , m_text(text)
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover, true);
    setFixedHeight(44);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setToolTip(QString());
}

void NavButton::enterEvent(QEnterEvent *event)
{
    QAbstractButton::enterEvent(event);
    m_hover = true;
    update();
}

void NavButton::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    m_hover = false;
    update();
}

void NavButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();
    const qreal dpr = devicePixelRatioF();
    const bool chk = isChecked();

    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (chk) {
        p.setPen(Qt::NoPen);
        p.setBrush(c.accentSoft);
        p.drawRoundedRect(r, 10, 10);
        // 左侧高亮指示条
        p.setBrush(c.accent);
        p.drawRoundedRect(QRectF(0, height() / 2.0 - 10, 3.5, 20), 1.75, 1.75);
    } else if (m_hover) {
        p.setPen(Qt::NoPen);
        p.setBrush(c.hover);
        p.drawRoundedRect(r, 10, 10);
    }

    const QColor iconColor = chk ? c.accent : (m_hover ? c.text : c.subText);
    const QPixmap pm = Icon::pixmap(m_icon, iconColor, 19, dpr);
    p.drawPixmap(QPointF(18, height() / 2.0 - 9.5), pm);

    QFont f = font();
    f.setPixelSize(14);
    f.setBold(chk);
    p.setFont(f);
    p.setPen(chk ? c.accent : (m_hover ? c.text : c.subText));
    p.drawText(QRectF(48, 0, width() - 56, height()), Qt::AlignVCenter | Qt::AlignLeft, m_text);
}

// -------------------------------------------------------------------- SideBar

SideBar::SideBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SideBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(188);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(12, 16, 12, 12);
    lay->setSpacing(4);

    addSection(QStringLiteral("在线音乐"));
    NavButton *nav0 = addItem(QStringLiteral("home"), QStringLiteral("推荐"), 0);
    NavButton *nav1 = addItem(QStringLiteral("radio"), QStringLiteral("电台"), 1);
    NavButton *nav2 = addItem(QStringLiteral("disc"), QStringLiteral("音乐馆"), 2);

    lay->addSpacing(10);
    addSection(QStringLiteral("我的音乐"));
    NavButton *nav3 = addItem(QStringLiteral("download"), QStringLiteral("本地下载"), 3);
    NavButton *nav4 = addItem(QStringLiteral("heart"), QStringLiteral("我的收藏"), 4);
    NavButton *nav5 = addItem(QStringLiteral("clock"), QStringLiteral("播放记录"), 5);

    Q_UNUSED(nav0);
    Q_UNUSED(nav1);
    Q_UNUSED(nav2);
    Q_UNUSED(nav3);
    Q_UNUSED(nav4);
    Q_UNUSED(nav5);

    lay->addStretch(1);

    auto *footer = new QLabel(QStringLiteral("Snowar Music · v1.0\nQt 6 / C++17 · 本地优先"), this);
    footer->setProperty("role", "muted");
    footer->setWordWrap(true);
    footer->setContentsMargins(8, 0, 0, 4);
    lay->addWidget(footer);
}

void SideBar::addSection(const QString &text)
{
    auto *label = new QLabel(text, this);
    label->setProperty("role", "muted");
    label->setContentsMargins(10, 6, 0, 4);
    static_cast<QVBoxLayout *>(layout())->addWidget(label);
}

NavButton *SideBar::addItem(const QString &iconName, const QString &text, int index)
{
    auto *btn = new NavButton(iconName, text, this);
    connect(btn, &QAbstractButton::clicked, this, [this, index]() { emit navRequested(index); });
    static_cast<QVBoxLayout *>(layout())->addWidget(btn);
    m_buttons.append(btn);
    return btn;
}

void SideBar::setCurrentIndex(int index)
{
    m_current = index;
    for (int i = 0; i < m_buttons.size(); ++i)
        m_buttons.at(i)->setChecked(i == index);
}
