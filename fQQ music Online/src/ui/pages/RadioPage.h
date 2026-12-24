#ifndef SNOWAR_RADIOPAGE_H
#define SNOWAR_RADIOPAGE_H

#include <QList>
#include <QString>
#include <QWidget>

#include "OnlineMusic.h"
#include "Song.h"

class Library;
class PlayerEngine;
class RadioCard;
class QLabel;
class QPushButton;

// 联机版场景电台：4 个场景频道（真实歌池），随机抽取可播歌曲开播、队列不足自动续播、支持换一批
class RadioPage : public QWidget
{
    Q_OBJECT
public:
    RadioPage(Library *lib, PlayerEngine *engine, QWidget *parent = nullptr);

    void refresh();
    void setNowPlaying(const QString &songId, bool playing);
    void bindEngine(PlayerEngine *engine);

signals:
    void toast(const QString &message);

private:
    struct Channel {
        QString title;
        QString desc;
        QString keyword;
        QString playlistId;
        QString sourceName;
        QList<Song> pool;         // 可播候选池（用于自动续播）
        QList<Song> playedSongs;  // 本频道已播放过的歌曲（用于判断当前播放是否属于本频道）
    };

    void resolveChannelMeta();
    void playChannel(int index, bool freshBatch);
    void maybeRefill();

    Library *m_lib = nullptr;
    PlayerEngine *m_engine = nullptr;
    QList<Channel> m_channels;
    QList<RadioCard *> m_cards;
    QLabel *m_status = nullptr;
    QPushButton *m_shuffleBtn = nullptr;
    int m_activeChannel = -1;
    bool m_playingFromRadio = false;
    QString m_nowId;
    bool m_nowPlaying = false;
};

#endif // SNOWAR_RADIOPAGE_H
