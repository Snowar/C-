#ifndef SNOWAR_RECOMMENDPAGE_H
#define SNOWAR_RECOMMENDPAGE_H

#include <QList>
#include <QString>
#include <QWidget>

#include "OnlineMusic.h"
#include "Song.h"

class BannerWidget;
class Library;
class PlaylistCard;
class QLabel;
class QPushButton;
class SongListView;

// 联机版推荐页：Banner（飙升榜精选）+ 4 张真实歌单卡片 + 推荐单曲列表（真实封面/歌名/可播）
class RecommendPage : public QWidget
{
    Q_OBJECT
public:
    explicit RecommendPage(Library *lib, QWidget *parent = nullptr);

    void refresh();      // 保持接口兼容：触发收藏爱心等轻量刷新（不重复请求网络）
    void refreshOnline(bool force = false); // 拉取/强制刷新在线推荐数据
    void setNowPlaying(const QString &songId, bool playing);

signals:
    void playListRequested(const QList<Song> &songs, int startIndex, const QString &label);
    void playlistCardClicked(const QString &playlistId, const QString &titleHint, const QString &coverUrl);
    void toast(const QString &message);

private:
    struct CardSource {
        QString playlistId;  // 歌单 ID（场景歌单异步解析）
        QString keyword;     // 场景歌单搜索关键词（playlistId 为空时使用）
        QString tag;         // 副标题类别说明
        bool isChart = false;
    };

    Library *m_lib = nullptr;
    BannerWidget *m_banner = nullptr;
    QLabel *m_hint = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QList<PlaylistCard *> m_cards;
    QList<CardSource> m_sources;
    QList<OnlineMusic::PlaylistInfo> m_cardMetas;
    QList<Song> m_dailySongs; // 推荐单曲列表（飙升榜可播歌曲）
    QString m_dailyLabel;
    QString m_nowId;
    bool m_nowPlaying = false;
    bool m_loaded = false;
    bool m_loading = false;
    int m_reqSeq = 0;
    SongListView *m_songList = nullptr;
    QList<Song> m_listSongs;
};

#endif // SNOWAR_RECOMMENDPAGE_H
