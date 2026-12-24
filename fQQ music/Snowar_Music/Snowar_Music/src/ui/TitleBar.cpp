#include "TitleBar.h"

#include "Art.h"
#include "Icon.h"
#include "IconButton.h"
#include "Theme.h"
#include "ThemePopup.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("TitleBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(64);

    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(20, 0, 12, 0);
    lay->setSpacing(6);

    // Logo
    auto *logo = new QLabel(this);
    logo->setPixmap(Art::snowLogoPixmap(32, 2.0));
    logo->setFixedSize(34, 34);
    lay->addWidget(logo);
    lay->addSpacing(4);

    auto *brand = new QLabel(QStringLiteral("Snowar"), this);
    brand->setObjectName(QStringLiteral("BrandName"));
    lay->addWidget(brand);

    auto *brandTag = new QLabel(QStringLiteral("MUSIC"), this);
    brandTag->setObjectName(QStringLiteral("BrandTag"));
    lay->addWidget(brandTag);

    lay->addStretch(1);

    // 搜索框（回车触发联网+本地搜索）
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("SearchBox"));
    m_search->setPlaceholderText(QStringLiteral("搜索歌曲、歌手、专辑…"));
    m_search->setFixedSize(320, 36);
    m_search->setClearButtonEnabled(true);
    m_searchAction = m_search->addAction(Icon::icon(QStringLiteral("search"), ThemeManager::inst().palette().subText, 17),
                                         QLineEdit::LeadingPosition);
    connect(m_search, &QLineEdit::returnPressed, this, [this]() {
        const QString kw = m_search->text().trimmed();
        if (!kw.isEmpty())
            emit searchRequested(kw);
    });
    lay->addWidget(m_search);

    lay->addSpacing(10);

    // 窗口按钮
    m_themeBtn = new IconButton(QStringLiteral("palette"), QStringLiteral("换肤"), 36, 19, this);
    m_minBtn = new IconButton(QStringLiteral("minimize"), QStringLiteral("最小化"), 36, 18, this);
    m_maxBtn = new IconButton(QStringLiteral("maximize"), QStringLiteral("最大化"), 36, 17, this);
    m_closeBtn = new IconButton(QStringLiteral("close"), QStringLiteral("关闭"), 36, 18, this);
    m_closeBtn->setVariant(IconButton::Variant::DangerHover);

    lay->addWidget(m_themeBtn);
    lay->addSpacing(4);
    lay->addWidget(m_minBtn);
    lay->addWidget(m_maxBtn);
    lay->addWidget(m_closeBtn);

    connect(m_themeBtn, &QAbstractButton::clicked, this, &TitleBar::showThemePopup);
    connect(m_minBtn, &QAbstractButton::clicked, this, &TitleBar::minimizeRequested);
    connect(m_maxBtn, &QAbstractButton::clicked, this, &TitleBar::maximizeToggleRequested);
    connect(m_closeBtn, &QAbstractButton::clicked, this, &TitleBar::closeRequested);
}

void TitleBar::setMaximized(bool on)
{
    if (m_maximized == on)
        return;
    m_maximized = on;
    m_maxBtn->setIconName(on ? QStringLiteral("restore") : QStringLiteral("maximize"));
    m_maxBtn->setToolTip(on ? QStringLiteral("还原") : QStringLiteral("最大化"));
}

void TitleBar::refreshTheme()
{
    if (m_searchAction) {
        m_searchAction->setIcon(Icon::icon(QStringLiteral("search"), ThemeManager::inst().palette().subText, 17));
    }
    update();
}

void TitleBar::showThemePopup()
{
    if (!m_themePopup)
        m_themePopup = new ThemePopup(this);
    const QPoint br = m_themeBtn->mapToGlobal(QPoint(m_themeBtn->width(), m_themeBtn->height() + 8));
    m_themePopup->popupAt(QPoint(br.x() - m_themePopup->width() + 6, br.y()));
}

void TitleBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressed = true;
        emit dragStarted(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pressed) {
        emit dragMoved(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void TitleBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_pressed && event->button() == Qt::LeftButton) {
        m_pressed = false;
        emit dragFinished();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressed = false;
        emit dragFinished();
        emit maximizeToggleRequested();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
