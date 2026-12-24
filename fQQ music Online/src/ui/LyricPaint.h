#ifndef SNOWAR_LYRICPAINT_H
#define SNOWAR_LYRICPAINT_H

#include <QFont>
#include <QList>
#include <QString>
#include "Lyrics.h"

// 逐字歌词绘制的公共计算
namespace LyricPaint {

// 一行文本在 ms 时刻已完成逐字高亮的像素宽度：
// - words 非空：按每个字自己的起止时间累计（字内按时间比例平滑推进，越到后面的字越晚）
// - words 为空（行级歌词）：按 [lineStartMs, lineEndMs] 在整行上线性铺满
qreal filledWidthPx(const QFont &font, const QString &text, const QList<LyricWord> &words,
                    int lineStartMs, int lineEndMs, qint64 ms);

} // namespace LyricPaint

#endif // SNOWAR_LYRICPAINT_H
