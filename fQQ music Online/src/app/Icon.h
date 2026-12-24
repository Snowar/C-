#ifndef SNOWAR_ICON_H
#define SNOWAR_ICON_H

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

// 所有图标以内联 SVG 绘制，颜色随主题变化，无需外部图片资源
namespace Icon {

QPixmap pixmap(const QString &name, const QColor &color, int logicalSize, qreal dpr = 2.0);
QIcon icon(const QString &name, const QColor &color, int logicalSize = 18);

} // namespace Icon

#endif // SNOWAR_ICON_H
