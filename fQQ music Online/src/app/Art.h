#ifndef SNOWAR_ART_H
#define SNOWAR_ART_H

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QRectF>
#include <QString>

// 程序化封面：已知曲目/歌单/电台用专属曲风配色与图标，其余按 seed 哈希出渐变色
namespace Art {

void paintCover(QPainter *p, const QRectF &rect, qreal radius, const QString &seed,
                const QString &iconName = QString());
QPixmap coverPixmap(const QString &seed, int logicalSize, qreal dpr = 2.0);
QIcon appIcon();
QPixmap snowLogoPixmap(int logicalSize, qreal dpr = 2.0); // Snowar 雪花品牌徽标

// 画一枚六角雪花晶体（主枝 + V 形侧枝），供封面/Banner/换肤卡/品牌图标复用
void paintSnowflake(QPainter *p, const QPointF &center, qreal radius, const QColor &color,
                    qreal lineWidth = 1.4);

} // namespace Art

namespace Util {

// 毫秒 -> "mm:ss"（超过 1 小时为 "h:mm:ss"）
QString formatTime(int ms);

// 按像素宽度截断文本并加省略号（自绘文本用）
QString elide(const QString &text, const QFont &font, int width);

} // namespace Util

#endif // SNOWAR_ART_H
