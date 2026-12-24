#include "MainWindow.h"

#include "AppPaths.h"
#include "Art.h"
#include "DemoMusic.h"
#include "Library.h"
#include "LibraryFolderWatcher.h"
#include "LyricsFloatWindow.h"
#include "LyricsService.h"
#include "MediaImport.h"
#include "OnlineMusic.h"
#include "PlayerBar.h"
#include "PlayerEngine.h"
#include "SideBar.h"
#include "SongListView.h"
#include "Theme.h"
#include "TitleBar.h"
#include "pages/LibraryPages.h"
#include "pages/LyricsPage.h"
#include "pages/PlaylistPage.h"
#include "pages/MusicHallPage.h"
#include "pages/RadioPage.h"
#include "pages/RecommendPage.h"
#include "pages/SearchPage.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <QShowEvent>
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <dwmapi.h>
#endif

namespace {
constexpr int kWin11CornerPreference = 33; // DWMWA_WINDOW_CORNER_PREFERENCE
constexpr int kRound = 2;                  // DWMWCP_ROUND
constexpr int kDoNotRound = 1;             // DWMWCP_DONOTROUND
enum PageIndex { PageRecommend = 0, PageRadio, PageHall, PageLocal, PageFavorites, PageHistory, PageSearch, PageLyrics, PagePlaylist };

// 歌曲文件夹同步结果 → Toast 文案（无变化且无失败时返回空串）
QString librarySyncSummary(const MediaImport::SyncResult &res)
{
    QStringList parts;
    if (res.added > 0)
        parts << QStringLiteral("新增 %1 首").arg(res.added);
    if (res.renamed > 0)
        parts << QStringLiteral("更新 %1 首（改名/移动）").arg(res.renamed);
    if (res.removed > 0)
        parts << QStringLiteral("移除 %1 首").arg(res.removed);
    if (parts.isEmpty()) {
        if (res.failed > 0)
            return QStringLiteral("歌曲文件夹中有 %1 个文件无法导入").arg(res.failed);
        return QString();
    }
    QString msg = QStringLiteral("歌曲文件夹已同步：") + parts.join(QStringLiteral("、"));
    if (res.failed > 0)
        msg += QStringLiteral("，%1 个文件无法导入").arg(res.failed);
    return msg;
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    qRegisterMetaType<Song>("Song");

    // 数据根在「软件文件夹」：开发布局=工程文件夹，部署布局=exe 所在文件夹。
    // 首次切换时把旧版 AppData 里的曲库/歌曲/歌词复制过来并改写数据库路径（旧数据保留为备份）。
    const bool migratedToPortable = AppPaths::migrateLegacyDataIfNeeded();
    const QString dataRoot = DemoMusic::dataRoot();

    m_lib = new Library(this);
    QString dbErr;
    if (!m_lib->open(dataRoot + QStringLiteral("/snowar.db"), &dbErr))
        m_dbError = dbErr;

    // 已删除的内置演示曲（removed_builtin）不再生成/入库
    const QList<Song> demo = DemoMusic::ensureLibrary(m_lib->removedBuiltinIds());
    if (!demo.isEmpty())
        m_lib->upsertSongs(demo, false);

    // 旧版本直接引用外部路径的导入歌曲：复制进歌曲文件夹并改为引用归档副本（保留 id，收藏/历史不丢）
    MediaImport::adoptLegacyImports(m_lib, false);

    // 启动时完整同步歌曲文件夹（直接拖进 library 的新歌在这里入库；关闭期间改名/移出的记录同步更新/移除）
    const MediaImport::SyncResult startupLibrarySync = MediaImport::syncLibraryFolder(m_lib);

    m_engine = new PlayerEngine(this);
    m_lyricsService = new LyricsService(this);

    buildUi();
    wireSignals();

    // 3C：运行时监听歌曲文件夹新增（秒级入库）；改名/移出/删除在切回窗口、启动、手动扫描时完整同步
    m_libraryWatcher = new LibraryFolderWatcher(m_lib, this);
    connect(m_libraryWatcher, &LibraryFolderWatcher::filesAdded, this, [this](const QStringList &titles) {
        if (titles.size() == 1)
            showToast(QStringLiteral("已添加《%1》到曲库").arg(titles.first()));
        else
            showToast(QStringLiteral("发现 %1 首新歌，已加入曲库").arg(titles.size()));
    });
    connect(m_libraryWatcher, &LibraryFolderWatcher::addFailed, this, [this](const QString &firstError, int count) {
        showToast(count <= 1 ? QStringLiteral("歌曲文件夹中有文件无法导入：%1").arg(firstError)
                             : QStringLiteral("歌曲文件夹中有 %1 个文件无法导入：%2").arg(count).arg(firstError));
    });
    m_libraryWatcher->start();

    onThemeChanged();
    loadSettings();
    refreshAll();
    QTimer::singleShot(900, this, [this]() { m_recommendPage->refreshOnline(); });

    if (!m_dbError.isEmpty()) {
        QTimer::singleShot(600, this, [this]() {
            showToast(QStringLiteral("曲库数据库初始化失败：%1").arg(m_dbError));
        });
    } else {
        if (migratedToPortable) {
            QTimer::singleShot(300, this, [this]() {
                showToast(QStringLiteral("曲库与歌曲已迁到软件文件夹（library）"));
            });
        }
        // 启动后自动扫描系统「音乐」目录（本机为网易云下载目录），新下载的歌曲无需手动导入
        QTimer::singleShot(400, this, &MainWindow::autoScanMusicFolder);
        const QString syncMsg = librarySyncSummary(startupLibrarySync);
        if (!syncMsg.isEmpty()) {
            QTimer::singleShot(1400, this, [this, syncMsg]() { showToast(syncMsg); });
        }
    }
}

MainWindow::~MainWindow()
{
    // 悬浮窗为无父对象的置顶工具窗，需要显式释放
    delete m_floatWindow;
    m_floatWindow = nullptr;
}

void MainWindow::buildUi()
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint);
    setWindowTitle(QStringLiteral("Snowar Music Online"));
    setWindowIcon(Art::appIcon());
    setAcceptDrops(true); // 允许把音频文件 / 文件夹直接拖进窗口导入
    setMinimumSize(1080, 700);
    resize(1260, 830);

    m_root = new QWidget(this);
    m_root->setObjectName(QStringLiteral("AppRoot"));
    setCentralWidget(m_root);

    auto *rootLay = new QVBoxLayout(m_root);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    m_titleBar = new TitleBar(m_root);
    rootLay->addWidget(m_titleBar);

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    m_sideBar = new SideBar(m_root);
    m_stack = new QStackedWidget(m_root);
    m_stack->setObjectName(QStringLiteral("Pages"));

    m_recommendPage = new RecommendPage(m_lib, m_stack);
    m_radioPage = new RadioPage(m_lib, m_engine, m_stack);
    m_hallPage = new MusicHallPage(m_lib, m_stack);
    m_localPage = new CollectionPage(CollectionPage::Kind::Local, m_lib, m_stack);
    m_favPage = new CollectionPage(CollectionPage::Kind::Favorites, m_lib, m_stack);
    m_historyPage = new CollectionPage(CollectionPage::Kind::History, m_lib, m_stack);
    m_searchPage = new SearchPage(m_lib, m_stack);
    m_lyricsPage = new LyricsPage(m_engine, m_lyricsService, m_stack);
    m_playlistPage = new PlaylistPage(m_lib, m_stack);

    m_stack->addWidget(m_recommendPage);
    m_stack->addWidget(m_radioPage);
    m_stack->addWidget(m_hallPage);
    m_stack->addWidget(m_localPage);
    m_stack->addWidget(m_favPage);
    m_stack->addWidget(m_historyPage);
    m_stack->addWidget(m_searchPage);
    m_stack->addWidget(m_lyricsPage);
    m_stack->addWidget(m_playlistPage);
    m_stack->setCurrentIndex(PageRecommend);

    body->addWidget(m_sideBar);
    body->addWidget(m_stack, 1);
    rootLay->addLayout(body, 1);

    m_playerBar = new PlayerBar(m_engine, m_lib, m_root);
    rootLay->addWidget(m_playerBar);

    // Toast 悬浮提示
    m_toast = new QLabel(m_root);
    m_toast->setObjectName(QStringLiteral("Toast"));
    m_toast->setAlignment(Qt::AlignCenter);
    m_toast->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_toast->hide();
    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    m_toastTimer->setInterval(2800);
    connect(m_toastTimer, &QTimer::timeout, m_toast, &QLabel::hide);

    m_sideBar->setCurrentIndex(PageRecommend);
}

void MainWindow::wireSignals()
{
    // 主窗口下所有歌曲列表统一挂载曲库指针（启用右键「收藏并移入分类」）并转发列表 Toast
    for (SongListView *list : findChildren<SongListView *>()) {
        list->setLibrary(m_lib);
        connect(list, &SongListView::toast, this, &MainWindow::showToast);
        connect(list, &SongListView::downloadRequested, this, &MainWindow::downloadOnlineSong);
    }
    connect(m_favPage, &CollectionPage::toast, this, &MainWindow::showToast);
    connect(m_historyPage, &CollectionPage::toast, this, &MainWindow::showToast);

    // 标题栏
    connect(m_titleBar, &TitleBar::searchRequested, this, &MainWindow::onSearchRequested);
    connect(m_titleBar, &TitleBar::minimizeRequested, this, &MainWindow::onMinimizeRequested);
    connect(m_titleBar, &TitleBar::maximizeToggleRequested, this, &MainWindow::onMaximizeToggle);
    connect(m_titleBar, &TitleBar::closeRequested, this, &MainWindow::onCloseRequested);
    connect(m_titleBar, &TitleBar::dragStarted, this, &MainWindow::onTitleDragStarted);
    connect(m_titleBar, &TitleBar::dragMoved, this, &MainWindow::onTitleDragMoved);
    connect(m_titleBar, &TitleBar::dragFinished, this, &MainWindow::onTitleDragFinished);

    // 侧栏
    connect(m_sideBar, &SideBar::navRequested, this, &MainWindow::onNavRequested);

    // 各页面的播放请求统一交给播放引擎
    connect(m_recommendPage, &RecommendPage::playListRequested, this, &MainWindow::startPlaylist);
    connect(m_hallPage, &MusicHallPage::playListRequested, this, &MainWindow::startPlaylist);
    connect(m_localPage, &CollectionPage::playListRequested, this, &MainWindow::startPlaylist);
    connect(m_favPage, &CollectionPage::playListRequested, this, &MainWindow::startPlaylist);
    connect(m_historyPage, &CollectionPage::playListRequested, this, &MainWindow::startPlaylist);

    connect(m_searchPage, &SearchPage::playLocalResults, this, [this](const QList<Song> &songs, int startIndex) {
        m_engine->playQueue(songs, startIndex, QStringLiteral("搜索结果"));
    });
    connect(m_searchPage, &SearchPage::toast, this, &MainWindow::showToast);
    connect(m_searchPage, &SearchPage::playOnlineResults, this, [this](const QList<Song> &songs, int startIndex) {
        m_engine->playQueue(songs, startIndex, QStringLiteral("在线搜索（QQ/网易）"));
    });
    connect(m_recommendPage, &RecommendPage::toast, this, &MainWindow::showToast);
    connect(m_radioPage, &RadioPage::toast, this, &MainWindow::showToast);
    connect(m_playlistPage, &PlaylistPage::toast, this, &MainWindow::showToast);
    connect(m_playlistPage, &PlaylistPage::playListRequested, this, &MainWindow::startPlaylist);
    connect(m_playlistPage, &PlaylistPage::backRequested, this, [this]() {
        int target = m_pageBeforePlaylist;
        if (target == PageLyrics || target == PagePlaylist)
            target = PageRecommend;
        m_sideBar->setCurrentIndex(target <= PageHistory ? target : -1);
        m_stack->setCurrentIndex(target);
    });
    connect(m_recommendPage, &RecommendPage::playlistCardClicked, this,
            [this](const QString &playlistId, const QString &titleHint, const QString &coverUrl) {
                const int cur = m_stack->currentIndex();
                m_pageBeforePlaylist = (cur == PageLyrics || cur == PagePlaylist) ? PageRecommend : cur;
                m_sideBar->setCurrentIndex(-1);
                m_playlistPage->openPlaylist(playlistId, titleHint, coverUrl);
                m_stack->setCurrentIndex(PagePlaylist);
            });
    connect(m_localPage, &CollectionPage::toast, this, &MainWindow::showToast);

    // 歌词页入口（点击播放栏封面/歌名/歌词按钮进入）
    connect(m_playerBar, &PlayerBar::lyricsRequested, this, &MainWindow::onOpenLyrics);
    connect(m_lyricsPage, &LyricsPage::backRequested, this, &MainWindow::onLyricsBack);

    // 桌面歌词悬浮窗：主窗口最小化时弹出
    m_floatWindow = new LyricsFloatWindow(m_engine, m_lyricsService);
    connect(m_floatWindow, &LyricsFloatWindow::backToMainRequested, this, &MainWindow::onFloatBackToMain);

    // 播放引擎
    connect(m_engine, &PlayerEngine::currentChanged, this, &MainWindow::onCurrentChanged);
    connect(m_engine, &PlayerEngine::playingChanged, this, &MainWindow::onPlayingChanged);
    connect(m_engine, &PlayerEngine::errorOccurred, this, &MainWindow::onEngineError);

    // 曲库
    connect(m_lib, &Library::songsChanged, this, &MainWindow::onSongsChanged);
    connect(m_lib, &Library::favoritesChanged, this, &MainWindow::onFavoritesChanged);
    connect(m_lib, &Library::historyChanged, this, &MainWindow::onHistoryChanged);

    // 删除本地歌曲后，把这首歌从播放队列同步移除（若正在播放则停止并清空当前）
    const auto onSongRemoved = [this](const QString &songId) { m_engine->removeFromQueue(songId); };
    connect(m_localPage, &CollectionPage::songRemoved, this, onSongRemoved);
    connect(m_favPage, &CollectionPage::songRemoved, this, onSongRemoved);
    connect(m_historyPage, &CollectionPage::songRemoved, this, onSongRemoved);
    // 手动扫描同步发现歌曲被改名/移入子文件夹：队列里的路径跟着更新
    connect(m_localPage, &CollectionPage::songPathChanged, this,
            [this](const QString &songId, const QString &newPath) {
                m_engine->updateQueuePath(songId, newPath);
            });

    // 主题
    connect(&ThemeManager::inst(), &ThemeManager::themeChanged, this, &MainWindow::onThemeChanged);
}

void MainWindow::onThemeChanged()
{
    setStyleSheet(ThemeManager::inst().qss());
    rebuildWallpaperPixmap();
    m_titleBar->refreshTheme();
    m_playerBar->refreshTheme();
    const auto widgets = findChildren<QWidget *>();
    for (QWidget *w : widgets)
        w->update();
}

void MainWindow::rebuildWallpaperPixmap()
{
    m_wallpaperPm = QPixmap();
    const ThemePalette &c = ThemeManager::inst().palette();
    if (!c.custom)
        return;
    QPixmap src(ThemeManager::inst().customWallpaperFile());
    if (src.isNull())
        return;
    const qreal dpr = devicePixelRatioF();
    const QSize target(qMax(1, int(width() * dpr)), qMax(1, int(height() * dpr)));
    QPixmap scaled = src.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    m_wallpaperPm = scaled;
}

void MainWindow::paintEvent(QPaintEvent *event)
{
    QMainWindow::paintEvent(event);
    const ThemePalette &c = ThemeManager::inst().palette();
    if (c.custom && !m_wallpaperPm.isNull()) {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QPoint pos((width() - m_wallpaperPm.width() / m_wallpaperPm.devicePixelRatioF()) / 2,
                         (height() - m_wallpaperPm.height() / m_wallpaperPm.devicePixelRatioF()) / 2);
        p.drawPixmap(pos, m_wallpaperPm);
        // 可读性柔光遮罩：暗壁纸压一点暗、亮壁纸铺一层柔白，让背景图既可见又不抢文字
        p.fillRect(rect(), c.dark ? QColor(8, 12, 22, 78) : QColor(255, 255, 255, 96));
    }
}

namespace {

// 清理 Windows 文件名非法字符，拼成「歌手 - 歌名.mp3」
QString safeDownloadPart(QString s, int maxLen)
{
    for (QChar &ch : s) {
        if (ch.unicode() < 32 || QStringLiteral("<>:\"/\\|?*").contains(ch))
            ch = QLatin1Char('_');
    }
    while (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' ')))
        s.chop(1);
    s = s.trimmed();
    return s.left(maxLen);
}

QString sha1OfFileHex(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    QCryptographicHash h(QCryptographicHash::Sha1);
    if (!h.addData(&f))
        return QString();
    return QString::fromLatin1(h.result().toHex());
}

} // namespace

void MainWindow::downloadOnlineSong(const Song &song)
{
    if (!song.isOnline())
        return;
    if (m_downloadingIds.contains(song.id)) {
        showToast(QStringLiteral("《%1》正在下载中，请稍候…").arg(song.title));
        return;
    }

    // 已下载去重：本地下载页已有同名同歌手且文件还在磁盘上的歌，不重复下载
    for (const Song &ls : m_lib->localSongs()) {
        if (!ls.filePath.isEmpty() && QFileInfo::exists(ls.filePath)
            && ls.title.compare(song.title, Qt::CaseInsensitive) == 0
            && ls.artist.compare(song.artist, Qt::CaseInsensitive) == 0) {
            showToast(QStringLiteral("《%1》已经下载过了，可在「本地下载」直接播放").arg(song.title));
            return;
        }
    }

    m_downloadingIds.insert(song.id);
    showToast(QStringLiteral("开始下载《%1》%2…").arg(song.title,
              song.platformVip ? QStringLiteral("（会员曲正在尝试获取…）") : QString()));

    OnlineMusic::inst().ensureSongAudioCached(song, this,
        [this, song](const QString &cachedPath, const QString &err) {
            m_downloadingIds.remove(song.id);
            if (!err.isEmpty() || cachedPath.isEmpty() || !QFileInfo::exists(cachedPath)) {
                showToast(QStringLiteral("《%1》下载失败：%2")
                              .arg(song.title, err.isEmpty() ? QStringLiteral("未获得音频文件") : err));
                return;
            }

            // 落盘到歌曲文件夹 library/：文件只有这一份，离线可播、右键可打开位置/删除
            const QString libDir = AppPaths::libraryDir();
            QDir().mkpath(libDir);
            QString artistPart = song.artist;
            artistPart.replace(QStringLiteral(" / "), QStringLiteral("&"));
            const QString base = safeDownloadPart(artistPart, 60)
                                 + QStringLiteral(" - ") + safeDownloadPart(song.title, 80);
            QString targetPath = libDir + QLatin1Char('/') + base + QStringLiteral(".mp3");
            for (int n = 2; n < 999 && QFileInfo::exists(targetPath); ++n) {
                targetPath = libDir + QLatin1Char('/') + base + QStringLiteral(" (%1).mp3").arg(n);
            }

            QFile::remove(targetPath);
            if (!QFile::copy(cachedPath, targetPath)) {
                showToast(QStringLiteral("《%1》保存到歌曲文件夹失败（磁盘权限或空间不足）").arg(song.title));
                return;
            }
            QFile::setPermissions(targetPath, QFileDevice::WriteOwner | QFileDevice::WriteUser
                                              | QFileDevice::ReadOwner | QFileDevice::ReadUser);

            const QString idHash = QString::fromLatin1(
                QCryptographicHash::hash(targetPath.toUtf8(), QCryptographicHash::Sha1).toHex()).left(16);
            Song ls;
            ls.id = QStringLiteral("local:") + idHash;
            ls.title = song.title;
            ls.artist = song.artist;
            ls.album = song.album.isEmpty() ? QStringLiteral("在线下载") : song.album;
            ls.filePath = targetPath;
            ls.sourcePath = targetPath;
            ls.source = QStringLiteral("local");
            ls.coverUrl = song.coverUrl;
            ls.neteaseId = song.neteaseId;
            ls.durationMs = song.durationMs;
            ls.fileSize = QFileInfo(targetPath).size();
            ls.contentHash = sha1OfFileHex(targetPath);
            m_lib->upsertSongs(QList<Song>{ls}, true); // songsChanged → 「本地下载」页自动刷新

            showToast(QStringLiteral("已下载《%1》到「本地下载」").arg(song.title));
        });
}

void MainWindow::startPlaylist(const QList<Song> &songs, int startIndex, const QString &label)
{
    if (songs.isEmpty()) {
        showToast(QStringLiteral("这个列表里暂时没有可播放的歌曲"));
        return;
    }
    m_engine->playQueue(songs, startIndex, label);
}

void MainWindow::onNavRequested(int index)
{
    if (index < 0 || index >= m_stack->count())
        return;
    m_sideBar->setCurrentIndex(index);
    m_stack->setCurrentIndex(index);
}

void MainWindow::onSearchRequested(const QString &keyword)
{
    m_sideBar->setCurrentIndex(-1);
    m_stack->setCurrentIndex(PageSearch);
    m_searchPage->runSearch(keyword);
}

void MainWindow::onOpenLyrics()
{
    const int cur = m_stack->currentIndex();
    if (cur == PageLyrics)
        return;
    if (cur >= 0 && cur < PageLyrics)
        m_pageBeforeLyrics = cur;
    m_sideBar->setCurrentIndex(-1);
    m_stack->setCurrentIndex(PageLyrics);
}

void MainWindow::onLyricsBack()
{
    int target = m_pageBeforeLyrics;
    if (target < 0 || target >= PageLyrics)
        target = PageRecommend;
    m_sideBar->setCurrentIndex(target <= PageHistory ? target : -1);
    m_stack->setCurrentIndex(target);
}

void MainWindow::onFloatBackToMain()
{
    showNormal();
    raise();
    activateWindow();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        if (isMinimized()) {
            // 等最小化状态稳定后再弹出桌面歌词悬浮窗
            QTimer::singleShot(0, this, [this]() {
                if (m_floatWindow && isMinimized())
                    m_floatWindow->showFloating();
            });
        } else if (m_floatWindow && m_floatWindow->isVisible()) {
            m_floatWindow->hide();
        }
    }
}

// 3C：切回窗口时做一次歌曲文件夹完整同步（改名 / 移入子文件夹 / 移出 / 删除 都在这里合并处理）
bool MainWindow::event(QEvent *event)
{
    if (event->type() == QEvent::WindowActivate && m_hasShown && m_lib) {
        QTimer::singleShot(180, this, [this]() {
            if (isActiveWindow())
                syncLibraryInteractive();
        });
    }
    return QMainWindow::event(event);
}

void MainWindow::syncLibraryInteractive()
{
    if (!m_lib)
        return;
    const MediaImport::SyncResult res = MediaImport::syncLibraryFolder(m_lib);
    applyLibrarySyncToEngine(res);
    const QString msg = librarySyncSummary(res);
    if (!msg.isEmpty())
        showToast(msg);
}

void MainWindow::applyLibrarySyncToEngine(const MediaImport::SyncResult &res)
{
    if (!m_engine)
        return;
    for (const QString &id : res.removedIds)
        m_engine->removeFromQueue(id);
    for (const auto &p : res.renamedPaths)
        m_engine->updateQueuePath(p.first, p.second);
}

void MainWindow::onMinimizeRequested()
{
    showMinimized();
}

void MainWindow::onMaximizeToggle()
{
    toggleMaximize();
}

void MainWindow::onCloseRequested()
{
    close();
}

void MainWindow::toggleMaximize()
{
    if (m_customMax) {
        m_customMax = false;
        if (m_normalGeo.isValid())
            setGeometry(m_normalGeo);
        m_titleBar->setMaximized(false);
        applyWindowCorners(true);
    } else {
        m_normalGeo = geometry();
        QScreen *scr = QGuiApplication::screenAt(frameGeometry().center());
        if (!scr)
            scr = QGuiApplication::primaryScreen();
        if (!scr)
            return;
        m_customMax = true;
        setGeometry(scr->availableGeometry());
        m_titleBar->setMaximized(true);
        applyWindowCorners(false);
    }
}

void MainWindow::applyWindowCorners(bool rounded)
{
#ifdef Q_OS_WIN
    const int pref = rounded ? kRound : kDoNotRound;
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), kWin11CornerPreference, &pref, sizeof(pref));
#else
    Q_UNUSED(rounded);
#endif
}

void MainWindow::onTitleDragStarted(const QPoint &globalPos)
{
    if (m_customMax) {
        // 最大化状态下拖动：先还原到普通尺寸，并保持鼠标落在标题栏相同的相对位置
        const qreal ratio = (globalPos.x() - frameGeometry().left()) / qreal(qMax(1, width()));
        QRect ng = m_normalGeo;
        if (!ng.isValid())
            ng = QRect(0, 0, 1180, 790);
        m_customMax = false;
        m_titleBar->setMaximized(false);
        applyWindowCorners(true);
        const int nx = globalPos.x() - int(ratio * ng.width());
        setGeometry(nx, globalPos.y() - 22, ng.width(), ng.height());
        m_dragOffset = QPoint(globalPos.x() - x(), globalPos.y() - y());
    } else {
        m_dragOffset = globalPos - frameGeometry().topLeft();
    }
    m_dragging = true;
}

void MainWindow::onTitleDragMoved(const QPoint &globalPos)
{
    if (m_dragging && !m_customMax)
        move(globalPos - m_dragOffset);
}

void MainWindow::onTitleDragFinished()
{
    m_dragging = false;
}

void MainWindow::onCurrentChanged(const Song &song)
{
    m_lib->recordPlay(song.id); // 写入播放记录（连续同曲不重复）
    refreshNowPlaying();
}

void MainWindow::onPlayingChanged(bool)
{
    refreshNowPlaying();
}

void MainWindow::onEngineError(const QString &message)
{
    showToast(QStringLiteral("播放提示：%1").arg(message));
}

void MainWindow::refreshNowPlaying()
{
    const QString id = m_engine->hasCurrent() ? m_engine->currentSong().id : QString();
    const bool playing = m_engine->isPlaying();

    m_recommendPage->setNowPlaying(id, playing);
    m_radioPage->setNowPlaying(id, playing);
    m_hallPage->setNowPlaying(id, playing);
    m_localPage->setNowPlaying(id, playing);
    m_favPage->setNowPlaying(id, playing);
    m_historyPage->setNowPlaying(id, playing);
    m_searchPage->setNowPlaying(id, playing);
    m_playlistPage->setNowPlaying(id, playing);
}

void MainWindow::refreshAll()
{
    m_recommendPage->refresh();
    m_radioPage->refresh();
    m_hallPage->refresh();
    m_localPage->refresh();
    m_favPage->refresh();
    m_historyPage->refresh();
    m_searchPage->refreshLocal();
    m_searchPage->refreshFavorites();
    refreshNowPlaying();
    m_playlistPage->refreshFavorites();
    m_playerBar->syncFavoriteState();
}

void MainWindow::onSongsChanged()
{
    refreshAll();
}

void MainWindow::onFavoritesChanged()
{
    refreshAll();
}

void MainWindow::onHistoryChanged()
{
    m_historyPage->refresh();
    refreshNowPlaying();
}

void MainWindow::showToast(const QString &message)
{
    m_toast->setText(message);
    m_toast->adjustSize();
    m_toast->show();
    repositionToast();
    m_toastTimer->start();
}

void MainWindow::repositionToast()
{
    if (!m_toast)
        return;
    m_toast->adjustSize();
    const int x = (width() - m_toast->width()) / 2;
    const int y = height() - m_playerBar->height() - m_toast->height() - 18;
    m_toast->move(qMax(8, x), qMax(8, y));
    m_toast->raise();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (ThemeManager::inst().isCustomActive())
        rebuildWallpaperPixmap();
    repositionToast();
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (!m_hasShown) {
        m_hasShown = true;
        applyWindowCorners(!m_customMax);
#ifdef Q_OS_WIN
        // 无边框窗口补上 WS_THICKFRAME，系统才会把边缘拖拽当作“调整大小”处理；
        // 再配合 WM_NCCALCSIZE 返回 0 去掉系统边框的占用
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_THICKFRAME);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
#endif
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_floatWindow)
        m_floatWindow->hide();
    saveSettings();
    QMainWindow::closeEvent(event);
}

// ---------------------------- 拖拽导入 ----------------------------

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData() && event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dragMoveEvent(QDragMoveEvent *event)
{
    if (event->mimeData() && event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (!event->mimeData() || !event->mimeData()->hasUrls())
        return;
    QStringList paths;
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
    }
    event->acceptProposedAction();
    importExternalPaths(paths);
}

void MainWindow::autoScanMusicFolder()
{
    if (!m_dbError.isEmpty())
        return;
    const MediaImport::Result res = MediaImport::scanMusicLocation(m_lib);
    if (res.imported > 0)
        showToast(QStringLiteral("已自动导入音乐目录里的 %1 首新歌").arg(res.imported));
}

void MainWindow::importExternalPaths(const QStringList &paths)
{
    // 导入后跳到「本地下载」页，直接看到新歌
    m_sideBar->setCurrentIndex(PageLocal);
    m_stack->setCurrentIndex(PageLocal);

    if (paths.isEmpty()) {
        showToast(QStringLiteral("没有检测到可导入的本地文件"));
        return;
    }
    const QStringList files = MediaImport::collectAudioFiles(paths);
    if (files.isEmpty()) {
        showToast(QStringLiteral("没有找到可导入的音频（支持 WAV / MP3 / FLAC / M4A / AAC / NCM）"));
        return;
    }
    const MediaImport::Result res = MediaImport::importFiles(m_lib, files, false);
    QString msg = QStringLiteral("已导入 %1 首本地音乐").arg(res.imported);
    if (res.failed > 0)
        msg += QStringLiteral("，%1 个文件无法导入").arg(res.failed);
    showToast(msg);
}

void MainWindow::loadSettings()
{
    QSettings st;
    bool placed = false;
    const QRect saved = st.value(QStringLiteral("window/geometry")).toRect();
    if (saved.isValid() && saved.width() >= minimumWidth() && saved.height() >= minimumHeight()) {
        setGeometry(saved);
        // 确认窗口仍在某个屏幕内，避免外接屏拔掉后窗口“消失”
        for (QScreen *s : QGuiApplication::screens()) {
            if (s->availableGeometry().intersects(frameGeometry())) {
                placed = true;
                break;
            }
        }
    }
    if (!placed) {
        resize(1260, 830);
        if (QScreen *scr = QGuiApplication::primaryScreen()) {
            const QRect a = scr->availableGeometry();
            move(a.center() - QPoint(width() / 2, height() / 2));
        }
    }

    if (st.value(QStringLiteral("window/maximized"), false).toBool() && !m_customMax)
        toggleMaximize();
}

void MainWindow::saveSettings()
{
    QSettings st;
    if (m_customMax) {
        st.setValue(QStringLiteral("window/maximized"), true);
        st.setValue(QStringLiteral("window/geometry"), m_normalGeo.isValid() ? m_normalGeo : QRect(100, 100, 1260, 830));
    } else {
        st.setValue(QStringLiteral("window/maximized"), false);
        st.setValue(QStringLiteral("window/geometry"), geometry());
    }
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    if ((eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") && message) {
        MSG *msg = static_cast<MSG *>(message);
        if (msg->message == WM_NCCALCSIZE && msg->wParam) {
            *result = 0; // 客户区覆盖整个窗口，去掉 WS_THICKFRAME 带来的边框厚度
            return true;
        }
        if (msg->message == WM_NCHITTEST && !m_customMax && !isMaximized() && !isFullScreen()) {
            const qreal dpr = devicePixelRatioF();
            const QRect fr = frameGeometry();
            const QRect phys(qRound(fr.x() * dpr), qRound(fr.y() * dpr),
                             qRound(fr.width() * dpr), qRound(fr.height() * dpr));
            const int x = int(short(LOWORD(msg->lParam)));
            const int y = int(short(HIWORD(msg->lParam)));
            const int border = qMax(5, qRound(6 * dpr));
            const bool left = x >= phys.left() && x < phys.left() + border;
            const bool right = x <= phys.right() && x > phys.right() - border;
            const bool top = y >= phys.top() && y < phys.top() + border;
            const bool bottom = y <= phys.bottom() && y > phys.bottom() - border;
            if (left || right || top || bottom) {
                if (top && left)
                    *result = HTTOPLEFT;
                else if (top && right)
                    *result = HTTOPRIGHT;
                else if (bottom && left)
                    *result = HTBOTTOMLEFT;
                else if (bottom && right)
                    *result = HTBOTTOMRIGHT;
                else if (left)
                    *result = HTLEFT;
                else if (right)
                    *result = HTRIGHT;
                else if (top)
                    *result = HTTOP;
                else
                    *result = HTBOTTOM;
                return true;
            }
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}
