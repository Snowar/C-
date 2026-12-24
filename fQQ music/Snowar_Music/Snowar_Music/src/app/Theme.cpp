#include "Theme.h"
#include "AppPaths.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QSettings>

namespace {

ThemePalette mk(const QString &key, const QString &name, const QString &tagline, bool dark,
                const char *bg, const char *sidebar, const char *surface, const char *card,
                const char *cardHover, const char *player, const char *input, const char *border,
                const char *hover, const char *text, const char *subText, const char *muted,
                const char *accent, const char *accentHover, const char *onAccent,
                const char *danger, const char *scroll, int softAlpha)
{
    ThemePalette p;
    p.key = key;
    p.name = name;
    p.tagline = tagline;
    p.dark = dark;
    p.bg = QColor(bg);
    p.sidebar = QColor(sidebar);
    p.surface = QColor(surface);
    p.card = QColor(card);
    p.cardHover = QColor(cardHover);
    p.player = QColor(player);
    p.input = QColor(input);
    p.border = QColor(border);
    p.hover = QColor(hover);
    p.text = QColor(text);
    p.subText = QColor(subText);
    p.muted = QColor(muted);
    p.accent = QColor(accent);
    p.accentHover = QColor(accentHover);
    p.onAccent = QColor(onAccent);
    p.danger = QColor(danger);
    p.scroll = QColor(scroll);
    p.accentSoft = QColor(p.accent);
    p.accentSoft.setAlpha(softAlpha);
    return p;
}

// QSS 不认识的带透明度颜色统一写成 rgba()/百分比
QString css(const QColor &c)
{
    if (c.alpha() >= 255)
        return c.name();
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(c.red()).arg(c.green()).arg(c.blue())
        .arg(c.alphaF(), 0, 'f', 3);
}

} // namespace

ThemeManager &ThemeManager::inst()
{
    static ThemeManager s;
    return s;
}

ThemeManager::ThemeManager()
{
    buildThemes();
}

void ThemeManager::buildThemes()
{
    m_themes.clear();
    // 1. 极光绿（默认，深色）—— QQ 音乐绿
    m_themes << mk("aurora", "极光绿", "经典深色 · QQ 音乐绿", true,
                   "#10131A", "#131722", "#161A23", "#1E2431", "#28303F", "#121620", "#1C2230",
                   "#262D3C", "#232B3A", "#F2F5FA", "#9AA3B5", "#6B7488",
                   "#31C27C", "#3AD48C", "#07130D", "#FF5D6C", "#3A4354", 42);
    // 2. 曜石黑（深色紫）
    m_themes << mk("obsidian", "曜石黑", "深邃黑金 · 紫色点缀", true,
                   "#0D0D11", "#111116", "#14141A", "#1C1C25", "#262633", "#0F0F15", "#1B1B24",
                   "#272733", "#21212B", "#F4F2FA", "#9C99AD", "#6D6A7C",
                   "#8B6CFF", "#9F85FF", "#0E0A1F", "#FF5D6C", "#3A3850", 46);
    // 3. 晴空蓝（浅色）
    m_themes << mk("azure", "晴空蓝", "清爽浅色 · 蓝天白云", false,
                   "#EEF3FB", "#E6EEF9", "#F5F8FD", "#FFFFFF", "#EFF4FD", "#FFFFFF", "#FFFFFF",
                   "#D9E3F2", "#E3ECFA", "#172033", "#5B6B84", "#8A98AE",
                   "#2F7CF6", "#1F6CE8", "#FFFFFF", "#E5484D", "#B8C7DC", 30);
    // 4. 樱粉（浅色）
    m_themes << mk("sakura", "樱粉", "温柔浅色 · 樱花物语", false,
                   "#FBF1F5", "#F7E6EE", "#FEF7FA", "#FFFFFF", "#FDECF3", "#FFFFFF", "#FFFFFF",
                   "#F0D5E1", "#F8E0EA", "#3A1F2D", "#8A6478", "#B08FA0",
                   "#F0568C", "#E23F7B", "#FFFFFF", "#E5484D", "#E5BFD0", 30);
    // 5. 暖阳橙（深色）
    m_themes << mk("sunset", "暖阳橙", "温暖深色 · 落日余晖", true,
                   "#17120F", "#1C1613", "#1F1915", "#2A211C", "#35291F", "#191410", "#261E19",
                   "#3A2E26", "#2E241D", "#FBF3EC", "#B9A695", "#8A7663",
                   "#FF8A3D", "#FF9E5C", "#1F1105", "#FF5D6C", "#4B3B30", 41);

    // Snowar = 雪：新增 4 套雪主题（2 浅 2 深），界面带雪花 Banner、雪纹封面与雪花色卡
    auto snow = [this](ThemePalette p) {
        p.snow = true;
        m_themes << p;
    };
    snow(mk("snow-frost", "初雪", "雪原冰蓝 · 纯净浅色", false,
            "#EDF5FE", "#E3EFFC", "#F6FAFF", "#FFFFFF", "#EAF3FE", "#F8FCFF", "#FFFFFF",
            "#D5E5F8", "#E5F0FD", "#15263D", "#516B8A", "#839AB5",
            "#2B8CF0", "#1B77DB", "#FFFFFF", "#E5484D", "#B7D0EE", 30));
    snow(mk("snow-mist", "暮雪紫", "暮雪薄雾 · 浅紫微光", false,
            "#F2EEFA", "#EAE3F7", "#F7F4FD", "#FFFFFF", "#EFE8FC", "#FAF7FF", "#FFFFFF",
            "#DFD5F2", "#ECE4FA", "#281D3D", "#63557E", "#9285AA",
            "#8462F2", "#714DE8", "#FFFFFF", "#E5484D", "#CBBCE8", 28));
    snow(mk("snow-aurora", "极光雪夜", "极地夜空 · 极光青绿", true,
            "#0A1624", "#0E1E30", "#112336", "#192F47", "#213D5B", "#0D1C2E", "#14283E",
            "#243D59", "#1B324C", "#EEF9F8", "#9BC0C8", "#658A99",
            "#3EE8B5", "#6BF3C9", "#06251B", "#FF5D6C", "#3A6272", 38));
    snow(mk("snow-glacier", "冰川幽蓝", "深海冰川 · 冰晶蓝", true,
            "#0B192C", "#0F2038", "#122640", "#1A3352", "#24426B", "#0E1E34", "#162E4A",
            "#294869", "#1E3A5C", "#EFF7FF", "#9EC2E4", "#6A92BC",
            "#5CC2FF", "#80D2FF", "#052033", "#FF5D6C", "#3E6692", 40));
}

const ThemePalette &ThemeManager::palette() const
{
    return m_custom ? m_customPalette : m_themes.at(m_current);
}

QString ThemeManager::currentKey() const
{
    return m_custom ? QStringLiteral("custom") : m_themes.at(m_current).key;
}

void ThemeManager::load()
{
    m_custom = false;
    QSettings st;
    const QString key = st.value(QStringLiteral("ui/theme"), QStringLiteral("aurora")).toString();
    if (key == QLatin1String("custom") && QFileInfo::exists(customWallpaperFile())) {
        QImage img(customWallpaperFile());
        if (!img.isNull()) {
            m_customPalette = paletteFromImage(img);
            m_customPalette.key = QStringLiteral("custom");
            m_customPalette.name = QStringLiteral("自定义外观");
            m_customPalette.custom = true;
            m_wallpaperLabel = st.value(QStringLiteral("ui/customWallpaperName")).toString();
            m_custom = true;
            return;
        }
    }
    for (int i = 0; i < m_themes.size(); ++i) {
        if (m_themes.at(i).key == key) {
            m_current = i;
            return;
        }
    }
    m_current = 0;
}

void ThemeManager::setTheme(const QString &key)
{
    if (key == QLatin1String("custom")) {
        if (!isCustomActive())
            applyCustomWallpaper(customWallpaperFile());
        return;
    }
    for (int i = 0; i < m_themes.size(); ++i) {
        if (m_themes.at(i).key == key) {
            setThemeIndex(i);
            return;
        }
    }
}

void ThemeManager::setThemeIndex(int index)
{
    if (index < 0 || index >= m_themes.size())
        return;
    const bool changed = m_custom || index != m_current;
    m_custom = false;
    m_current = index;
    QSettings st;
    st.setValue(QStringLiteral("ui/theme"), palette().key);
    if (changed)
        emit themeChanged();
}

QString ThemeManager::customWallpaperFile() const
{
    return AppPaths::dataRoot() + QStringLiteral("/wallpaper/custom_bg.jpg");
}

QString ThemeManager::customWallpaperLabel() const
{
    return m_wallpaperLabel.isEmpty() ? QStringLiteral("自动匹配壁纸配色") : m_wallpaperLabel;
}

ThemePalette ThemeManager::paletteFromImage(const QImage &src)
{
    // 1. 缩到 72x72 采样：统计整体亮度决定深/浅文字方案；按色相分桶找主色（过滤灰白黑与过暗过曝）
    const QImage small = src.scaled(72, 72, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            .convertToFormat(QImage::Format_RGB32);
    const int w = small.width(), h = small.height();
    double sumLum = 0.0;
    double bucketW[36] = {0};
    double bucketR[36] = {0}, bucketG[36] = {0}, bucketB[36] = {0};
    int totalPx = 0, coloredPx = 0;

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const QColor c = small.pixelColor(x, y);
            const double rf = c.redF(), gf = c.greenF(), bf = c.blueF();
            const double lum = 0.299 * rf + 0.587 * gf + 0.114 * bf;
            sumLum += lum;
            ++totalPx;
            const qreal sat = c.hslSaturationF();
            const qreal hl = c.lightnessF();
            if (sat >= 0.16 && hl >= 0.12 && hl <= 0.92 && sat < 3.0) {
                const int b = qBound(0, int(c.hslHueF() * 36.0), 35);
                const double wt = sat * sat;
                bucketW[b] += wt;
                bucketR[b] += rf * wt;
                bucketG[b] += gf * wt;
                bucketB[b] += bf * wt;
                ++coloredPx;
            }
        }
    }

    const double avgLum = totalPx > 0 ? sumLum / totalPx : 0.4;
    const bool darkBg = avgLum < 0.52; // 背景图偏暗 -> 用浅色文字；偏亮 -> 用深色文字

    int best = -1;
    double bestW = 0.0;
    for (int i = 0; i < 36; ++i) {
        if (bucketW[i] > bestW) {
            bestW = bucketW[i];
            best = i;
        }
    }

    int hue = 205; // 默认回退冰蓝（呼应 Snowar 雪色）
    if (best >= 0 && coloredPx > totalPx * 0.06 && bucketW[best] > 0) {
        const int r = int(255.0 * bucketR[best] / bestW);
        const int g = int(255.0 * bucketG[best] / bestW);
        const int b = int(255.0 * bucketB[best] / bestW);
        hue = QColor(r, g, b).hslHue();
        if (hue < 0)
            hue = 205;
    }

    // 2. 主色/强调色：暗壁纸提亮主色保证醒目，亮壁纸压深主色保证对比
    const double sat = darkBg ? 0.72 : 0.76;
    const double l = darkBg ? 0.62 : 0.40;
    const QColor accent = QColor::fromHslF(hue / 360.0, sat, l);
    const QColor accentHover = darkBg
        ? QColor::fromHslF(hue / 360.0, sat, qMin(0.78, l + 0.08))
        : QColor::fromHslF(hue / 360.0, sat, qMax(0.26, l - 0.08));
    const int accLum = qRound(0.299 * accent.red() + 0.587 * accent.green() + 0.114 * accent.blue());
    const QColor onAccent = accLum > 145 ? QColor(QStringLiteral("#0B1526")) : QColor(QStringLiteral("#FFFFFF"));

    auto hslA = [hue](double s, double hl, int a) {
        QColor c = QColor::fromHslF(hue / 360.0, s, hl);
        c.setAlpha(a);
        return c;
    };

    ThemePalette p;
    p.key = QStringLiteral("custom");
    p.name = QStringLiteral("自定义外观");
    p.tagline = QStringLiteral("根据壁纸自动配色");
    p.custom = true;
    p.dark = darkBg;
    p.snow = false;
    if (darkBg) {
        p.bg = hslA(0.32, 0.13, 182);       // 顶栏磨砂半透明
        p.sidebar = hslA(0.30, 0.14, 202);  // 侧栏磨砂
        p.surface = hslA(0.28, 0.15, 176);  // 内容区半透明，让壁纸透出
        p.card = hslA(0.26, 0.20, 242);     // 卡片/弹层近不透明保证可读
        p.cardHover = hslA(0.28, 0.26, 245);
        p.player = hslA(0.28, 0.13, 222);   // 底部播放栏
        p.input = hslA(0.24, 0.18, 215);
        p.border = QColor(255, 255, 255, 42);
        p.hover = QColor(255, 255, 255, 26);
        p.text = QColor(QStringLiteral("#F5F8FF"));
        p.subText = QColor(QStringLiteral("#C4CFE2"));
        p.muted = QColor(QStringLiteral("#97A6BE"));
        p.scroll = QColor(255, 255, 255, 80);
    } else {
        p.bg = hslA(0.35, 0.96, 196);
        p.sidebar = hslA(0.36, 0.94, 212);
        p.surface = hslA(0.38, 0.96, 182);
        p.card = QColor(255, 255, 255, 242);
        p.cardHover = hslA(0.40, 0.93, 246);
        p.player = QColor(255, 255, 255, 224);
        p.input = QColor(255, 255, 255, 232);
        p.border = QColor(20, 35, 60, 38);
        p.hover = hslA(0.50, 0.92, 120);
        p.text = QColor(QStringLiteral("#152036"));
        p.subText = QColor(QStringLiteral("#4B5B75"));
        p.muted = QColor(QStringLiteral("#78859B"));
        p.scroll = hslA(0.40, 0.50, 100);
    }
    p.accent = accent;
    p.accentHover = accentHover;
    p.onAccent = onAccent;
    p.accentSoft = QColor(accent);
    p.accentSoft.setAlpha(darkBg ? 58 : 36);
    p.danger = QColor(QStringLiteral("#FF5D6C"));
    return p;
}

bool ThemeManager::applyCustomWallpaper(const QString &imagePath, QString *error)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    QImage img(imagePath);
    if (img.isNull())
        return fail(QStringLiteral("无法读取这张图片，请选择 JPG / PNG / WebP / BMP 图片文件"));
    if (img.width() < 80 || img.height() < 80)
        return fail(QStringLiteral("图片尺寸太小（至少 80×80 像素）"));

    // 超大图适当降采样（最大边 2560），保证高分屏清晰又不占内存
    if (img.width() > 2560 || img.height() > 2560)
        img = img.scaled(2560, 2560, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    // 合成不透明 RGB（透明 PNG 底色用深灰蓝填充，避免黑边）
    QImage flat(img.size(), QImage::Format_RGB32);
    flat.fill(QColor(QStringLiteral("#1C2638")));
    {
        QPainter p(&flat);
        p.drawImage(0, 0, img);
    }

    const QString dst = customWallpaperFile();
    QDir().mkpath(QFileInfo(dst).absolutePath());
    if (!flat.save(dst, "JPG", 90))
        return fail(QStringLiteral("无法保存壁纸副本到应用数据目录，请检查目录权限"));

    m_customPalette = paletteFromImage(flat);
    m_customPalette.key = QStringLiteral("custom");
    m_customPalette.name = QStringLiteral("自定义外观");
    m_customPalette.tagline = QStringLiteral("根据壁纸自动配色");
    m_customPalette.custom = true;
    m_wallpaperLabel = QFileInfo(imagePath).fileName();
    m_custom = true;

    QSettings st;
    st.setValue(QStringLiteral("ui/theme"), QStringLiteral("custom"));
    st.setValue(QStringLiteral("ui/customWallpaperName"), m_wallpaperLabel);
    emit themeChanged();
    return true;
}

QString ThemeManager::qss() const
{
    const ThemePalette &p = palette();
    QString s = QStringLiteral(R"QSS(
* { font-family: "Microsoft YaHei UI", "Microsoft YaHei", "PingFang SC", "Segoe UI", sans-serif; }
QWidget { color: %text%; }
QMainWindow, QWidget#AppRoot { background: %mainWinBg%; }
QWidget#TitleBar { background: %bg%; }
QWidget#SideBar { background: %sidebar%; border-right: 1px solid %border%; }
QStackedWidget#Pages { background: %pagesBg%; }
QWidget#Page { background: %surface%; }
QWidget#PlayerBar { background: %player%; border-top: 1px solid %border%; }
QLabel { background: transparent; color: %text%; font-size: 13px; }
QLabel[role="pageTitle"] { font-size: 24px; font-weight: 700; }
QLabel[role="pageSub"] { color: %subText%; font-size: 13px; }
QLabel[role="section"] { font-size: 16px; font-weight: 700; }
QLabel[role="muted"] { color: %muted%; font-size: 12px; }
QLabel[role="sub"] { color: %subText%; font-size: 12px; }
QLabel#PlayerTitle { font-size: 14px; font-weight: 600; }
QLabel#PlayerArtist { font-size: 12px; color: %subText%; }
QLabel#BrandName { font-size: 18px; font-weight: 700; color: %text%; }
QLabel#BrandTag { font-size: 10px; font-weight: 700; color: %muted%; letter-spacing: 2px; padding-top: 6px; }
QLabel#LyricsTitle { font-size: 22px; font-weight: 700; }
QLabel#LyricsArtist { font-size: 14px; color: %subText%; }
QLabel#LyricsAlbum { font-size: 12px; color: %muted%; }
QLabel#LyricsSource { font-size: 12px; color: %muted%; }
QLineEdit#SearchBox {
    background: %input%; color: %text%; border: 1px solid %border%; border-radius: 18px;
    padding: 0 14px 0 36px; font-size: 13px; min-height: 34px;
    selection-background-color: %accent%; selection-color: %onAccent%;
}
QLineEdit#SearchBox:focus { border: 1px solid %accent%; background: %card%; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }
QAbstractScrollArea { background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px 0; }
QScrollBar::handle:vertical { background: %scroll%; border-radius: 4px; min-height: 36px; margin: 0 3px; }
QScrollBar::handle:vertical:hover { background: %accent%; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; background: transparent; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal { height: 0px; }
QPushButton#PillButton {
    background: %accent%; color: %onAccent%; border: none; border-radius: 18px;
    padding: 8px 22px; font-size: 13px; font-weight: 600;
}
QPushButton#PillButton:hover { background: %accentHover%; }
QPushButton#GhostButton {
    background: transparent; color: %text%; border: 1px solid %border%; border-radius: 18px;
    padding: 7px 18px; font-size: 13px;
}
QPushButton#GhostButton:hover { color: %accent%; border-color: %accent%; background: %accentSoft%; }
QPushButton#DangerButton {
    background: transparent; color: %subText%; border: 1px solid %border%; border-radius: 18px;
    padding: 7px 18px; font-size: 13px;
}
QPushButton#DangerButton:hover { color: %danger%; border-color: %danger%; }
QPushButton#BannerButton {
    background: rgba(255,255,255,0.93); color: #14201a; border: none; border-radius: 19px;
    padding: 9px 24px; font-size: 13px; font-weight: 700;
}
QPushButton#BannerButton:hover { background: #ffffff; }
QPushButton#BannerButton:disabled { background: rgba(255,255,255,0.32); color: rgba(15,25,35,0.55); }
QPushButton#TagButton {
    background: transparent; color: %subText%; border: none; border-radius: 16px;
    padding: 7px 16px; font-size: 13px;
}
QPushButton#TagButton:hover { color: %text%; background: %hover%; }
QPushButton#TagButton:checked { color: %onAccent%; background: %accent%; font-weight: 600; }
QScrollArea#CategoryScroll { background: transparent; border: none; }
QWidget#CategoryBar { background: transparent; }
QPushButton#CategoryChip {
    background: transparent; color: %subText%; border: 1px solid %border%; border-radius: 15px;
    padding: 5px 14px; font-size: 13px;
}
QPushButton#CategoryChip:hover { color: %text%; background: %hover%; }
QPushButton#CategoryChip:checked {
    color: %accent%; background: %accentSoft%; border-color: %accent%; font-weight: 600;
}
QPushButton#CategoryChipAdd {
    background: transparent; color: %subText%; border: 1px dashed %border%; border-radius: 15px;
    padding: 5px 14px; font-size: 13px;
}
QPushButton#CategoryChipAdd:hover { color: %accent%; border-color: %accent%; background: %accentSoft%; }
QScrollArea#CategoryScroll QScrollBar:horizontal { height: 4px; background: transparent; margin: 0; }
QScrollArea#CategoryScroll QScrollBar::handle:horizontal {
    background: %scroll%; border-radius: 3px; min-width: 32px;
}
QScrollArea#CategoryScroll QScrollBar::add-line:horizontal,
QScrollArea#CategoryScroll QScrollBar::sub-line:horizontal { width: 0; background: transparent; }
QToolTip { background: %card%; color: %text%; border: 1px solid %border%; padding: 4px 8px; }
QMenu { background: %card%; color: %text%; border: 1px solid %border%; padding: 6px; }
QMenu::item { padding: 6px 18px; border-radius: 4px; }
QMenu::item:selected { background: %accentSoft%; color: %accent%; }
QDialog { background: %card%; }
QDialog QLabel { color: %text%; font-size: 13px; background: transparent; }
QDialog QLabel[role="sub"] { color: %subText%; }
QDialog QLineEdit {
    background: %input%; color: %text%; border: 1px solid %border%;
    border-radius: 8px; padding: 6px 10px; font-size: 13px; selection-background-color: %accent%;
}
QDialog QLineEdit:focus { border: 1px solid %accent%; }
QDialog QPushButton {
    background: %hover%; color: %text%; border: 1px solid %border%; border-radius: 8px;
    padding: 7px 16px; min-width: 64px; font-size: 13px;
}
QDialog QPushButton:hover { background: %accentSoft%; border-color: %accent%; color: %accent%; }
QDialog QPushButton:disabled { color: %muted%; background: transparent; border-color: %border%; }
QDialog QDialogButtonBox QPushButton:default { background: %accent%; color: %onAccent%; border-color: %accent%; font-weight: 600; }
QDialog QDialogButtonBox QPushButton:default:disabled { background: %hover%; color: %muted%; }
QDialog QDialogButtonBox QPushButton[text="确定"] { background: %accent%; color: %onAccent%; border-color: %accent%; }
QMessageBox { background: %card%; }
QMessageBox QLabel { color: %text%; font-size: 13px; }
QMessageBox QPushButton {
    background: %hover%; color: %text%; border: 1px solid %border%; border-radius: 8px;
    padding: 7px 18px; min-width: 64px; font-size: 13px;
}
QMessageBox QPushButton:hover { background: %accent%; color: %onAccent%; border-color: %accent%; }
QListWidget#QueueList { background: transparent; border: none; outline: none; }
QListWidget#QueueList::item { color: %text%; border-radius: 8px; padding: 8px 10px; }
QListWidget#QueueList::item:hover { background: %hover%; }
QListWidget#QueueList::item:selected { background: %accentSoft%; color: %accent%; }
QListWidget#CategoryPickList { background: %input%; border: 1px solid %border%; border-radius: 10px; padding: 6px; outline: none; }
QListWidget#CategoryPickList::item { color: %text%; border-radius: 6px; padding: 8px 10px; }
QListWidget#CategoryPickList::item:hover { background: %hover%; }

QPushButton#ThemeOption {
    background: transparent; border: 1px solid transparent; border-radius: 10px;
    text-align: left; padding: 8px 10px; color: %text%; font-size: 13px;
}
QPushButton#ThemeOption:hover { background: %hover%; }
QPushButton#ThemeOption:checked {
    background: %accentSoft%; border: 1px solid %accent%; color: %accent%; font-weight: 600;
}
QLabel#Toast {
    background: rgba(18, 20, 26, 0.92); color: #ffffff; border-radius: 18px;
    padding: 9px 20px; font-size: 13px;
}
)QSS");

    const QList<QPair<QString, QColor>> tokens = {
        {"%bg%", p.bg}, {"%sidebar%", p.sidebar}, {"%surface%", p.surface}, {"%card%", p.card},
        {"%cardHover%", p.cardHover}, {"%player%", p.player}, {"%input%", p.input},
        {"%border%", p.border}, {"%hover%", p.hover}, {"%text%", p.text}, {"%subText%", p.subText},
        {"%muted%", p.muted}, {"%accent%", p.accent}, {"%accentHover%", p.accentHover},
        {"%accentSoft%", p.accentSoft}, {"%onAccent%", p.onAccent}, {"%danger%", p.danger},
        {"%scroll%", p.scroll}, {"%mainWinBg%", p.custom ? QColor(0,0,0,0) : p.bg}, {"%pagesBg%", p.custom ? QColor(0,0,0,0) : p.surface},
    };
    for (const auto &t : tokens)
        s.replace(t.first, css(t.second));
    return s;
}
