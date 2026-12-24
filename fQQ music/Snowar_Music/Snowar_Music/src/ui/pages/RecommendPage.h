#ifndef SNOWAR_RECOMMENDPAGE_H
#define SNOWAR_RECOMMENDPAGE_H

#include <QList>
#include <QString>
#include <QWidget>
#include "Song.h"

class BannerWidget;
class Library;
class PlaylistCard;
class QLabel;
class SongListView;

// 推荐页：Banner + 4 张推荐歌单卡片 + 推荐单曲列表（支持右键收藏并移入分类）
class RecommendPage : public QWidget
{
    Q_OBJECT
public:
    explicit RecommendPage(Library *lib, QWidget *parent = nullptr);

    void refresh();
    void setNowPlaying(const QString &songId, bool playing);

signals:
    void playListRequested(const QList<Song> &songs, int startIndex, const QString &label);

private:
    struct PlaylistDef {
        QString title;
        QString subtitle;
        QString seed;
        QList<int> trackNumbers; // 1-based 曲目编号（1..6 对应 demo:01..06）
    };

    Library *m_lib = nullptr;
    BannerWidget *m_banner = nullptr;
    QLabel *m_hint = nullptr;
    QList<PlaylistCard *> m_cards;
    QList<PlaylistDef> m_defs;
    QList<Song> m_demoSongs; // 实际存在的演示曲（demo:01..06 顺序）
    QList<QList<Song>> m_cardSongs; // 每张歌单卡片实际包含的歌曲
    SongListView *m_songList = nullptr;
    QList<Song> m_listSongs; // 推荐单曲列表数据（演示曲 + 本地导入歌曲）
    bool m_nowPlaying = false;
    QString m_nowId;
};

#endif // SNOWAR_RECOMMENDPAGE_H
