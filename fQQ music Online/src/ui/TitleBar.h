#ifndef SNOWAR_TITLEBAR_H
#define SNOWAR_TITLEBAR_H

#include <QPoint>
#include <QWidget>

class QAction;
class IconButton;
class QLineEdit;
class ThemePopup;

// 自定义标题栏：Logo + 搜索框 + 换肤 / 最小化 / 最大化 / 关闭，支持拖动与双击最大化
class TitleBar : public QWidget
{
    Q_OBJECT
public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setMaximized(bool on);
    void refreshTheme(); // 主题切换后刷新搜索框图标颜色

signals:
    void searchRequested(const QString &keyword);
    void minimizeRequested();
    void maximizeToggleRequested();
    void closeRequested();

    void dragStarted(const QPoint &globalPos);
    void dragMoved(const QPoint &globalPos);
    void dragFinished();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    void showThemePopup();

    QLineEdit *m_search = nullptr;
    QAction *m_searchAction = nullptr;
    IconButton *m_themeBtn = nullptr;
    IconButton *m_minBtn = nullptr;
    IconButton *m_maxBtn = nullptr;
    IconButton *m_closeBtn = nullptr;
    ThemePopup *m_themePopup = nullptr;
    bool m_pressed = false;
    bool m_maximized = false;
};

#endif // SNOWAR_TITLEBAR_H
