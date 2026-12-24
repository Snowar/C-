#ifndef SNOWAR_PLAYLISTPAGE_H
#define SNOWAR_PLAYLISTPAGE_H

#include <QList>
#include <QString>
#include <QWidget>

#include "OnlineMusic.h"
#include "Song.h"

class Library;
class QLabel;
class QPushButton;
class SongListView;
class CoverWidget;

// 歌单详情页：展示歌单封面/简介/可在线播放曲目列表（已过滤 VIP），支持选歌播放与右键归类
class PlaylistPage : public QWidget
{
    Q_OBJECT
public:
    PlaylistPage(Library *lib, QWidget *parent = nullptr);

    // 打开指定歌单并异步加载（playlistId 为网易云歌单数字 ID）
    void openPlaylist(const QString &playlistId, const QString &titleHint = QString(),
                      const QString &coverUrlHint = QString());
    void refreshFavorites();
    void setNowPlaying(const QString &songId, bool playing);

signals:
    void playListRequested(const QList<Song> &songs, int startIndex, const QString &label);
    void toast(const QString &message);
    void backRequested();

private:
    Library *m_lib = nullptr;
    QString m_playlistId;
    int m_reqSeq = 0;
    OnlineMusic::PlaylistInfo m_info;
    QList<Song> m_songs;
    QString m_nowId;
    bool m_nowPlaying = false;
    bool m_loading = false;

    CoverWidget *m_cover = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_sub = nullptr;
    QLabel *m_desc = nullptr;
    QLabel *m_tip = nullptr;
    QPushButton *m_backBtn = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    SongListView *m_list = nullptr;
};

#endif // SNOWAR_PLAYLISTPAGE_H
