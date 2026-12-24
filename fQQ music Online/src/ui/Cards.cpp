#include "Cards.h"

#include "Art.h"
#include "Icon.h"
#include "OnlineMusic.h"
#include "Theme.h"

#include <QEnterEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

// ---------------------------------------------------------------- CoverWidget

CoverWidget::CoverWidget(int size, QWidget *parent)
    : QWidget(parent)
    , m_size(size)
{
    setFixedSize(size, size);
    connect(&OnlineMusic::inst(), &OnlineMusic::coverReady, this, [this](const QString &u) {
        if (!m_coverUrl.isEmpty() && u == m_coverUrl)
            update();
    });
}

void CoverWidget::setSeed(const QString &seed)
{
    if (m_seed == seed)
        return;
    m_seed = seed;
    update();
}

void CoverWidget::setCoverUrl(const QString &url)
{
    if (m_coverUrl == url)
        return;
    m_coverUrl = url;
    if (!url.isEmpty())
        OnlineMusic::inst().ensureCover(url);
    update();
}

void CoverWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = qMax<qreal>(8.0, width() * 0.18);

    if (!m_coverUrl.isEmpty()) {
        OnlineMusic::inst().ensureCover(m_coverUrl);
        const QPixmap pm = OnlineMusic::inst().coverPixmap(m_coverUrl);
        if (!pm.isNull()) {
            p.setClipPath([](const QRectF &rr, qreal rad) { QPainterPath pp; pp.addRoundedRect(rr, rad, rad); return pp; }(r, radius));
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawPixmap(r, pm, QRectF(0, 0, pm.width(), pm.height()));
            return;
        }
        // 封面尚在下载：继续画下面的占位渐变封面
    }
    if (m_seed.isEmpty() && m_coverUrl.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(c.card);
        p.drawRoundedRect(r, radius, radius);
        const QPixmap pm = Icon::pixmap(QStringLiteral("note"), c.muted, int(width() * 0.42), devicePixelRatioF());
        const int s = int(width() * 0.42);
        p.drawPixmap(QPointF((width() - s) / 2.0, (height() - s) / 2.0), pm);
        return;
    }
    Art::paintCover(&p, r, radius, m_seed);
}

// -------------------------------------------------------------- PlaylistCard

PlaylistCard::PlaylistCard(const QString &title, const QString &subtitle, const QString &seed, QWidget *parent)
    : QAbstractButton(parent)
    , m_title(title)
    , m_subtitle(subtitle)
    , m_seed(seed)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMinimumSize(150, 172);
    connect(&OnlineMusic::inst(), &OnlineMusic::coverReady, this, [this](const QString &u) {
        if (!m_coverUrl.isEmpty() && u == m_coverUrl)
            update();
    });
}

void PlaylistCard::setCoverUrl(const QString &url)
{
    if (m_coverUrl == url)
        return;
    m_coverUrl = url;
    if (!url.isEmpty())
        OnlineMusic::inst().ensureCover(url);
    update();
}

void PlaylistCard::setTitle(const QString &text)
{
    if (m_title == text)
        return;
    m_title = text;
    update();
}

void PlaylistCard::setSubtitle(const QString &text)
{
    if (m_subtitle == text)
        return;
    m_subtitle = text;
    update();
}

void PlaylistCard::enterEvent(QEnterEvent *event)
{
    QAbstractButton::enterEvent(event);
    m_hover = true;
    update();
}

void PlaylistCard::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    m_hover = false;
    update();
}

void PlaylistCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();
    const qreal dpr = devicePixelRatioF();
    const int W = width();
    const int H = height();
    const int textBlock = 52;
    const int side = qMax(60, qMin(W, H - textBlock));
    const QRectF coverRect(0, 0, side, side);
    const QRectF cover = coverRect.adjusted(1, 1, -1, -1);

    QPixmap realCover = m_coverUrl.isEmpty() ? QPixmap() : OnlineMusic::inst().coverPixmap(m_coverUrl);
    if (!m_coverUrl.isEmpty())
        OnlineMusic::inst().ensureCover(m_coverUrl);
    if (!realCover.isNull()) {
        p.save();
        QPainterPath cp;
        cp.addRoundedRect(cover, 14, 14);
        p.setClipPath(cp);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawPixmap(cover, realCover, QRectF(0, 0, realCover.width(), realCover.height()));
        p.restore();
    } else {
        Art::paintCover(&p, cover, 14, m_seed);
    }

    // hover 遮罩 + 播放圆钮
    if (m_hover || isDown()) {
        QPainterPath path;
        path.addRoundedRect(cover, 14, 14);
        p.setClipPath(path);
        p.fillRect(cover, QColor(0, 0, 0, 46));
        p.setClipping(false);

        const qreal br = 21.0;
        const QPointF bc(cover.right() - br - 10, cover.bottom() - br - 10);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 235));
        p.drawEllipse(bc, br, br);
        const QPixmap pm = Icon::pixmap(QStringLiteral("play"), QColor(20, 22, 28), 18, dpr);
        p.drawPixmap(QPointF(bc.x() - 9, bc.y() - 9), pm);
    }

    // 标题
    QFont tf = font();
    tf.setPixelSize(14);
    tf.setBold(true);
    p.setFont(tf);
    p.setPen(m_hover ? c.accent : c.text);
    p.drawText(QRectF(2, side + 10, W - 4, 20), Qt::AlignVCenter | Qt::AlignLeft,
               Util::elide(m_title, tf, W - 4));

    // 副标题
    QFont sf = font();
    sf.setPixelSize(12);
    p.setFont(sf);
    p.setPen(c.subText);
    p.drawText(QRectF(2, side + 31, W - 4, 18), Qt::AlignVCenter | Qt::AlignLeft,
               Util::elide(m_subtitle, sf, W - 4));
}

// ---------------------------------------------------------------- RadioCard

RadioCard::RadioCard(const QString &title, const QString &desc, const QString &seed, int songCount,
                     QWidget *parent)
    : QAbstractButton(parent)
    , m_title(title)
    , m_desc(desc)
    , m_seed(seed)
    , m_songCount(songCount)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(96);
}

void RadioCard::setNowPlaying(bool on, bool playing)
{
    if (m_now == on && m_playing == playing)
        return;
    m_now = on;
    m_playing = playing;
    update();
}

void RadioCard::setSongCount(int count)
{
    if (m_songCount == count)
        return;
    m_songCount = qMax(0, count);
    update();
}

void RadioCard::enterEvent(QEnterEvent *event)
{
    QAbstractButton::enterEvent(event);
    m_hover = true;
    update();
}

void RadioCard::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    m_hover = false;
    update();
}

void RadioCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();
    const qreal dpr = devicePixelRatioF();
    const int W = width();
    const int H = height();

    // 卡片底
    const QRectF bg = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(m_now ? c.accent : c.border, m_now ? 1.4 : 1.0));
    p.setBrush(m_now ? c.accentSoft : (m_hover ? c.cardHover : Qt::transparent));
    p.drawRoundedRect(bg, 14, 14);

    // 封面图标
    const QRectF cover(20, (H - 64) / 2.0, 64, 64);
    Art::paintCover(&p, cover, 16, m_seed);

    // 文本
    const int tx = 100;
    const int rightReserve = 96;
    QFont tf = font();
    tf.setPixelSize(16);
    tf.setBold(true);
    p.setFont(tf);
    p.setPen(m_now ? c.accent : c.text);
    p.drawText(QRectF(tx, 18, W - tx - rightReserve, 24), Qt::AlignVCenter | Qt::AlignLeft,
               Util::elide(m_title, tf, W - tx - rightReserve));

    QFont sf = font();
    sf.setPixelSize(12);
    p.setFont(sf);
    p.setPen(c.subText);
    p.drawText(QRectF(tx, 44, W - tx - rightReserve, 20), Qt::AlignVCenter | Qt::AlignLeft,
               Util::elide(m_desc, sf, W - tx - rightReserve));

    p.setPen(c.muted);
    p.drawText(QRectF(tx, 66, W - tx - rightReserve, 18), Qt::AlignVCenter | Qt::AlignLeft,
               m_songCount > 0 ? QStringLiteral("%1 首候选 · 自动续播").arg(m_songCount) : QStringLiteral("点击随机开播 · 自动续播"));

    // 右侧播放钮
    const qreal br = 20.0;
    const QPointF bc(W - 46, H / 2.0);
    p.setPen(Qt::NoPen);
    p.setBrush(m_now ? c.accent : (m_hover ? c.accent : c.accentSoft));
    p.drawEllipse(bc, br, br);
    const bool showPause = m_now && m_playing;
    const QPixmap pm = Icon::pixmap(showPause ? QStringLiteral("pause") : QStringLiteral("play"),
                                    (m_now || m_hover) ? c.onAccent : c.accent, 17, dpr);
    p.drawPixmap(QPointF(bc.x() - 8.5, bc.y() - 8.5), pm);
}

// -------------------------------------------------------------- BannerWidget

BannerWidget::BannerWidget(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(180);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(34, 22, 34, 22);
    lay->setSpacing(6);

    auto *tagRow = new QHBoxLayout;
    m_tag = new QLabel(QStringLiteral("每日精选 · DAILY MIX"), this);
    m_tag->setStyleSheet(QStringLiteral(
        "color: rgba(255,255,255,0.94); background: rgba(255,255,255,0.18);"
        " border-radius: 11px; padding: 4px 12px; font-size: 11px; font-weight: 600;"));
    tagRow->addWidget(m_tag);
    tagRow->addStretch(1);
    lay->addLayout(tagRow);

    m_title = new QLabel(QStringLiteral("今日好歌，为你开场的旋律"), this);
    m_title->setStyleSheet(QStringLiteral("color: #ffffff; font-size: 25px; font-weight: 700;"));
    lay->addWidget(m_title);

    m_sub = new QLabel(QStringLiteral("精选旋律，一键开启聆听"), this);
    m_sub->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.86); font-size: 13px;"));
    lay->addWidget(m_sub);

    lay->addStretch(1);
    auto *btnRow = new QHBoxLayout;
    m_playBtn = new QPushButton(QStringLiteral("▶  立即播放"), this);
    m_playBtn->setObjectName(QStringLiteral("BannerButton"));
    m_playBtn->setCursor(Qt::PointingHandCursor);
    m_playBtn->setFocusPolicy(Qt::NoFocus);
    btnRow->addWidget(m_playBtn);
    btnRow->addStretch(1);
    lay->addLayout(btnRow);

    connect(m_playBtn, &QPushButton::clicked, this, &BannerWidget::playAllClicked);
}

void BannerWidget::setTitle(const QString &text)
{
    m_title->setText(text);
}

void BannerWidget::setSubtitle(const QString &text)
{
    m_sub->setText(text);
}

void BannerWidget::setPlayEnabled(bool enabled)
{
    m_playBtn->setEnabled(enabled);
}

void BannerWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    QLinearGradient g(r.topLeft(), r.bottomRight());
    if (c.snow) {
        // 雪主题 Banner：深邃冰雪渐变（固定亮度保证白字对比度）+ 极光色偏
        const int h = qMax(0, c.accent.hslHue());
        QColor c1 = QColor::fromHsl((h + 360) % 360, 158, c.dark ? 68 : 82);
        QColor c2 = QColor::fromHsl((h + 26) % 360, 176, c.dark ? 108 : 122);
        g.setColorAt(0.0, c1);
        g.setColorAt(1.0, c2);
    } else {
        QColor c1 = c.accent.darker(118);
        QColor c2 = c.accentHover.darker(152);
        c2 = QColor::fromHsl((qMax(0, c2.hslHue()) + 28) % 360, qMin(255, c2.hslSaturation() + 15), c2.lightness());
        g.setColorAt(0.0, c1);
        g.setColorAt(0.55, c.accent.darker(132));
        g.setColorAt(1.0, c2);
    }

    QPainterPath clip;
    clip.addRoundedRect(r, 18, 18);
    p.save();
    p.setClipPath(clip);
    p.fillRect(r, g);

    if (c.snow) {
        // 底部柔和雪丘（两层半透明白弧）
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 22));
        p.drawEllipse(QPointF(r.right() - 190, r.bottom() + 120), 230, 150);
        p.setBrush(QColor(255, 255, 255, 28));
        p.drawEllipse(QPointF(r.right() - 20, r.bottom() + 95), 190, 125);

        // 飘落的六角雪花群（大中小错落）
        struct Flake { qreal fx, fy, r, alpha; };
        const Flake flakes[] = {
            {0.68, 0.30, 34, 90}, {0.83, 0.24, 52, 72}, {0.93, 0.48, 26, 85},
            {0.76, 0.64, 24, 95}, {0.60, 0.72, 15, 105}, {0.89, 0.78, 30, 80},
            {0.56, 0.22, 14, 95}, {0.97, 0.20, 16, 100}, {0.71, 0.88, 14, 110},
            {0.47, 0.42, 10, 75}, {0.86, 0.50, 18, 105}, {0.95, 0.90, 16, 95},
        };
        for (const Flake &f : flakes) {
            const qreal x = r.left() + r.width() * f.fx;
            const qreal y = r.top() + r.height() * f.fy;
            Art::paintSnowflake(&p, QPointF(x, y), f.r * (r.height() / 180.0),
                                QColor(255, 255, 255, int(f.alpha)), f.r > 24 ? 1.6 : 1.2);
        }
    } else {
        // 经典主题：右侧唱片光晕 + 少量呼应 Snowar 的细雪点缀
        const QPointF dc(r.right() - 150, r.center().y() + 8);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 20));
        p.drawEllipse(dc, 112, 112);
        p.setBrush(QColor(255, 255, 255, 24));
        p.drawEllipse(dc, 84, 84);
        p.setBrush(QColor(255, 255, 255, 28));
        p.drawEllipse(dc, 58, 58);
        p.setBrush(QColor(255, 255, 255, 42));
        p.drawEllipse(dc, 14, 14);
        Art::paintSnowflake(&p, QPointF(r.right() - 272, r.top() + 34), 14, QColor(255, 255, 255, 70), 1.1);
        Art::paintSnowflake(&p, QPointF(r.right() - 46, r.top() + 42), 11, QColor(255, 255, 255, 80), 1.1);
    }
    p.restore();
}
