#include "ThemePopup.h"

#include "Art.h"
#include "Theme.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace {

// 主题小色卡：底色渐变到主色；雪主题额外画一枚小雪花，雪的主题一眼可辨
QPixmap swatch(const ThemePalette &p)
{
    QPixmap pm(44, 44);
    pm.fill(Qt::transparent);
    QPainter pr(&pm);
    pr.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r(1.5, 1.5, 41, 41);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0.0, p.bg);
    g.setColorAt(1.0, p.snow ? QColor(QStringLiteral("#5EC2FF")).lighter(112) : p.accent);
    if (p.snow)
        g.setColorAt(1.0, p.accent);
    pr.setBrush(g);
    pr.setPen(QPen(p.border, 2));
    pr.drawRoundedRect(r, 9, 9);
    pr.setPen(Qt::NoPen);
    pr.setBrush(p.snow ? p.accent : p.accent);
    pr.drawEllipse(QPointF(22, 22), p.snow ? 14.0 : 8.5, p.snow ? 14.0 : 8.5);
    if (p.snow)
        Art::paintSnowflake(&pr, QPointF(22, 22), 10.5, QColor(255, 255, 255, 240), 1.4);
    pr.end();
    pm.setDevicePixelRatio(2.0);
    return pm;
}

QPixmap wallpaperThumb(const QString &file)
{
    QPixmap pm(44, 44);
    pm.fill(Qt::transparent);
    QPixmap src(file);
    QPainter pr(&pm);
    pr.setRenderHint(QPainter::Antialiasing, true);
    if (!src.isNull()) {
        QPainterPath path;
        path.addRoundedRect(QRectF(1.5, 1.5, 41, 41), 9, 9);
        pr.setClipPath(path);
        QPixmap scaled = src.scaled(41, 41, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        pr.drawPixmap(1.5 + (41.0 - scaled.width()) / 2.0, 1.5 + (41.0 - scaled.height()) / 2.0, scaled);
        pr.setClipping(false);
        pr.setBrush(Qt::NoBrush);
        pr.setPen(QPen(QColor(255, 255, 255, 90), 2));
        pr.drawRoundedRect(QRectF(1.5, 1.5, 41, 41), 9, 9);
    } else {
        QLinearGradient g(0, 0, 44, 44);
        g.setColorAt(0.0, QColor(QStringLiteral("#4ECBFF")));
        g.setColorAt(1.0, QColor(QStringLiteral("#8B5CF6")));
        pr.setBrush(g);
        pr.setPen(Qt::NoPen);
        pr.drawRoundedRect(QRectF(1.5, 1.5, 41, 41), 9, 9);
        Art::paintSnowflake(&pr, QPointF(22, 22), 11, QColor(255, 255, 255, 235), 1.4);
    }
    pr.end();
    pm.setDevicePixelRatio(2.0);
    return pm;
}

} // namespace

ThemePopup::ThemePopup(QWidget *parent)
    : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setObjectName(QStringLiteral("ThemePanel"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedWidth(304);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->setSpacing(6);

    auto *title = new QLabel(QStringLiteral("外观主题 · Snowar"), this);
    title->setProperty("role", "sub");
    outer->addWidget(title);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("ThemeScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setMinimumHeight(370);
    m_scroll->setMaximumHeight(520);

    auto *body = new QWidget(m_scroll);
    body->setObjectName(QStringLiteral("ThemeScrollBody"));
    auto *lay = new QVBoxLayout(body);
    lay->setContentsMargins(2, 2, 2, 2);
    lay->setSpacing(4);

    auto addSection = [lay, body](const QString &text) {
        auto *lb = new QLabel(text, body);
        lb->setProperty("role", "muted");
        lb->setContentsMargins(4, 6, 0, 2);
        lay->addWidget(lb);
    };

    auto addThemeButtons = [this, lay, body](int from, int to) {
        const auto &themes = ThemeManager::inst().themes();
        for (int i = from; i < to && i < themes.size(); ++i) {
            const ThemePalette &p = themes.at(i);
            auto *btn = new QPushButton(body);
            btn->setObjectName(QStringLiteral("ThemeOption"));
            btn->setCheckable(true);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setFocusPolicy(Qt::NoFocus);
            btn->setIcon(QIcon(swatch(p)));
            btn->setIconSize(QSize(22, 22));
            btn->setText(QStringLiteral("%1  ·  %2").arg(p.name, p.tagline));
            btn->setFixedHeight(42);
            btn->setStyleSheet(QStringLiteral("font-size: 12px;"));
            connect(btn, &QPushButton::clicked, this, [i]() {
                ThemeManager::inst().setThemeIndex(i);
            });
            lay->addWidget(btn);
            m_themeButtons.append(btn);
        }
    };

    addSection(QStringLiteral("经典配色"));
    addThemeButtons(0, 5);

    addSection(QStringLiteral("雪之主题 · Snowar"));
    addThemeButtons(5, int(ThemeManager::inst().themes().size()));

    m_scroll->setWidget(body);
    outer->addWidget(m_scroll);

    // 自定义外观主题区固定在弹层底部，无需滚动即可看到和使用
    auto *sep = new QFrame(this);
    sep->setFixedHeight(1);
    sep->setStyleSheet(QStringLiteral("background: rgba(128,150,180,0.25); border: none; margin: 2px 0;"));
    outer->addWidget(sep);

    auto *customTitle = new QLabel(QStringLiteral("自定义外观主题"), this);
    customTitle->setProperty("role", "sub");
    outer->addWidget(customTitle);

    m_customCard = new QPushButton(this);
    m_customCard->setObjectName(QStringLiteral("ThemeOption"));
    m_customCard->setCheckable(true);
    m_customCard->setCursor(Qt::PointingHandCursor);
    m_customCard->setFocusPolicy(Qt::NoFocus);
    m_customCard->setText(QStringLiteral("自定义壁纸 · 自动匹配配色"));
    m_customCard->setFixedHeight(44);
    m_customCard->setToolTip(QStringLiteral("选择或上传一张图片作为页面背景，主色、强调色、文字与按钮配色根据图片自动匹配"));
    connect(m_customCard, &QPushButton::clicked, this, [this]() {
        if (QFileInfo::exists(ThemeManager::inst().customWallpaperFile()))
            ThemeManager::inst().applyCustomWallpaper(ThemeManager::inst().customWallpaperFile());
        else
            chooseWallpaper();
    });
    outer->addWidget(m_customCard);

    auto *btnRow = new QHBoxLayout;
    btnRow->setContentsMargins(2, 2, 2, 0);
    btnRow->setSpacing(8);
    auto *pickBtn = new QPushButton(QStringLiteral("选择背景图…"), this);
    pickBtn->setObjectName(QStringLiteral("GhostButton"));
    pickBtn->setCursor(Qt::PointingHandCursor);
    pickBtn->setFixedHeight(34);
    pickBtn->setStyleSheet(QStringLiteral("font-size: 12px; border-radius: 10px; padding: 4px 10px;"));
    connect(pickBtn, &QPushButton::clicked, this, &ThemePopup::chooseWallpaper);
    btnRow->addWidget(pickBtn, 1);

    m_revertBtn = new QPushButton(QStringLiteral("恢复之前主题"), this);
    m_revertBtn->setObjectName(QStringLiteral("GhostButton"));
    m_revertBtn->setCursor(Qt::PointingHandCursor);
    m_revertBtn->setFixedHeight(34);
    m_revertBtn->setStyleSheet(QStringLiteral("font-size: 12px; border-radius: 10px; padding: 4px 10px;"));
    connect(m_revertBtn, &QPushButton::clicked, this, &ThemePopup::revertWallpaper);
    btnRow->addWidget(m_revertBtn, 1);
    outer->addLayout(btnRow);

    connect(&ThemeManager::inst(), &ThemeManager::themeChanged, this, &ThemePopup::syncChecked);
    syncChecked();
    adjustSize();
}

void ThemePopup::chooseWallpaper()
{
    // 记住最近一套非自定义主题，便于“恢复之前主题”一键回到换壁纸前的外观
    if (!ThemeManager::inst().isCustomActive())
        QSettings().setValue(QStringLiteral("ui/lastNormalTheme"), ThemeManager::inst().currentKey());

    const QString startDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    // 注意：不能传 this（Qt::Popup）作父窗口——模态文件框打开时 Qt 会先关闭父弹层，
    // 原生文件框会因属主窗口被隐藏而瞬间关闭。传 nullptr 使其成为独立顶层对话框。
    const QString path = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("选择背景图片（自定义外观主题）"), startDir,
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.webp *.bmp);;所有文件 (*.*)"));
    if (path.isEmpty())
        return;
    QString err;
    if (!ThemeManager::inst().applyCustomWallpaper(path, &err)) {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("无法应用背景图片"), err, QMessageBox::NoButton, nullptr);
        QPushButton *ok = box.addButton(QStringLiteral("确定"), QMessageBox::AcceptRole);
        box.setDefaultButton(ok);
        box.exec();
        return;
    }
    close();
}

void ThemePopup::revertWallpaper()
{
    QSettings st;
    const QString last = st.value(QStringLiteral("ui/lastNormalTheme"), QStringLiteral("snow-frost")).toString();
    ThemeManager::inst().setTheme(last.isEmpty() ? QStringLiteral("aurora") : last);
    close();
}

void ThemePopup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();
    QColor bg = c.card;
    bg.setAlpha(255); // 弹层自身保持不透明，壁纸透过主窗口即可，避免弹层文字透底
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(c.border, 1.0));
    p.setBrush(bg);
    p.drawRoundedRect(r, 14, 14);
}

void ThemePopup::syncChecked()
{
    const QString cur = ThemeManager::inst().currentKey();
    const auto &themes = ThemeManager::inst().themes();
    for (int i = 0; i < m_themeButtons.size() && i < themes.size(); ++i)
        m_themeButtons.at(i)->setChecked(themes.at(i).key == cur);
    if (m_customCard) {
        m_customCard->setChecked(ThemeManager::inst().isCustomActive());
        m_customCard->setIcon(QIcon(wallpaperThumb(ThemeManager::inst().customWallpaperFile())));
        m_customCard->setIconSize(QSize(22, 22));
    }
    if (m_revertBtn)
        m_revertBtn->setVisible(ThemeManager::inst().isCustomActive());
    adjustSize();
}

void ThemePopup::popupAt(const QPoint &globalTopLeft)
{
    QScreen *scr = QGuiApplication::screenAt(globalTopLeft);
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    if (scr)
        m_scroll->setMinimumHeight(qBound(230, int(scr->availableGeometry().height() * 0.34), 370));
        m_scroll->setMaximumHeight(qBound(260, int(scr->availableGeometry().height() * 0.52), 520));
    adjustSize();
    QPoint pos = globalTopLeft;
    if (scr) {
        const QRect avail = scr->availableGeometry();
        if (pos.x() + width() > avail.right())
            pos.setX(avail.right() - width());
        if (pos.y() + height() > avail.bottom())
            pos.setY(globalTopLeft.y() - height() - 46);
        if (pos.x() < avail.left())
            pos.setX(avail.left());
        if (pos.y() < avail.top())
            pos.setY(avail.top());
    }
    move(pos);
    show();
}
