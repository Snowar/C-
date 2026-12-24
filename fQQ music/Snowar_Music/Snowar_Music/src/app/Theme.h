#ifndef SNOWAR_THEME_H
#define SNOWAR_THEME_H

#include <QColor>
#include <QList>
#include <QObject>
#include <QString>

class QImage;

// 一套主题的全部颜色令牌，QSS 与自绘控件都从这里取色
struct ThemePalette {
    QString key;        // 设置里保存的标识（自定义壁纸主题为 "custom"）
    QString name;       // 展示名
    QString tagline;    // 一句话描述
    bool dark = true;
    bool snow = false;  // 是否为雪主题（Banner/换肤色卡显示雪花视觉）
    bool custom = false; // 是否为自定义壁纸外观（主窗口绘制背景图，各层半透明叠放）

    QColor bg;          // 窗口底色（标题栏）
    QColor sidebar;     // 侧边导航
    QColor surface;     // 内容区
    QColor card;        // 卡片 / 弹层
    QColor cardHover;
    QColor player;      // 底部播放栏
    QColor input;       // 输入框
    QColor border;
    QColor hover;       // 通用悬停底色
    QColor text;
    QColor subText;
    QColor muted;
    QColor accent;
    QColor accentHover;
    QColor accentSoft;  // accent 半透明底
    QColor onAccent;
    QColor danger;
    QColor scroll;
};

class ThemeManager : public QObject
{
    Q_OBJECT
public:
    static ThemeManager &inst();

    void load();                               // 从 QSettings 读取并应用
    const QList<ThemePalette> &themes() const { return m_themes; }
    const ThemePalette &palette() const;
    QString currentKey() const;

    void setTheme(const QString &key);         // 应用 + 持久化 + 发信号
    void setThemeIndex(int index);
    QString qss() const;                       // 当前主题的完整样式表

    // 自定义外观主题（类似换壁纸：选择/上传背景图 → 自动提取主色、文字与按钮配色）
    bool applyCustomWallpaper(const QString &imagePath, QString *error = nullptr);
    QString customWallpaperFile() const;       // 持久化保存壁纸副本的路径（不依赖原图路径）
    QString customWallpaperLabel() const;      // 弹层里显示的壁纸来源文件名
    bool isCustomActive() const { return m_custom; }
    static ThemePalette paletteFromImage(const QImage &img); // 从图片提取完整配色（可自测）

signals:
    void themeChanged();

private:
    ThemeManager();
    void buildThemes();

    QList<ThemePalette> m_themes;
    int m_current = 0;
    bool m_custom = false;
    ThemePalette m_customPalette;
    QString m_wallpaperLabel;
};

#endif // SNOWAR_THEME_H
