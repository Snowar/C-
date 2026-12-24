#ifndef SNOWAR_LYRICSPAGE_H
#define SNOWAR_LYRICSPAGE_H

#include <QWidget>
#include "Lyrics.h"
#include "Song.h"

class CoverWidget;
class LyricsService;
class LyricsWidget;
class PlayerEngine;
class QLabel;

// 歌词页（Now Playing）：大封面 + 歌曲信息 + 卡拉 OK 式逐字同步歌词；
// 本地无逐字歌词时由 LyricsService 异步向网易云检索逐字歌词（YRC）并即时升级显示
class LyricsPage : public QWidget
{
    Q_OBJECT
public:
    LyricsPage(PlayerEngine *engine, LyricsService *lyricsService, QWidget *parent = nullptr);

signals:
    void backRequested();

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void onCurrentChanged(const Song &song);
    void onPositionChanged(qint64 pos, qint64 dur);
    void onLyricsAvailable(const QString &songId);

private:
    void reloadLyrics();
    void applyLyricsToWidget();
    void refreshSongInfo();

    PlayerEngine *m_engine = nullptr;
    LyricsService *m_service = nullptr;
    CoverWidget *m_cover = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_artist = nullptr;
    QLabel *m_album = nullptr;
    QLabel *m_source = nullptr;
    LyricsWidget *m_lyricsWidget = nullptr;

    Song m_song;
    Lyrics m_lyrics;
    bool m_hasCurrent = false;
};

#endif // SNOWAR_LYRICSPAGE_H
