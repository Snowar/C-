#ifndef SNOWAR_ONLINEMUSIC_H
#define SNOWAR_ONLINEMUSIC_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QPixmap>
#include <QString>
#include <QUrl>
#include <QUrlQuery>

#include <functional>

#include "Song.h"

class QJsonObject;
class QNetworkAccessManager;
class QNetworkReply;

// 在线音乐服务（网易云公开 Web 接口，免登录）：
// - 歌单/榜单详情、场景歌单搜索、单曲搜索
// - 3B 过滤：批量探测 player/url，只保留能拿到播放地址的非会员可播歌曲
// - 音频播放：下载并流式写入磁盘缓存（<dataRoot>/online_cache/audio/<id>.mp3）后回调本地路径，
//   支持多请求合并同一首歌的下载、支持后台预读下一首
// - 封面图片：内存缓存 + 磁盘缓存 + 异步下载（完成后发 coverReady(url) 供自绘控件刷新）
class OnlineMusic : public QObject
{
    Q_OBJECT
public:
    struct PlaylistInfo {
        QString id;          // 网易云歌单 ID
        QString name;        // 歌单名称
        QString desc;        // 歌单简介
        QString coverUrl;    // 真实封面图 URL（https）
        int trackCount = 0;  // 原歌单曲目总数（元数据）
        bool isChart = false; // 是否为官方榜单
    };

    static OnlineMusic &inst(); // 进程内单例

    // 拉取歌单/榜单基本信息（不含歌曲列表，速度快）
    void fetchPlaylistMeta(const QString &playlistId, QObject *ctx,
                           std::function<void(const PlaylistInfo &, const QString &err)> cb);

    // 按关键词搜索歌单（用于场景电台/推荐歌单发现），按播放量从高到低排序
    void searchPlaylists(const QString &keyword, int limit, QObject *ctx,
                         std::function<void(const QList<PlaylistInfo> &, const QString &err)> cb);

    // 拉取歌单前 maxTracks 首曲目并过滤掉不可在线播放的 VIP 曲目（3B）：
    // 成功回调 (true, playableSongs, info, "")；失败回调 (false, {}, info, err)
    void fetchPlayablePlaylist(const QString &playlistId, int maxTracks, QObject *ctx,
                               std::function<void(bool ok, const QList<Song> &songs,
                                                 const PlaylistInfo &info, const QString &err)> cb);

    // 网易云单曲在线搜索 + 过滤不可播项，只返回可直接在线播放的歌曲
    void searchPlayableSongs(const QString &keyword, int limit, QObject *ctx,
                             std::function<void(bool ok, const QList<Song> &songs, const QString &err)> cb);

    // QQ 音乐单曲在线搜索：保留平台原始结果（含会员曲，platformVip=true 供列表标 VIP 角标）
    void searchQqSongs(const QString &keyword, int limit, QObject *ctx,
                       std::function<void(bool ok, const QList<Song> &songs, const QString &err)> cb);

    // 确保音频已下载到本地缓存并回调本地路径（已缓存立即回调；多个请求合并下载）
    void ensureAudioCached(const QString &neteaseId, QObject *ctx,
                           std::function<void(const QString &localPath, const QString &err)> cb);
    void prefetchAudio(const QString &neteaseId); // 预读下一首（静默，不弹错误）

    // 按歌曲来源（QQ 或网易云）统一下载/预读：QQ 缓存文件名为 qq_<qqMid>.mp3，网易保持 <neteaseId>.mp3
    void ensureSongAudioCached(const Song &s, QObject *ctx,
                               std::function<void(const QString &localPath, const QString &err)> cb);
    void prefetchSongAudio(const Song &s);

    // 封面缓存
    QPixmap coverPixmap(const QString &coverUrl) const; // 已缓存返回非空 QPixmap，未加载返回空图
    void ensureCover(const QString &coverUrl);          // 确保封面已加载（异步，完成后广播 coverReady）

    QString audioCacheDir() const;
    QString coverCacheDir() const;
    void clearAudioCache(); // 清理已下载的在线音频缓存

signals:
    void coverReady(const QString &coverUrl);

private:
    explicit OnlineMusic(QObject *parent = nullptr);
    ~OnlineMusic() override = default;

    // 带 Cookie 预热队列的 GET JSON 请求：业务 code == 200 才算成功
    void getJson(const QString &apiPath, const QUrlQuery &query, int timeoutMs, QObject *ctx,
                 std::function<void(const QJsonObject &obj, const QString &err)> cb);

    // 批量给候选 Song 列表过滤不可播项（按 batches 调 player/url），保持原顺序
    void filterPlayableSongs(const QList<Song> &candidates, QObject *ctx,
                             std::function<void(const QList<Song> &playable, const QString &err)> cb);

    void fetchPlayUrl(const QString &neteaseId, QObject *ctx,
                      std::function<void(const QString &url, const QString &err)> cb);
    void fetchQqPlayUrl(const QString &qqMid, const QString &qqMediaMid, QObject *ctx,
                        std::function<void(const QString &url, const QString &err)> cb);
    void ensureQqAudioCached(const QString &qqMid, const QString &qqMediaMid, QObject *ctx,
                             std::function<void(const QString &localPath, const QString &err)> cb);
    void ensureAudioByKey(const QString &cacheKey, QObject *ctx,
                          std::function<void(const QString &, const QString &)> cb,
                          std::function<void(std::function<void(const QString &, const QString &)>)> urlResolver,
                          const QString &referer);
    void startAudioDownload(const QString &cacheKey, const QString &url, const QString &referer);
    void getRawJson(const QString &urlStr, const QString &referer, int timeoutMs, QObject *ctx,
                    std::function<void(const QJsonObject &obj, const QString &err)> cb);

    struct AudioWaiter {
        QPointer<QObject> guard;
        std::function<void(const QString &, const QString &)> cb; // cb 为空表示静默预读
    };
    void finishAudioDownload(const QString &neteaseId, const QString &localPath, const QString &err);

    QNetworkAccessManager *m_nam = nullptr;
    bool m_cookieWarming = false;
    bool m_cookieReady = false;
    QList<std::function<void()>> m_cookieQueue;

    QHash<QString, QList<AudioWaiter>> m_audioWaiters; // neteaseId → 等待该曲下载完成的回调列表
    QHash<QString, QPixmap> m_coverMem;                // 内存封面缓存（url → QPixmap）
    QHash<QString, int> m_coverLoading;                // url → 是否正在加载（0/1）
};

#endif // SNOWAR_ONLINEMUSIC_H
