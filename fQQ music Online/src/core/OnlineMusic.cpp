#include "OnlineMusic.h"

#include "AppPaths.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSettings>
#include <QSharedPointer>
#include <QTimer>
#include <algorithm>

namespace {

const char *kApiBase = "https://music.163.com";
const char *kUa = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                  "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36";

QNetworkRequest makeRequest(const QString &urlStr, int timeoutMs,
                            const QString &referer = QStringLiteral("https://music.163.com/"))
{
    QUrl u(urlStr);
    QNetworkRequest req(u);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUa));
    req.setRawHeader("Referer", referer.toUtf8());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(timeoutMs);
    return req;
}

// 只保留字母数字，作为 QQ 音频缓存文件名片段，防止路径非法字符
QString safeCacheToken(const QString &raw)
{
    QString out;
    out.reserve(raw.size());
    for (const QChar c : raw) {
        if (c.isLetterOrNumber())
            out.append(c);
    }
    return out;
}

QString httpsUrl(const QString &u)
{
    QString out = u.trimmed();
    if (out.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive))
        out = QStringLiteral("https://") + out.mid(7);
    return out;
}

// 网易云数字 ID 转十进制字符串（避免浮点科学计数法）
QString jsonIdStr(const QJsonValue &v)
{
    if (v.isString())
        return v.toString().trimmed();
    return QString::number(qint64(v.toDouble()));
}

// 兼容 /api/song/detail（artists/album）与歌单 tracks（ar/al）两种 JSON 结构
Song parseSongObject(const QJsonObject &o)
{
    const QString nid = jsonIdStr(o.value(QStringLiteral("id")));
    Song s;
    s.id = QStringLiteral("ne:") + nid;
    s.neteaseId = nid;
    s.source = QStringLiteral("online");
    s.title = o.value(QStringLiteral("name")).toString().trimmed();
    s.durationMs = int(o.value(QStringLiteral("duration")).toDouble());

    QStringList artists;
    QJsonArray arr = o.value(QStringLiteral("artists")).toArray();
    if (arr.isEmpty())
        arr = o.value(QStringLiteral("ar")).toArray();
    for (const QJsonValue &a : arr)
        artists << a.toObject().value(QStringLiteral("name")).toString();
    s.artist = artists.join(QStringLiteral(" / "));

    QJsonObject alb = o.value(QStringLiteral("album")).toObject();
    if (alb.isEmpty())
        alb = o.value(QStringLiteral("al")).toObject();
    s.album = alb.value(QStringLiteral("name")).toString();
    s.coverUrl = httpsUrl(alb.value(QStringLiteral("picUrl")).toString());
    if (s.coverUrl.isEmpty())
        s.coverUrl = httpsUrl(alb.value(QStringLiteral("blurPicUrl")).toString());
    s.filePath.clear(); // 在线歌曲 filePath 始终留空，避免混入「本地下载」列表
    return s;
}

QList<OnlineMusic::PlaylistInfo> parsePlaylistArray(const QJsonArray &arr, int limit)
{
    QList<OnlineMusic::PlaylistInfo> out;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        OnlineMusic::PlaylistInfo p;
        p.id = jsonIdStr(o.value(QStringLiteral("id")));
        p.name = o.value(QStringLiteral("name")).toString();
        p.desc = o.value(QStringLiteral("description")).toString();
        p.coverUrl = httpsUrl(o.value(QStringLiteral("coverImgUrl")).toString());
        p.trackCount = o.value(QStringLiteral("trackCount")).toInt();
        if (p.id.isEmpty() || p.name.isEmpty())
            continue;
        out.append(p);
        if (out.size() >= limit)
            break;
    }
    return out;
}

// 按 id 批量请求歌曲详情（并发分批，每批 40 个 ID）
void fetchSongDetailsBatch(QNetworkAccessManager *nam, const QStringList &ids,
                           std::function<void(const QHash<QString, Song> &)> cb)
{
    auto byId = QSharedPointer<QHash<QString, Song>>::create();
    if (ids.isEmpty()) {
        cb(*byId);
        return;
    }
    const int batchSize = 40;
    const int batches = (ids.size() + batchSize - 1) / batchSize;
    auto remain = QSharedPointer<int>::create(batches);
    for (int b = 0; b < batches; ++b) {
        const QStringList part = ids.mid(b * batchSize, batchSize);
        QJsonArray arr;
        for (const QString &id : part)
            arr.append(QString(id).toLongLong());
        QUrl url(QString::fromLatin1(kApiBase) + QStringLiteral("/api/song/detail"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("ids"), QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
        url.setQuery(q);
        QNetworkReply *reply = nam->get(makeRequest(url.toString(), 10000));
        QObject::connect(reply, &QNetworkReply::finished, nam, [reply, byId, remain, cb]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
                const QJsonArray songs = doc.object().value(QStringLiteral("songs")).toArray();
                for (const QJsonValue &v : songs) {
                    const Song s = parseSongObject(v.toObject());
                    if (!s.neteaseId.isEmpty())
                        (*byId)[s.neteaseId] = s;
                }
            }
            if (--(*remain) == 0)
                cb(*byId);
        });
    }
}

} // namespace

OnlineMusic &OnlineMusic::inst()
{
    static OnlineMusic *s_inst = new OnlineMusic();
    return *s_inst;
}

OnlineMusic::OnlineMusic(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
}

QString OnlineMusic::audioCacheDir() const
{
    const QString dir = AppPaths::dataRoot() + QStringLiteral("/online_cache/audio");
    QDir().mkpath(dir);
    return dir;
}

QString OnlineMusic::coverCacheDir() const
{
    const QString dir = AppPaths::dataRoot() + QStringLiteral("/online_cache/covers");
    QDir().mkpath(dir);
    return dir;
}

void OnlineMusic::clearAudioCache()
{
    QDir d(audioCacheDir());
    d.removeRecursively();
    QDir().mkpath(audioCacheDir());
}

void OnlineMusic::getJson(const QString &apiPath, const QUrlQuery &query, int timeoutMs,
                          QObject *ctx, std::function<void(const QJsonObject &, const QString &)> cb)
{
    auto run = [this, apiPath, query, timeoutMs, ctx, cb]() {
        QPointer<QObject> guard(ctx);
        QUrl url(QString::fromLatin1(kApiBase) + apiPath);
        url.setQuery(query);
        QNetworkReply *reply = m_nam->get(makeRequest(url.toString(), timeoutMs));
        connect(reply, &QNetworkReply::finished, this, [reply, guard, cb]() {
            reply->deleteLater();
            if (!guard)
                return;
            if (reply->error() != QNetworkReply::NoError) {
                cb(QJsonObject(), reply->errorString());
                return;
            }
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            if (status != 200 || !doc.isObject()) {
                cb(QJsonObject(), QStringLiteral("网络响应异常（HTTP %1）").arg(status));
                return;
            }
            const QJsonObject obj = doc.object();
            const int code = obj.value(QStringLiteral("code")).toInt(-1);
            if (code != 200) {
                cb(QJsonObject(), QStringLiteral("服务端返回错误码 %1").arg(code));
                return;
            }
            cb(obj, QString());
        });
    };

    if (m_cookieReady) {
        run();
        return;
    }
    m_cookieQueue.append(run);
    if (m_cookieWarming)
        return;
    m_cookieWarming = true;
    // 先请求首页预热 Cookie（网易公开接口带会话 Cookie 更稳），预热完成或失败后统一放行队列
    QNetworkRequest req(makeRequest(QString::fromLatin1(kApiBase) + QStringLiteral("/"), 6000));
    QNetworkReply *warm = m_nam->get(req);
    connect(warm, &QNetworkReply::finished, this, [this, warm]() {
        warm->deleteLater();
        m_cookieWarming = false;
        m_cookieReady = true;
        const auto queue = m_cookieQueue;
        m_cookieQueue.clear();
        for (const auto &fn : queue)
            fn();
    });
}

void OnlineMusic::getRawJson(const QString &urlStr, const QString &referer, int timeoutMs, QObject *ctx,
                             std::function<void(const QJsonObject &, const QString &)> cb)
{
    QPointer<QObject> guard(ctx);
    QPointer<OnlineMusic> self(this);
    QNetworkReply *reply = m_nam->get(makeRequest(urlStr, timeoutMs, referer));
    connect(reply, &QNetworkReply::finished, this, [reply, guard, self, cb]() {
        reply->deleteLater();
        if (!guard || !self)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            cb(QJsonObject(), QStringLiteral("网络请求失败：%1").arg(reply->errorString()));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (status != 200 || !doc.isObject()) {
            cb(QJsonObject(), QStringLiteral("网络响应异常（HTTP %1）").arg(status));
            return;
        }
        cb(doc.object(), QString());
    });
}

void OnlineMusic::searchQqSongs(
    const QString &keyword, int limit, QObject *ctx,
    std::function<void(bool, const QList<Song> &, const QString &)> cb)
{
    const QString kw = keyword.trimmed();
    if (kw.isEmpty()) {
        QTimer::singleShot(0, ctx, [cb]() { cb(true, QList<Song>(), QString()); });
        return;
    }
    QUrl url(QStringLiteral("https://c.y.qq.com/soso/fcgi-bin/client_search_cp"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("w"), kw);
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    q.addQueryItem(QStringLiteral("p"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("n"), QString::number(qBound(1, limit, 50)));
    q.addQueryItem(QStringLiteral("cr"), QStringLiteral("1"));
    url.setQuery(q);

    getRawJson(url.toString(), QStringLiteral("https://y.qq.com/"), 10000, ctx,
               [limit, cb](const QJsonObject &obj, const QString &err) {
                   if (!err.isEmpty()) {
                       cb(false, QList<Song>(), err);
                       return;
                   }
                   const int code = obj.value(QStringLiteral("code")).toInt(-1);
                   if (code != 0) {
                       cb(false, QList<Song>(), QStringLiteral("QQ音乐搜索返回错误码 %1").arg(code));
                       return;
                   }
                   const QJsonArray arr = obj.value(QStringLiteral("data")).toObject()
                                              .value(QStringLiteral("song")).toObject()
                                              .value(QStringLiteral("list")).toArray();
                   QList<Song> out;
                   for (const QJsonValue &v : arr) {
                       const QJsonObject o = v.toObject();
                       const QString mid = o.value(QStringLiteral("songmid")).toString().trimmed();
                       const QString title = o.value(QStringLiteral("songname")).toString().trimmed();
                       if (mid.isEmpty() || title.isEmpty())
                           continue;
                       Song s;
                       s.id = QStringLiteral("qq:") + mid;
                       s.source = QStringLiteral("online");
                       s.qqMid = mid;
                       s.qqMediaMid = o.value(QStringLiteral("strMediaMid")).toString().trimmed();
                       if (s.qqMediaMid.isEmpty())
                           s.qqMediaMid = mid;
                       s.neteaseId.clear(); // 留空：歌词服务会按歌名+歌手+时长去网易匹配 YRC
                       s.title = title;
                       QStringList artists;
                       for (const QJsonValue &av : o.value(QStringLiteral("singer")).toArray()) {
                           const QString an = av.toObject().value(QStringLiteral("name")).toString().trimmed();
                           if (!an.isEmpty())
                               artists << an;
                       }
                       s.artist = artists.join(QStringLiteral(" / "));
                       s.album = o.value(QStringLiteral("albumname")).toString().trimmed();
                       s.durationMs = qRound(o.value(QStringLiteral("interval")).toDouble()) * 1000;
                       s.platformVip = (o.value(QStringLiteral("pay")).toObject()
                                            .value(QStringLiteral("payplay")).toInt() != 0);
                       const QString albMid = o.value(QStringLiteral("albummid")).toString().trimmed();
                       if (!albMid.isEmpty()) {
                           s.coverUrl = QStringLiteral("https://y.gtimg.cn/music/photo_new/T002R300x300M000")
                                        + albMid + QStringLiteral(".jpg");
                       }
                       s.filePath.clear();
                       out.append(s);
                       if (out.size() >= limit)
                           break;
                   }
                   cb(true, out, QString());
               });
}

void OnlineMusic::fetchPlaylistMeta(const QString &playlistId, QObject *ctx,
                                    std::function<void(const PlaylistInfo &, const QString &)> cb)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("id"), playlistId);
    getJson(QStringLiteral("/api/v6/playlist/detail"), q, 10000, ctx,
            [cb](const QJsonObject &obj, const QString &err) {
                PlaylistInfo info;
                if (!err.isEmpty()) {
                    cb(info, err);
                    return;
                }
                const QJsonObject pl = obj.value(QStringLiteral("playlist")).toObject();
                info.id = jsonIdStr(pl.value(QStringLiteral("id")));
                info.name = pl.value(QStringLiteral("name")).toString();
                info.desc = pl.value(QStringLiteral("description")).toString();
                info.coverUrl = httpsUrl(pl.value(QStringLiteral("coverImgUrl")).toString());
                info.trackCount = pl.value(QStringLiteral("trackCount")).toInt();
                info.isChart = (info.id == QLatin1String("19723756") ||
                                info.id == QLatin1String("3779629") ||
                                info.id == QLatin1String("3778678") ||
                                info.id == QLatin1String("2884035"));
                if (info.name.isEmpty()) {
                    cb(info, QStringLiteral("歌单不存在或已下架"));
                    return;
                }
                cb(info, QString());
            });
}

void OnlineMusic::searchPlaylists(const QString &keyword, int limit, QObject *ctx,
                                  std::function<void(const QList<PlaylistInfo> &, const QString &)> cb)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("s"), keyword);
    q.addQueryItem(QStringLiteral("type"), QStringLiteral("1000"));
    q.addQueryItem(QStringLiteral("limit"), QString::number(qMax(1, limit)));
    getJson(QStringLiteral("/api/search/get/web"), q, 10000, ctx,
            [limit, cb](const QJsonObject &obj, const QString &err) {
                if (!err.isEmpty()) {
                    cb(QList<PlaylistInfo>(), err);
                    return;
                }
                const QJsonArray arr = obj.value(QStringLiteral("result")).toObject()
                                           .value(QStringLiteral("playlists")).toArray();
                QList<PlaylistInfo> out = parsePlaylistArray(arr, limit);
                // 按播放量从高到低排序（数据里带 playCount 时更有代表性，若无则保持原序）
                cb(out, QString());
            });
}

void OnlineMusic::fetchPlayablePlaylist(
    const QString &playlistId, int maxTracks, QObject *ctx,
    std::function<void(bool, const QList<Song> &, const PlaylistInfo &, const QString &)> cb)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("id"), playlistId);
    getJson(QStringLiteral("/api/v6/playlist/detail"), q, 10000, ctx,
            [this, maxTracks, ctx, cb](const QJsonObject &obj, const QString &err) {
                PlaylistInfo info;
                if (!err.isEmpty()) {
                    cb(false, QList<Song>(), info, err);
                    return;
                }
                const QJsonObject pl = obj.value(QStringLiteral("playlist")).toObject();
                info.id = jsonIdStr(pl.value(QStringLiteral("id")));
                info.name = pl.value(QStringLiteral("name")).toString();
                info.desc = pl.value(QStringLiteral("description")).toString();
                info.coverUrl = httpsUrl(pl.value(QStringLiteral("coverImgUrl")).toString());
                info.trackCount = pl.value(QStringLiteral("trackCount")).toInt();

                QStringList ids;
                const QJsonArray tids = pl.value(QStringLiteral("trackIds")).toArray();
                for (const QJsonValue &v : tids) {
                    const QString id = jsonIdStr(v.toObject().value(QStringLiteral("id")));
                    if (!id.isEmpty())
                        ids << id;
                    if (ids.size() >= maxTracks)
                        break;
                }
                if (ids.isEmpty()) {
                    // 兜底：部分歌单只在 tracks 字段返回列表
                    const QJsonArray ts = pl.value(QStringLiteral("tracks")).toArray();
                    for (const QJsonValue &v : ts) {
                        const QString id = jsonIdStr(v.toObject().value(QStringLiteral("id")));
                        if (!id.isEmpty())
                            ids << id;
                        if (ids.size() >= maxTracks)
                            break;
                    }
                }
                if (ids.isEmpty()) {
                    cb(false, QList<Song>(), info, QStringLiteral("歌单为空或无法读取曲目列表"));
                    return;
                }

                // 拉歌曲详情（所有批次并发完成后统一过滤不可播项）
                fetchSongDetailsBatch(m_nam, ids, [this, ids, info, ctx, cb](const QHash<QString, Song> &byId) {
                    QList<Song> ordered;
                    for (const QString &id : ids) {
                        if (byId.contains(id))
                            ordered.append(byId.value(id));
                    }
                    filterPlayableSongs(ordered, ctx,
                                        [info, cb](const QList<Song> &playable, const QString &ferr) {
                                            cb(true, playable, info, ferr); // 过滤后为空也返回 ok=true
                                        });
                });
            });
}

void OnlineMusic::filterPlayableSongs(
    const QList<Song> &candidates, QObject *ctx,
    std::function<void(const QList<Song> &, const QString &)> cb)
{
    if (candidates.isEmpty()) {
        cb(QList<Song>(), QString());
        return;
    }

    // 收集所有候选网易云 ID，并发分批查 player/url，用 url 非空判定非会员可播
    QStringList ids;
    for (const Song &s : candidates)
        ids << s.neteaseId;

    auto playableIds = QSharedPointer<QSet<QString>>::create();
    auto gotAny = QSharedPointer<bool>::create(false);
    const int batchSize = 30;
    const int batches = (ids.size() + batchSize - 1) / batchSize;
    auto remain = QSharedPointer<int>::create(batches);
    QPointer<QObject> guard(ctx);
    QPointer<QObject> self(this);

    for (int b = 0; b < batches; ++b) {
        const QStringList part = ids.mid(b * batchSize, batchSize);
        QJsonArray arr;
        for (const QString &id : part)
            arr.append(id.toLongLong());

        QUrl url(QString::fromLatin1(kApiBase) + QStringLiteral("/api/song/enhance/player/url"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("ids"),
                       QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
        q.addQueryItem(QStringLiteral("br"), QStringLiteral("128000"));
        url.setQuery(q);

        QNetworkReply *reply = m_nam->get(makeRequest(url.toString(), 10000));
        connect(reply, &QNetworkReply::finished, this, [reply, playableIds, gotAny, remain, guard, self, candidates, cb]() {
            reply->deleteLater();
            if (!self || !guard)
                return;
            if (reply->error() == QNetworkReply::NoError) {
                *gotAny = true;
                const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
                const QJsonArray data = doc.object().value(QStringLiteral("data")).toArray();
                for (const QJsonValue &v : data) {
                    const QJsonObject o = v.toObject();
                    const QString urlStr = o.value(QStringLiteral("url")).toString();
                    if (!urlStr.isEmpty() && o.value(QStringLiteral("code")).toInt() == 200)
                        playableIds->insert(jsonIdStr(o.value(QStringLiteral("id"))));
                }
            }
            if (--(*remain) == 0) {
                if (!*gotAny) {
                    cb(QList<Song>(), QStringLiteral("查询播放地址超时，请检查网络后重试"));
                    return;
                }
                QList<Song> out;
                for (const Song &s : candidates) {
                    if (playableIds->contains(s.neteaseId))
                        out.append(s);
                }
                cb(out, QString());
            }
        });
    }
}

void OnlineMusic::searchPlayableSongs(
    const QString &keyword, int limit, QObject *ctx,
    std::function<void(bool, const QList<Song> &, const QString &)> cb)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("s"), keyword.trimmed());
    q.addQueryItem(QStringLiteral("type"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("limit"), QString::number(qBound(10, limit * 2, 50)));
    getJson(QStringLiteral("/api/search/get/web"), q, 10000, ctx,
            [this, limit, ctx, cb](const QJsonObject &obj, const QString &err) {
                if (!err.isEmpty()) {
                    cb(false, QList<Song>(), err);
                    return;
                }
                const QJsonArray arr = obj.value(QStringLiteral("result")).toObject()
                                           .value(QStringLiteral("songs")).toArray();
                QList<Song> cands;
                QStringList ids;
                for (const QJsonValue &v : arr) {
                    const Song s = parseSongObject(v.toObject());
                    if (!s.title.isEmpty() && !s.neteaseId.isEmpty()) {
                        cands.append(s);
                        ids << s.neteaseId;
                    }
                }
                // 搜索接口的 album 不带 picUrl（只有 picId），需批量查 song/detail 补齐真实封面 URL
                QPointer<QObject> guard(ctx);
                QPointer<OnlineMusic> self(this);
                fetchSongDetailsBatch(m_nam, ids, [self, guard, cands, limit, cb](const QHash<QString, Song> &byId) {
                    if (!self || !guard)
                        return;
                    QList<Song> merged = cands;
                    for (Song &s : merged) {
                        if (byId.contains(s.neteaseId) && !byId.value(s.neteaseId).coverUrl.isEmpty())
                            s.coverUrl = byId.value(s.neteaseId).coverUrl;
                    }
                    self->filterPlayableSongs(merged, guard, [limit, cb](const QList<Song> &playable, const QString &ferr) {
                        QList<Song> out = playable.mid(0, limit);
                        cb(ferr.isEmpty(), out, ferr);
                    });
                });
            });
}

void OnlineMusic::fetchPlayUrl(const QString &neteaseId, QObject *ctx,
                              std::function<void(const QString &, const QString &)> cb)
{
    QUrl url(QString::fromLatin1(kApiBase) + QStringLiteral("/api/song/enhance/player/url"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("ids"), QStringLiteral("[") + neteaseId + QStringLiteral("]"));
    q.addQueryItem(QStringLiteral("br"), QStringLiteral("128000"));
    url.setQuery(q);
    QNetworkReply *reply = m_nam->get(makeRequest(url.toString(), 10000));
    connect(reply, &QNetworkReply::finished, this, [this, reply, neteaseId, ctx, cb]() {
        reply->deleteLater();
        if (!QPointer<QObject>(ctx))
            return;
        if (reply->error() != QNetworkReply::NoError) {
            cb(QString(), QStringLiteral("获取播放地址失败：%1").arg(reply->errorString()));
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QJsonArray data = doc.object().value(QStringLiteral("data")).toArray();
        for (const QJsonValue &v : data) {
            const QJsonObject o = v.toObject();
            if (jsonIdStr(o.value(QStringLiteral("id"))) != neteaseId)
                continue;
            const QString u = o.value(QStringLiteral("url")).toString();
            if (!u.isEmpty() && o.value(QStringLiteral("code")).toInt() == 200) {
                cb(httpsUrl(u), QString());
                return;
            }
        }
        cb(QString(), QStringLiteral("该歌曲已下架或仅限会员在线播放"));
    });
}

void OnlineMusic::fetchQqPlayUrl(
    const QString &qqMid, const QString &qqMediaMid, QObject *ctx,
    std::function<void(const QString &, const QString &)> cb)
{
    if (qqMid.isEmpty()) {
        QTimer::singleShot(0, ctx, [cb]() { cb(QString(), QStringLiteral("缺少 QQ音乐 曲目 ID")); });
        return;
    }
    const QString mediaMid = qqMediaMid.isEmpty() ? qqMid : qqMediaMid;
    const QString filename = QStringLiteral("M500") + mediaMid + QStringLiteral(".mp3");

    QJsonObject param;
    param.insert(QStringLiteral("guid"), QStringLiteral("10000"));
    param.insert(QStringLiteral("songmid"), QJsonArray{qqMid});
    param.insert(QStringLiteral("songtype"), QJsonArray{0});
    param.insert(QStringLiteral("uin"), QStringLiteral("0"));
    param.insert(QStringLiteral("loginflag"), 1);
    param.insert(QStringLiteral("platform"), QStringLiteral("20"));
    param.insert(QStringLiteral("filename"), QJsonArray{filename});

    QJsonObject reqObj;
    QJsonObject req0;
    req0.insert(QStringLiteral("module"), QStringLiteral("vkey.GetVkeyServer"));
    req0.insert(QStringLiteral("method"), QStringLiteral("CgiGetVkey"));
    req0.insert(QStringLiteral("param"), param);
    reqObj.insert(QStringLiteral("req_0"), req0);
    QJsonObject comm;
    comm.insert(QStringLiteral("uin"), QStringLiteral("0"));
    comm.insert(QStringLiteral("format"), QStringLiteral("json"));
    comm.insert(QStringLiteral("ct"), 24);
    comm.insert(QStringLiteral("cv"), 0);
    reqObj.insert(QStringLiteral("comm"), comm);

    QUrl url(QStringLiteral("https://u.y.qq.com/cgi-bin/musicu.fcg"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    q.addQueryItem(QStringLiteral("data"), QString::fromUtf8(QJsonDocument(reqObj).toJson(QJsonDocument::Compact)));
    url.setQuery(q);

    getRawJson(url.toString(), QStringLiteral("https://y.qq.com/"), 10000, ctx,
               [qqMid, cb](const QJsonObject &obj, const QString &err) {
                   if (!err.isEmpty()) {
                       cb(QString(), QStringLiteral("获取 QQ音乐 播放地址失败：%1").arg(err));
                       return;
                   }
                   const QJsonArray infos = obj.value(QStringLiteral("req_0")).toObject()
                                                .value(QStringLiteral("data")).toObject()
                                                .value(QStringLiteral("midurlinfo")).toArray();
                   for (const QJsonValue &v : infos) {
                       const QJsonObject info = v.toObject();
                       const QString purl = info.value(QStringLiteral("purl")).toString();
                       const int result = info.value(QStringLiteral("result")).toInt(-1);
                       if (!purl.isEmpty() && result == 0) {
                           QString full = purl.startsWith(QStringLiteral("http"), Qt::CaseInsensitive)
                                              ? purl : QStringLiteral("https://dl.stream.qqmusic.qq.com/") + purl;
                           cb(httpsUrl(full), QString());
                           return;
                       }
                       // 104003：会员/版权拦截（未登录无 VIP Cookie 时无法获取完整音频）
                       if (result == 104003 || result == 104004) {
                           cb(QString(), QStringLiteral("该曲需 QQ音乐 会员，暂时无法播放"));
                           return;
                       }
                   }
                   cb(QString(), QStringLiteral("QQ音乐暂无该曲可用播放资源"));
               });
}

void OnlineMusic::ensureAudioCached(
    const QString &neteaseId, QObject *ctx,
    std::function<void(const QString &, const QString &)> cb)
{
    ensureAudioByKey(neteaseId, ctx, cb,
                     [this, neteaseId](std::function<void(const QString &, const QString &)> done) {
                         fetchPlayUrl(neteaseId, this, done);
                     },
                     QStringLiteral("https://music.163.com/"));
}

void OnlineMusic::prefetchAudio(const QString &neteaseId)
{
    ensureAudioCached(neteaseId, this, nullptr); // cb 为空表示静默预读，不抛错
}

void OnlineMusic::ensureQqAudioCached(
    const QString &qqMid, const QString &qqMediaMid, QObject *ctx,
    std::function<void(const QString &, const QString &)> cb)
{
    const QString key = QStringLiteral("qq_") + safeCacheToken(qqMid);
    ensureAudioByKey(key, ctx, cb,
                     [this, qqMid, qqMediaMid](std::function<void(const QString &, const QString &)> done) {
                         fetchQqPlayUrl(qqMid, qqMediaMid, this, done);
                     },
                     QStringLiteral("https://y.qq.com/"));
}

void OnlineMusic::ensureSongAudioCached(
    const Song &s, QObject *ctx,
    std::function<void(const QString &, const QString &)> cb)
{
    if (s.isQqOnline())
        ensureQqAudioCached(s.qqMid, s.qqMediaMid, ctx, cb);
    else
        ensureAudioCached(s.neteaseId, ctx, cb);
}

void OnlineMusic::prefetchSongAudio(const Song &s)
{
    if (s.isQqOnline())
        ensureQqAudioCached(s.qqMid, s.qqMediaMid, this, nullptr);
    else
        prefetchAudio(s.neteaseId);
}

void OnlineMusic::ensureAudioByKey(
    const QString &cacheKey, QObject *ctx,
    std::function<void(const QString &, const QString &)> cb,
    std::function<void(std::function<void(const QString &, const QString &)>)> urlResolver,
    const QString &referer)
{
    if (cacheKey.isEmpty()) {
        QTimer::singleShot(0, ctx, [cb]() {
            if (cb) // 静默预读时 cb 为空，也要判空保护
                cb(QString(), QStringLiteral("歌曲缺少在线 ID"));
        });
        return;
    }

    const QString path = audioCacheDir() + QLatin1Char('/') + cacheKey + QStringLiteral(".mp3");
    const bool alreadyDownloading = m_audioWaiters.contains(cacheKey);

    if (QFileInfo::exists(path) && QFileInfo(path).size() > 20000) {
        QPointer<QObject> guard(ctx);
        QTimer::singleShot(0, this, [guard, path, cb]() {
            if (guard && cb) // 预读 prefetchAudio 传入空 cb，缓存命中时绝不能调用空 std::function
                cb(path, QString());
        });
        return;
    }

    AudioWaiter w;
    w.guard = ctx;
    w.cb = cb;
    m_audioWaiters[cacheKey].append(w);
    if (alreadyDownloading)
        return; // 合并到正在进行的下载中

    // 下载前先实时获取最新直链（直链有时效性，不做持久化缓存）
    urlResolver([this, cacheKey, path, referer](const QString &url, const QString &err) {
        if (!err.isEmpty()) {
            finishAudioDownload(cacheKey, QString(), err);
            return;
        }
        if (QFileInfo::exists(path) && QFileInfo(path).size() > 20000) {
            finishAudioDownload(cacheKey, path, QString());
            return;
        }
        startAudioDownload(cacheKey, url, referer);
    });
}

void OnlineMusic::startAudioDownload(const QString &cacheKey, const QString &url, const QString &referer)
{
    const QString finalPath = audioCacheDir() + QLatin1Char('/') + cacheKey + QStringLiteral(".mp3");
    const QString partPath = finalPath + QStringLiteral(".part");

    QFile *file = new QFile(partPath);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        delete file;
        finishAudioDownload(cacheKey, QString(), QStringLiteral("无法创建音频缓存文件"));
        return;
    }

    QNetworkReply *reply = m_nam->get(makeRequest(httpsUrl(url), 45000, referer));
    connect(reply, &QNetworkReply::readyRead, this, [reply, file]() {
        const QByteArray chunk = reply->readAll();
        if (!chunk.isEmpty())
            file->write(chunk);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, partPath, finalPath, cacheKey]() {
        // 读取剩余字节并关闭文件
        if (file->isOpen()) {
            const QByteArray tail = reply->readAll();
            if (!tail.isEmpty())
                file->write(tail);
            file->flush();
            file->close();
        }
        const qint64 size = file->size();
        delete file;
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool okStatus = (status == 200 || status == 206 || status == 0);
        if (reply->error() != QNetworkReply::NoError || !okStatus || size < 20000) {
            QFile::remove(partPath);
            finishAudioDownload(cacheKey, QString(),
                                QStringLiteral("音频下载失败（%1）").arg(reply->errorString()));
            return;
        }
        QFile::remove(finalPath);
        if (!QFile::rename(partPath, finalPath)) {
            QFile::remove(partPath);
            finishAudioDownload(cacheKey, QString(), QStringLiteral("缓存文件重命名失败"));
            return;
        }
        finishAudioDownload(cacheKey, finalPath, QString());
    });
}

void OnlineMusic::finishAudioDownload(const QString &cacheKey, const QString &localPath, const QString &err)
{
    const QList<AudioWaiter> list = m_audioWaiters.take(cacheKey);
    for (const AudioWaiter &w : list) {
        if (w.cb && w.guard)
            w.cb(localPath, err);
    }
}

QPixmap OnlineMusic::coverPixmap(const QString &coverUrl) const
{
    return m_coverMem.value(coverUrl);
}

void OnlineMusic::ensureCover(const QString &coverUrl)
{
    if (coverUrl.isEmpty() || m_coverMem.contains(coverUrl) || m_coverLoading.value(coverUrl, 0) != 0)
        return;

    const QByteArray hash = QCryptographicHash::hash(coverUrl.toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString diskPath = coverCacheDir() + QLatin1Char('/') + QString::fromLatin1(hash) + QStringLiteral(".jpg");
    if (QFileInfo::exists(diskPath)) {
        QPixmap pm(diskPath);
        if (!pm.isNull()) {
            m_coverMem.insert(coverUrl, pm);
            QTimer::singleShot(0, this, [this, coverUrl]() { emit coverReady(coverUrl); });
            return;
        }
    }

    m_coverLoading.insert(coverUrl, 1);
    // 网易图片服务器支持 ?param=300y300 缩略参数，一次拿 300px 兼顾列表缩略图与歌单封面
    QString reqUrl = httpsUrl(coverUrl);
    if (reqUrl.contains(QLatin1String("music.126.net")) && !reqUrl.contains(QLatin1String("param=")))
        reqUrl += QStringLiteral("?param=300y300");

    QNetworkReply *reply = m_nam->get(makeRequest(reqUrl, 10000));
    connect(reply, &QNetworkReply::finished, this, [this, reply, coverUrl, diskPath]() {
        reply->deleteLater();
        m_coverLoading.insert(coverUrl, -1); // 默认标失败，防止同一失效 URL 在重绘时无限重试
        if (reply->error() != QNetworkReply::NoError)
            return;
        const QByteArray data = reply->readAll();
        QPixmap pm;
        if (!pm.loadFromData(data) || pm.isNull())
            return;
        if (pm.width() > 400 || pm.height() > 400)
            pm = pm.scaled(400, 400, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_coverMem.insert(coverUrl, pm);
        pm.save(diskPath, "JPG", 88);
        m_coverLoading.insert(coverUrl, 2);
        emit coverReady(coverUrl);
    });
}
