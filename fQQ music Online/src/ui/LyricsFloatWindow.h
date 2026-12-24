#ifndef SNOWAR_LYRICFLOATWINDOW_H
#define SNOWAR_LYRICFLOATWINDOW_H

#include <QPoint>
#include <QWidget>
#include "Lyrics.h"
#include "Song.h"

class CoverWidget;
class IconButton;
class LyricsService;
class PlayerEngine;
class QLabel;
class SweepLabel;

// 桌面歌词悬浮窗：主窗口最小化时显示（置顶、无边框、可拖动、不占任务栏），
// 展示逐字滚动的当前歌词 / 下一句 + 歌名歌手，并提供 上一首 / 播放暂停 / 下一首 / 返回主窗口 控制
class LyricsFloatWindow : public QWidget
{
    Q_OBJECT
public:
    LyricsFloatWindow(PlayerEngine *engine, LyricsService *lyricsService, QWidget *parent = nullptr);

    void showFloating(); // 主窗口最小化时调用：定位 + 同步状态 + 显示
    void refreshTheme();

signals:
    void backToMainRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private slots:
    void onCurrentChanged(const Song &song);
    void onPlayingChanged(bool playing);
    void onPositionChanged(qint64 pos, qint64 dur);
    void onLyricsAvailable(const QString &songId);

private:
    void applySong(const Song &song);
    void syncFromEngine();
    void updateLyricTexts();
    void updatePlayButton();
    void savePosition();

    PlayerEngine *m_engine = nullptr;
    LyricsService *m_service = nullptr;
    CoverWidget *m_cover = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_artist = nullptr;
    SweepLabel *m_lyric = nullptr;
    QLabel *m_next = nullptr;
    IconButton *m_backBtn = nullptr;
    IconButton *m_prevBtn = nullptr;
    IconButton *m_playBtn = nullptr;
    IconButton *m_nextBtn = nullptr;

    Lyrics m_lyrics;
    Song m_song;
    bool m_hasSong = false;
    int m_shownLine = -99;
    qint64 m_pos = 0;
    qint64 m_dur = 0;
    bool m_playing = false;
    bool m_dragging = false;
    QPoint m_dragOffset;
};

#endif // SNOWAR_LYRICFLOATWINDOW_H
