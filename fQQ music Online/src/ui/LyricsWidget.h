#ifndef SNOWAR_LYRICS_WIDGET_H
#define SNOWAR_LYRICS_WIDGET_H

#include <QWidget>
#include "Lyrics.h"

class QPainter;
class QPropertyAnimation;

// 同步歌词滚动控件（卡拉 OK 式逐字高亮）：
// - 当前行：已唱到的字为主题色，未唱到的字为灰色；正在唱的字按时间比例平滑填充
// - 逐字数据（YRC / QRC / 增强 LRC）精确到每个字；只有行级时间时按行时间均匀扫过整行
// - 其他行按与当前行的距离渐隐；换行平滑滚动；点击某行可跳转到该行时间
class LyricsWidget : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal scrollPos READ scrollPos WRITE setScrollPos)
public:
    explicit LyricsWidget(QWidget *parent = nullptr);

    void setLyrics(const Lyrics &lyrics);
    void setPlaceholder(const QString &text);
    void setPosition(qint64 ms);

    qreal scrollPos() const { return m_scroll; }
    void setScrollPos(qreal v);

    QSize sizeHint() const override { return QSize(460, 380); }

signals:
    void lineSeekRequested(int timeMs);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    qreal centerY() const;
    int lineAtY(qreal y) const;
    void paintActiveLine(QPainter &p, const LyricLine &line, qreal y, qreal width) const;

    Lyrics m_lyrics;
    QString m_placeholder;
    bool m_hasLyrics = false;
    int m_current = -1;
    qint64 m_timeMs = 0;
    qreal m_scroll = 0.0;
    QPropertyAnimation *m_anim = nullptr;
};

#endif // SNOWAR_LYRICS_WIDGET_H
