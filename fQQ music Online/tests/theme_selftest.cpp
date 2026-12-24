#include "AppPaths.h"
#include "Theme.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QSettings>
#include <QTextStream>

namespace {
int g_pass = 0, g_fail = 0;
void check(bool ok, const QString &name, const QString &detail = QString())
{
    QTextStream out(stdout);
    if (ok) { ++g_pass; out << "[PASS] " << name << "\n"; }
    else { ++g_fail; out << "[FAIL] " << name << (detail.isEmpty() ? QString() : "  -- " + detail) << "\n"; }
    out.flush();
}

// 生成渐变测试图（不依赖外部图片素材）
QImage makeGradient(const QColor &top, const QColor &bottom)
{
    QImage im(160, 120, QImage::Format_RGB32);
    for (int y = 0; y < im.height(); ++y) {
        for (int x = 0; x < im.width(); ++x) {
            const qreal t = qreal(y) / im.height();
            const qreal s = qreal(x) / im.width();
            QColor c(qBound(0, int(top.red() * (1 - t) + bottom.red() * t + 20 * s), 255),
                     qBound(0, int(top.green() * (1 - t) + bottom.green() * t), 255),
                     qBound(0, int(top.blue() * (1 - t) + bottom.blue() * t), 255));
            im.setPixelColor(x, y, c);
        }
    }
    return im;
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Snowar"));
    app.setApplicationName(QStringLiteral("Snowar Music"));

    // 用独立数据根，不往正式工程目录写壁纸文件
    const bool applyOnly = (argc > 1 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--apply-only"));
    const QString extDir = qEnvironmentVariable("SNOWAR_DATA_DIR").trimmed();
    const QString sandbox = (applyOnly && !extDir.isEmpty())
                                ? QDir::cleanPath(extDir)
                                : QDir::tempPath() + QStringLiteral("/snowar_theme_selftest_data");
    if (!applyOnly) {
        QDir(sandbox).removeRecursively();
        QDir().mkpath(sandbox);
        qputenv("SNOWAR_DATA_DIR", sandbox.toUtf8());
    }

    QSettings st;
    const bool hadTheme = st.contains(QStringLiteral("ui/theme"));
    const QVariant oldTheme = st.value(QStringLiteral("ui/theme"));
    const bool hadName = st.contains(QStringLiteral("ui/customWallpaperName"));
    const QVariant oldName = st.value(QStringLiteral("ui/customWallpaperName"));
    st.sync();

    QTextStream out(stdout);
    out << "mode: " << (argc > 1 ? argv[1] : "selftest") << "\n";

    ThemeManager &tm = ThemeManager::inst();
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--apply-only")) {
        const QString imgPath = argc > 2 ? QString::fromLocal8Bit(argv[2])
                                         : QDir::tempPath() + QStringLiteral("/wall_purple.jpg");
        QString err;
        const bool ok = tm.applyCustomWallpaper(imgPath, &err);
        out << (ok ? "applied custom wallpaper: " : "apply FAILED: ") << (ok ? tm.palette().name : err) << "\n";
        // 清理注册表设置但把已应用的壁纸留在沙箱供 UI 启动读取（调用方随后自己恢复注册表）
        return ok ? 0 : 2;
    }

    // ---------- 1. 雪主题清单 ----------
    check(tm.themes().size() == 9, QStringLiteral("主题总数为 9（5 经典 + 4 雪主题）"),
          QString::number(tm.themes().size()));
    int snowCount = 0;
    QStringList snowKeys;
    for (const ThemePalette &p : tm.themes()) {
        if (p.snow) { ++snowCount; snowKeys << p.key; }
    }
    check(snowCount == 4, QStringLiteral("雪主题数量为 4"), snowKeys.join(","));

    // ---------- 2. 从背景图提取配色 ----------
    const ThemePalette pDark = ThemeManager::paletteFromImage(
        makeGradient(QColor(24, 18, 68), QColor(95, 45, 190))); // 深紫蓝背景
    check(pDark.dark && pDark.text.lightness() > 200, QStringLiteral("深色壁纸自动切换浅色文字方案"));
    check(pDark.accent.hslHue() >= 190 && pDark.accent.hslHue() <= 290,
          QStringLiteral("深紫壁纸提取蓝紫色系主色"), QString::number(pDark.accent.hslHue()));
    check(pDark.surface.alpha() < 255 && pDark.surface.alpha() > 100,
          QStringLiteral("自定义壁纸模式下内容区为半透明以透出背景图"));

    const ThemePalette pLight = ThemeManager::paletteFromImage(
        makeGradient(QColor(170, 235, 185), QColor(205, 245, 210))); // 浅绿背景
    check(!pLight.dark && pLight.text.lightness() < 80, QStringLiteral("浅色壁纸自动切换深色文字方案"));
    check(pLight.accent.hslHue() >= 75 && pLight.accent.hslHue() <= 170,
          QStringLiteral("浅绿壁纸提取绿色系主色"), QString::number(pLight.accent.hslHue()));

    const ThemePalette pGray = ThemeManager::paletteFromImage(
        makeGradient(QColor(60, 60, 60), QColor(190, 190, 190))); // 灰白无彩色壁纸
    check(pGray.accent.hslHue() > 185 && pGray.accent.hslHue() < 225,
          QStringLiteral("纯灰黑白壁纸回退冰蓝主色"), QString::number(pGray.accent.hslHue()));

    // ---------- 3. 应用壁纸 → 落盘持久化 → 重启恢复 ----------
    const QString testImg = sandbox + QStringLiteral("/src_wallpaper.jpg");
    makeGradient(QColor(20, 40, 90), QColor(40, 110, 180)).save(testImg, "JPG", 92);

    tm.setThemeIndex(1); // 先切到普通主题（曜石黑）
    check(!tm.isCustomActive() && tm.currentKey() == QStringLiteral("obsidian"),
          QStringLiteral("切换预设主题会退出自定义壁纸模式"));

    QString err;
    const bool applied = tm.applyCustomWallpaper(testImg, &err);
    check(applied && tm.isCustomActive() && tm.currentKey() == QStringLiteral("custom"),
          QStringLiteral("applyCustomWallpaper 成功并进入自定义外观模式"), err);
    check(QFileInfo::exists(tm.customWallpaperFile()) && QFileInfo(tm.customWallpaperFile()).size() > 1000,
          QStringLiteral("壁纸副本已写入数据根 wallpaper/custom_bg.jpg"));
    check(QSettings().value(QStringLiteral("ui/theme")).toString() == QStringLiteral("custom"),
          QStringLiteral("QSettings 记录 ui/theme = custom"));

    // 模拟重启：直接调 load() 重新从 QSettings 读取 ui/theme=custom 并加载磁盘壁纸副本
    // （注意：中途不能调 setThemeIndex 覆写 QSettings，否则模拟的就是用户手动切主题）
    const QColor expectedDiskAccent = ThemeManager::paletteFromImage(QImage(tm.customWallpaperFile())).accent;
    tm.load();
    check(tm.isCustomActive() && tm.palette().accent == expectedDiskAccent,
          QStringLiteral("重启 load() 后从持久化壁纸副本恢复自定义配色"),
          QStringLiteral("cur=%1 expected=%2").arg(tm.palette().accent.name(), expectedDiskAccent.name()));

    // 恢复原注册表主题设置，不干扰真实用户设置
    if (hadTheme) st.setValue(QStringLiteral("ui/theme"), oldTheme);
    else st.remove(QStringLiteral("ui/theme"));
    if (hadName) st.setValue(QStringLiteral("ui/customWallpaperName"), oldName);
    else st.remove(QStringLiteral("ui/customWallpaperName"));
    st.remove(QStringLiteral("ui/lastNormalTheme"));
    st.sync();
    tm.load();

    QDir(sandbox).removeRecursively();
    out << QStringLiteral("==== 结果：通过 %1 项，失败 %2 项 ====\n").arg(g_pass).arg(g_fail);
    return g_fail == 0 ? 0 : 1;
}
