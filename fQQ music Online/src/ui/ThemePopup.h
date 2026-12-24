#ifndef SNOWAR_THEMEPOPUP_H
#define SNOWAR_THEMEPOPUP_H

#include <QFrame>
#include <QList>

class QPushButton;
class QScrollArea;

// 换肤弹层：经典配色 / 雪之主题分组 + 自定义外观主题（选壁纸自动配色）
class ThemePopup : public QFrame
{
    Q_OBJECT
public:
    explicit ThemePopup(QWidget *parent = nullptr);

    void popupAt(const QPoint &globalTopLeft);

protected:
    void paintEvent(QPaintEvent *event) override; // 自绘圆角卡片背景（透明顶层窗口）

private:
    void syncChecked();
    void chooseWallpaper();
    void revertWallpaper();

    QList<QPushButton *> m_themeButtons;
    QPushButton *m_customCard = nullptr;
    QPushButton *m_revertBtn = nullptr;
    QScrollArea *m_scroll = nullptr;
};

#endif // SNOWAR_THEMEPOPUP_H
