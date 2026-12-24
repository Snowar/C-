#ifndef SNOWAR_PLAYERENGINE_H
#define SNOWAR_PLAYERENGINE_H

#include <QList>
#include <QObject>
#include <QString>
#include <QVariant>

#include "Song.h"
#include "WaveOutPlayer.h"

// 播放控制中心：播放队列、播放模式（列表/单曲/随机）、上一首/下一首、进度与音量
class PlayerEngine : public QObject
{
    Q_OBJECT
public:
    enum class PlayMode { ListLoop = 0, SingleLoop = 1, Shuffle = 2 };
    Q_ENUM(PlayMode)

    explicit PlayerEngine(QObject *parent = nullptr);

    // 队列控制
    bool playQueue(const QList<Song> &songs, int startIndex, const QString &label = QString());
    bool playAt(int index);
    // 向队列尾部追加歌曲（去重，用于电台自动续播）
    int appendQueue(const QList<Song> &songs);

    void togglePlayPause();
    void next();
    void previous();
    void seek(qint64 ms);

    // 从播放队列移除某首歌（删除曲库歌曲时调用；若是当前曲目会停止播放并清空当前）
    void removeFromQueue(const QString &songId);
    // 歌曲文件在歌曲文件夹内改名/移动后，同步队列里的文件路径（当前正在播放的不受影响）
    void updateQueuePath(const QString &songId, const QString &newPath);

    void setVolume(int volume);
    int volume() const { return m_volume; }

    void setMode(PlayMode mode);
    PlayMode cycleMode();
    PlayMode mode() const { return m_mode; }

    const QList<Song> &queue() const { return m_queue; }
    QString queueLabel() const { return m_label; }
    int currentIndex() const { return m_current; }
    bool hasCurrent() const { return m_current >= 0 && m_current < m_queue.size(); }
    Song currentSong() const;
    bool isPlaying() const;
    bool isLoading() const { return m_loading; }
    bool isPaused() const;
    qint64 position() const;
    qint64 duration() const;

signals:
    void queueChanged();
    void currentChanged(const Song &song);
    void playingChanged(bool playing);
    void positionChanged(qint64 posMs, qint64 durMs);
    void volumeChanged(int volume);
    void modeChanged(PlayerEngine::PlayMode mode);
    void errorOccurred(const QString &message);
    void loadingChanged(bool loading);

private slots:
    void onDeviceFinished();
    void onDevicePosition(qint64 ms);
    void onDeviceError(const QString &message);

private:
    bool startCurrent(int index);
    int randomOther(int exclude) const;
    void saveSetting(const QString &key, const QVariant &value);
    void prefetchNextAudio();

    WaveOutPlayer *m_device = nullptr;
    QList<Song> m_queue;
    QString m_label;
    int m_current = -1;
    PlayMode m_mode = PlayMode::ListLoop;
    int m_volume = 80;
    QList<int> m_shuffleHistory; // 随机模式的“上一首”回退栈
    int m_loadToken = 0;         // 在线加载令牌：每次切歌自增，用于丢弃过期回调
    bool m_loading = false;      // 正在缓冲下载在线音频
    bool m_wantPlay = true;      // 缓冲完成后是否自动播放（支持缓冲时点击暂停）
    int m_skipBudget = 0;        // 自动跳过不可播歌曲的剩余保护次数（防死循环）
};

#endif // SNOWAR_PLAYERENGINE_H
