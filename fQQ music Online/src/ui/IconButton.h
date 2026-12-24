#ifndef SNOWAR_ICONBUTTON_H
#define SNOWAR_ICONBUTTON_H

#include <QAbstractButton>
#include <QString>

// 自绘图标按钮：圆角/圆形底，hover/选中/禁用 三种状态取主题色
class IconButton : public QAbstractButton
{
    Q_OBJECT
public:
    enum class Variant {
        Ghost,      // 透明底，hover 显示浅底
        Solid,      // 主题色实心（播放主按钮）
        DangerHover // 透明底，hover 变红（关闭按钮）
    };

    explicit IconButton(const QString &iconName, const QString &tooltip = QString(),
                        int buttonSize = 36, int iconSize = 20, QWidget *parent = nullptr);

    void setIconName(const QString &name, const QString &checkedName = QString());
    void setIconSize(int size);
    void setButtonSize(int size);
    void setVariant(Variant v);
    void setAccentBackground(bool on); // 选中时用实心主题色
    void setCornerRadius(int radius);  // -1 表示圆形
    void setIconColorOverride(const QColor &on, const QColor &off); // 可选：特殊着色

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_icon;
    QString m_checkedIcon;
    int m_btnSize = 36;
    int m_iconSize = 20;
    int m_radius = -1;
    Variant m_variant = Variant::Ghost;
    bool m_accentBg = false;
    bool m_hasColorOverride = false;
    QColor m_onColor;
    QColor m_offColor;
};

#endif // SNOWAR_ICONBUTTON_H
