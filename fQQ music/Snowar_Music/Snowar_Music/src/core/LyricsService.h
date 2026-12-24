#ifndef SNOWAR_LYRICSSERVICE_H
#define SNOWAR_LYRICSSERVICE_H

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include "Lyrics.h"
#include "Song.h"

class QNetworkAccessManager;

// 歌词服务：
//  - 同步读取：内存缓存 → 同目录同名 .yrc/.lrc → 磁盘缓存（之前联网取回过的歌词）
//  - 异步补充：本地没有逐字时间轴时，向网易云歌词接口查询逐字歌词（YRC）；
//              成功则更新缓存并发出 lyricsAvailable(songId)，界面即时升级为逐字高亮。
//  - 失败/超时/离线都静默失败，不影响本地行级歌词与播放。
class LyricsService : public QObject
{
    Q_OBJECT
public:
    explicit LyricsService(QObject *parent = nullptr);

    Lyrics lyricsFor(const Song &song);
    void requestOnline(const Song &song);

signals:
    void lyricsAvailable(const QString &songId);

private:
    void fetchLyricById(const Song &song, const QString &neteaseId);
    QString cacheDir();
    QString cacheFileFor(const QString &songId);
    static QString pickLyricText(const QByteArray &body, bool *wordLevel);

    QNetworkAccessManager *m_nam = nullptr;
    QHash<QString, Lyrics> m_cache;
    QSet<QString> m_tried;    // 已尝试过联网的 songId
    QSet<QString> m_inflight; // 正在请求中的 songId
    QString m_cacheDir;
};

#endif // SNOWAR_LYRICSSERVICE_H
