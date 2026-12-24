#ifndef SNOWAR_MAINWINDOW_H
#define SNOWAR_MAINWINDOW_H

#include <QList>
#include <QSet>
#include <QMainWindow>
#include <QPoint>
#include <QRect>
#include <QString>
#include "MediaImport.h"

class Library;
class LibraryFolderWatcher;
class LyricsService;
class PlayerEngine;
class TitleBar;
class SideBar;
class PlayerBar;
class RecommendPage;
class RadioPage;
class MusicHallPage;
class CollectionPage;
class PlaylistPage;
class SearchPage;
class LyricsPage;
class LyricsFloatWindow;
class QLabel;
class QStackedWidget;
class QTimer;
struct Song;

// 主窗口：无边框 + 自定义标题栏 + 侧边导航 + 页面栈 + 底部播放栏
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    bool event(QEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void onThemeChanged();
    void onNavRequested(int index);
    void onSearchRequested(const QString &keyword);
    void onMinimizeRequested();
    void onMaximizeToggle();
    void onCloseRequested();
    void onTitleDragStarted(const QPoint &globalPos);
    void onTitleDragMoved(const QPoint &globalPos);
    void onTitleDragFinished();
    void rebuildWallpaperPixmap();
    void onOpenLyrics();
    void onLyricsBack();
    void onFloatBackToMain();
    void onCurrentChanged(const Song &song);
    void onPlayingChanged(bool playing);
    void onEngineError(const QString &message);
    void onSongsChanged();
    void onFavoritesChanged();
    void onHistoryChanged();

private:
    void buildUi();
    void wireSignals();
    void startPlaylist(const QList<Song> &songs, int startIndex, const QString &label);
    void autoScanMusicFolder();                              // 启动时自动扫描音乐目录
    void importExternalPaths(const QStringList &paths);      // 拖拽 / 外部路径导入
    void downloadOnlineSong(const Song &song);               // 在线歌曲下载 MP3 到 library/ 并入库「本地下载」
    void syncLibraryInteractive();                           // 歌曲文件夹完整同步（切回窗口/手动）
    void applyLibrarySyncToEngine(const MediaImport::SyncResult &res); // 移除/改名同步播放队列
    void refreshNowPlaying();
    void refreshAll();
    void toggleMaximize();
    void applyWindowCorners(bool rounded);
    void loadSettings();
    void saveSettings();
    void repositionToast();
    void showToast(const QString &message);

    Library *m_lib = nullptr;
    PlayerEngine *m_engine = nullptr;
    LyricsService *m_lyricsService = nullptr;
    QString m_dbError;

    QWidget *m_root = nullptr;
    TitleBar *m_titleBar = nullptr;
    SideBar *m_sideBar = nullptr;
    QStackedWidget *m_stack = nullptr;
    PlayerBar *m_playerBar = nullptr;

    RecommendPage *m_recommendPage = nullptr;
    RadioPage *m_radioPage = nullptr;
    MusicHallPage *m_hallPage = nullptr;
    CollectionPage *m_localPage = nullptr;
    CollectionPage *m_favPage = nullptr;
    CollectionPage *m_historyPage = nullptr;
    SearchPage *m_searchPage = nullptr;
    LyricsPage *m_lyricsPage = nullptr;
    PlaylistPage *m_playlistPage = nullptr;
    LyricsFloatWindow *m_floatWindow = nullptr;
    LibraryFolderWatcher *m_libraryWatcher = nullptr;
    int m_pageBeforeLyrics = 0;
    int m_pageBeforePlaylist = 0;
    QPixmap m_wallpaperPm;

    QLabel *m_toast = nullptr;
    QTimer *m_toastTimer = nullptr;
    QSet<QString> m_downloadingIds; // 正在下载中的在线歌曲 id（防止连点重复下载）

    bool m_customMax = false;
    bool m_dragging = false;
    bool m_hasShown = false;
    QPoint m_dragOffset;
    QRect m_normalGeo;
};

#endif // SNOWAR_MAINWINDOW_H
