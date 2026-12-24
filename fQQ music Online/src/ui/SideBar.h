#ifndef SNOWAR_SIDEBAR_H
#define SNOWAR_SIDEBAR_H

#include <QAbstractButton>
#include <QList>
#include <QString>
#include <QWidget>

// 侧栏导航项（自绘）
class NavButton : public QAbstractButton
{
    Q_OBJECT
public:
    NavButton(const QString &iconName, const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override { return QSize(176, 44); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_icon;
    QString m_text;
    bool m_hover = false;
};

// 侧边导航：在线音乐（推荐 / 电台 / 音乐馆）+ 我的音乐（本地下载 / 收藏 / 播放记录）
class SideBar : public QWidget
{
    Q_OBJECT
public:
    explicit SideBar(QWidget *parent = nullptr);

    void setCurrentIndex(int index); // -1 表示无选中（如搜索页）

signals:
    void navRequested(int index);

private:
    NavButton *addItem(const QString &iconName, const QString &text, int index);
    void addSection(const QString &text);

    QList<NavButton *> m_buttons;
    int m_current = 0;
};

#endif // SNOWAR_SIDEBAR_H
