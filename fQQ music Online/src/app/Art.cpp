#include "Art.h"
#include "Icon.h"

#include <QFontMetrics>
#include <QLinearGradient>
#include <QPainterPath>
#include <cmath>

namespace Art {

namespace {

struct CoverStyle {
    const char *seed;
    const char *c1;
    const char *c2;
    const char *icon;
};

// 与内容语义严格对应的封面配色/图标：不再出现“夏日微风是紫色、初雪是普通音符”
const CoverStyle kCoverStyles[] = {
    {"demo:01", "#4CC3FF", "#2B6DE0", "snow"},        // 初雪
    {"demo:02", "#7B2CF5", "#E839A0", "disc"},        // 霓虹夜行
    {"demo:03", "#23D5AB", "#1593E6", "wind"},        // 夏日微风
    {"demo:04", "#3A389E", "#8B5CF6", "moon"},        // 星河入梦
    {"demo:05", "#C68642", "#6B3E1E", "coffee"},      // 旧巷咖啡
    {"demo:06", "#00C6FF", "#0061FF", "wave"},        // 电子微光
    {"playlist:daily", "#FF7A45", "#E0364B", "disc"},      // 每日推荐
    {"playlist:quiet", "#5C7CFA", "#3B2C8C", "moon"},      // 安静时刻
    {"playlist:night", "#9B30FF", "#3B0CA8", "flame"},     // 深夜律动
    {"playlist:focus", "#1CB5BD", "#1F4E8C", "headphones"},// 专注心流
    {"radio:study", "#4C6EF5", "#364FC7", "lyrics"},       // 深夜书房 FM
    {"radio:commute", "#FF922B", "#E8590C", "radio"},      // 通勤节拍 FM
    {"radio:cafe", "#C98A4B", "#7B4B22", "coffee"},        // 周末咖啡馆 FM
    {"radio:morning", "#F59F00", "#F76707", "sun"},        // 清晨唤醒 FM
};

} // namespace

void paintSnowflake(QPainter *p, const QPointF &c, qreal r, const QColor &color, qreal lineWidth)
{
    if (!p || r <= 0.5)
        return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setPen(QPen(color, lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    for (int i = 0; i < 6; ++i) {
        const qreal a = i * M_PI / 3.0 - M_PI_2;
        const QPointF tip(c.x() + std::cos(a) * r, c.y() + std::sin(a) * r);
        p->drawLine(c, tip);
        // 两组向尖端斜前方伸出的侧枝（与主枝约成 50°）
        for (const qreal frac : {0.52, 0.78}) {
            const QPointF base(c.x() + std::cos(a) * r * frac, c.y() + std::sin(a) * r * frac);
            const qreal br = r * (frac < 0.6 ? 0.28 : 0.21);
            for (const qreal spread : {-0.88, 0.88}) {
                const QPointF tipB(base.x() + std::cos(a + spread) * br,
                                   base.y() + std::sin(a + spread) * br);
                p->drawLine(base, tipB);
            }
        }
    }
    p->restore();
}

void paintCover(QPainter *p, const QRectF &rect, qreal radius, const QString &seed, const QString &iconName)
{
    if (!p || rect.width() <= 1 || rect.height() <= 1)
        return;

    bool matched = false;
    QColor c1, c2;
    QString icon = iconName.isEmpty() ? QStringLiteral("note") : iconName;
    for (const CoverStyle &st : kCoverStyles) {
        if (seed == QLatin1String(st.seed)) {
            c1 = QColor(st.c1);
            c2 = QColor(st.c2);
            if (iconName.isEmpty())
                icon = QLatin1String(st.icon);
            matched = true;
            break;
        }
    }
    if (!matched) {
        const uint h = qHash(seed.isEmpty() ? QStringLiteral("snowar") : seed);
        const int hue1 = int(h % 360);
        const int hue2 = int((hue1 + 35 + (h >> 8) % 70) % 360);
        c1 = QColor::fromHsl(hue1, 150, 152);
        c2 = QColor::fromHsl(hue2, 175, 92);
    }

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);
    p->setClipPath(clip);

    QLinearGradient g(rect.topLeft(), rect.bottomRight());
    g.setColorAt(0.0, c1);
    g.setColorAt(1.0, c2);
    p->fillRect(rect, g);

    // 装饰圆
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(255, 255, 255, 26));
    const qreal rw = rect.width();
    const qreal rh = rect.height();
    p->drawEllipse(QPointF(rect.right() - rw * 0.12, rect.top() + rh * 0.10), rw * 0.46, rw * 0.46);
    p->setBrush(QColor(255, 255, 255, 18));
    p->drawEllipse(QPointF(rect.left() + rw * 0.08, rect.bottom() + rh * 0.02), rw * 0.38, rw * 0.38);

    // 冰雪主题封面额外撒几枚小雪花点缀
    if (icon == QLatin1String("snow")) {
        paintSnowflake(p, QPointF(rect.left() + rw * 0.22, rect.top() + rh * 0.24), rw * 0.08,
                       QColor(255, 255, 255, 95), qMax(0.8, rw * 0.012));
        paintSnowflake(p, QPointF(rect.right() - rw * 0.2, rect.bottom() - rh * 0.24), rw * 0.11,
                       QColor(255, 255, 255, 110), qMax(0.8, rw * 0.014));
        paintSnowflake(p, QPointF(rect.left() + rw * 0.28, rect.bottom() - rh * 0.18), rw * 0.06,
                       QColor(255, 255, 255, 75), qMax(0.8, rw * 0.01));
    }

    // 中央图标（与曲目/歌单风格对应）
    const qreal iconSide = qMin(rw, rh) * 0.44;
    const qreal dpr = p->device() ? p->device()->devicePixelRatioF() : 2.0;
    const QPixmap ic = Icon::pixmap(icon, QColor(255, 255, 255), qRound(iconSide), dpr);
    const QRectF target(rect.center().x() - iconSide / 2.0, rect.center().y() - iconSide / 2.0,
                        iconSide, iconSide);
    p->setOpacity(0.95);
    p->drawPixmap(target, ic, QRectF(0, 0, ic.width(), ic.height()));
    p->setOpacity(1.0);

    p->restore();
}

QPixmap coverPixmap(const QString &seed, int logicalSize, qreal dpr)
{
    if (dpr <= 0.0)
        dpr = 2.0;
    const int px = qMax(1, qRound(logicalSize * dpr));
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    paintCover(&p, QRectF(0, 0, px, px), px * 0.22, seed);
    p.end();
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QPixmap snowLogoPixmap(int logicalSize, qreal dpr)
{
    if (dpr <= 0.0)
        dpr = 2.0;
    const int px = qMax(2, qRound(logicalSize * dpr));
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r(0.5, 0.5, px - 1.0, px - 1.0);
    QPainterPath clip;
    clip.addRoundedRect(r, px * 0.26, px * 0.26);
    p.setClipPath(clip);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0.0, QColor(QStringLiteral("#4ECBFF")));
    g.setColorAt(0.55, QColor(QStringLiteral("#3B8EF0")));
    g.setColorAt(1.0, QColor(QStringLiteral("#2C5FE3")));
    p.fillRect(r, g);
    paintSnowflake(&p, r.center(), px * 0.34, QColor(255, 255, 255, 245), px * 0.058);
    p.end();
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QIcon appIcon()
{
    QIcon ic;
    ic.addPixmap(snowLogoPixmap(64, 2.0));
    ic.addPixmap(snowLogoPixmap(32, 2.0));
    ic.addPixmap(snowLogoPixmap(20, 2.0));
    return ic;
}

} // namespace Art

namespace Util {

QString formatTime(int ms)
{
    if (ms < 0)
        ms = 0;
    const int totalSec = ms / 1000;
    const int s = totalSec % 60;
    const int m = (totalSec / 60) % 60;
    const int h = totalSec / 3600;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
}

QString elide(const QString &text, const QFont &font, int width)
{
    if (width <= 0)
        return QString();
    const QFontMetrics fm(font);
    return fm.elidedText(text, Qt::ElideRight, width);
}

} // namespace Util
