#include "LyricsService.h"

#include "AppPaths.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

namespace {
const char kUserAgent[] = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) SnowarMusic/1.0";
}

LyricsService::LyricsService(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
}

QString LyricsService::cacheDir()
{
    if (m_cacheDir.isEmpty())
        m_cacheDir = AppPaths::lyricsDir(); // 随数据根（软件文件夹）走
    return m_cacheDir;
}

QString LyricsService::cacheFileFor(const QString &songId)
{
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(songId.toUtf8(), QCryptographicHash::Sha1).toHex());
    return cacheDir() + QLatin1Char('/') + hash + QStringLiteral(".lrc");
}

Lyrics LyricsService::lyricsFor(const Song &song)
{
    if (song.id.isEmpty())
        return Lyrics();
    const auto it = m_cache.constFind(song.id);
    if (it != m_cache.constEnd())
        return it.value();

    // 1) 同目录同名 .yrc（逐字）优先，其次 .lrc（逐字/行级皆可）
    Lyrics ly = Lyrics::loadForSong(song);
    if (!ly.isEmpty()) {
        m_cache.insert(song.id, ly);
        return ly;
    }

    // 2) 磁盘缓存（之前联网取回的歌词文本）
    QFile f(cacheFileFor(song.id));
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QByteArray data = f.readAll();
        QString text = QString::fromUtf8(data);
        if (text.contains(QChar(0xFFFD)))
            text = QString::fromLocal8Bit(data);
        const Lyrics cached = Lyrics::fromText(text);
        if (!cached.isEmpty()) {
            m_cache.insert(song.id, cached);
            return cached;
        }
    }

    m_cache.insert(song.id, Lyrics());
    return Lyrics();
}

void LyricsService::requestOnline(const Song &song)
{
    if (song.id.isEmpty() || m_tried.contains(song.id) || m_inflight.contains(song.id))
        return;
    if (song.title.trimmed().isEmpty()) {
        m_tried.insert(song.id);
        return;
    }

    // 已知网易云歌曲 ID（NCM 元数据里带）：直接查逐字歌词
    const QString id = song.neteaseId.trimmed();
    if (!id.isEmpty()) {
        fetchLyricById(song, id);
        return;
    }

    // 否则按「歌名 歌手」搜索候选，再用时长（±2.5s）确认，避免匹配到翻唱/伴奏
    // 导入的本地文件若没解析出歌手（占位「本地导入」），只用歌名搜索
    const QString artist = song.artist.trimmed();
    const bool artistKnown = !artist.isEmpty() && artist != QStringLiteral("本地导入")
                             && artist != QStringLiteral("未知歌手");
    const QString keyword = artistKnown ? song.title.trimmed() + QLatin1Char(' ') + artist
                                        : song.title.trimmed();

    m_inflight.insert(song.id);
    QUrl url(QStringLiteral("https://music.163.com/api/search/get/web"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("s"), keyword);
    q.addQueryItem(QStringLiteral("type"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("5"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setRawHeader("Referer", "https://music.163.com/");
    req.setTransferTimeout(8000);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, song]() {
        reply->deleteLater();
        QString picked;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonArray songs = doc.object().value(QStringLiteral("result")).toObject()
                                         .value(QStringLiteral("songs")).toArray();
            for (const QJsonValue &v : songs) {
                const QJsonObject o = v.toObject();
                const qint64 dur = qint64(o.value(QStringLiteral("duration")).toDouble());
                if (song.durationMs > 0 && qAbs(dur - song.durationMs) > 2500)
                    continue;
                const QString candId = QString::number(qint64(o.value(QStringLiteral("id")).toDouble()));
                if (!candId.isEmpty() && candId != QLatin1String("0")) {
                    picked = candId;
                    break;
                }
            }
        }
        if (picked.isEmpty()) {
            m_inflight.remove(song.id);
            m_tried.insert(song.id);
            return;
        }
        fetchLyricById(song, picked); // 保持 in-flight 直到歌词请求结束
    });
}

void LyricsService::fetchLyricById(const Song &song, const QString &neteaseId)
{
    m_inflight.insert(song.id);
    QUrl url(QStringLiteral("https://music.163.com/api/song/lyric"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("id"), neteaseId);
    q.addQueryItem(QStringLiteral("lv"), QStringLiteral("-1"));
    q.addQueryItem(QStringLiteral("kv"), QStringLiteral("-1"));
    q.addQueryItem(QStringLiteral("tv"), QStringLiteral("-1"));
    q.addQueryItem(QStringLiteral("yv"), QStringLiteral("-1"));
    q.addQueryItem(QStringLiteral("ytv"), QStringLiteral("-1"));
    q.addQueryItem(QStringLiteral("lrcType"), QStringLiteral("1"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setRawHeader("Referer", "https://music.163.com/");
    req.setTransferTimeout(8000);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, song]() {
        reply->deleteLater();
        m_inflight.remove(song.id);
        m_tried.insert(song.id);
        if (reply->error() != QNetworkReply::NoError)
            return;

        bool wordLevel = false;
        const QString text = pickLyricText(reply->readAll(), &wordLevel);
        if (text.trimmed().isEmpty())
            return;
        const Lyrics ly = Lyrics::fromText(text);
        if (ly.isEmpty())
            return;

        const Lyrics existing = m_cache.value(song.id);
        if (existing.hasWordTimings())
            return; // 已有逐字歌词，不降级覆盖
        if (!existing.isEmpty() && !ly.hasWordTimings())
            return; // 本地已有行级歌词，联网结果也是行级：无需替换

        m_cache.insert(song.id, ly);
        QFile f(cacheFileFor(song.id));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(text.toUtf8());
            f.close();
        }
        emit lyricsAvailable(song.id);
    });
}

QString LyricsService::pickLyricText(const QByteArray &body, bool *wordLevel)
{
    if (wordLevel)
        *wordLevel = false;
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject())
        return QString();
    const QJsonObject root = doc.object();

    // 优先逐字歌词 yrc；确认解析出逐字时间轴才采用
    const QString yrc = root.value(QStringLiteral("yrc")).toObject().value(QStringLiteral("lyric")).toString();
    if (!yrc.trimmed().isEmpty()) {
        const Lyrics test = Lyrics::fromText(yrc);
        if (test.hasWordTimings()) {
            if (wordLevel)
                *wordLevel = true;
            return yrc;
        }
    }
    const QString lrc = root.value(QStringLiteral("lrc")).toObject().value(QStringLiteral("lyric")).toString();
    if (!lrc.trimmed().isEmpty())
        return lrc;
    return QString();
}
