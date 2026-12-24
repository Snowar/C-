#ifndef SNOWAR_SEEKSLIDER_H
#define SNOWAR_SEEKSLIDER_H

#include <QSlider>

// 自绘进度/音量滑条：点击即跳转、拖动时只更新数值，松手才发出 seekRequested
class SeekSlider : public QSlider
{
    Q_OBJECT
public:
    explicit SeekSlider(Qt::Orientation orientation = Qt::Horizontal, QWidget *parent = nullptr);

    bool isDragging() const { return m_dragging; }

signals:
    void seekRequested(int value);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    int valueFromPos(const QPoint &pos) const;
    QRectF grooveRect() const;

    bool m_dragging = false;
    bool m_hover = false;
};

#endif // SNOWAR_SEEKSLIDER_H
