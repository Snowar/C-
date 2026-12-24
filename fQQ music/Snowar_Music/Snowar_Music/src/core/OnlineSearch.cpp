#include "OnlineSearch.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

OnlineSearch::OnlineSearch(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
}

void OnlineSearch::cancel()
{
    if (!m_reply)
        return;
    QNetworkReply *reply = m_reply;
    m_reply.clear();
    reply->disconnect(this); // 主动取消不触发 failed
    reply->abort();
    reply->deleteLater();
}

void OnlineSearch::search(const QString &keyword)
{
    const QString kw = keyword.trimmed();
    if (kw.isEmpty())
        return;
    cancel();
    m_keyword = kw;

    QUrl url(QStringLiteral("https://itunes.apple.com/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("term"), kw);
    query.addQueryItem(QStringLiteral("media"), QStringLiteral("music"));
    query.addQueryItem(QStringLiteral("entity"), QStringLiteral("song"));
    query.addQueryItem(QStringLiteral("limit"), QStringLiteral("25"));
    url.setQuery(query);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SnowarMusic/1.0 (Qt6 desktop demo)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(9000); // 9 秒无进展即判超时

    emit started(kw);

    QNetworkReply *reply = m_nam->get(req);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, kw]() {
        reply->deleteLater();
        if (m_reply == reply)
            m_reply.clear();

        if (reply->error() != QNetworkReply::NoError) {
            emit failed(kw, reply->errorString());
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status != 200) {
            emit failed(kw, QStringLiteral("HTTP %1").arg(status));
            return;
        }

        QJsonParseError pe{};
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &pe);
        if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
            emit failed(kw, QStringLiteral("响应不是有效的 JSON"));
            return;
        }

        QList<Song> songs;
        const QJsonArray results = doc.object().value(QStringLiteral("results")).toArray();
        songs.reserve(results.size());
        for (const QJsonValue &v : results) {
            const QJsonObject o = v.toObject();
            const QString title = o.value(QStringLiteral("trackName")).toString();
            if (title.isEmpty())
                continue;
            Song s;
            s.id = QStringLiteral("itunes:%1").arg(qint64(o.value(QStringLiteral("trackId")).toDouble()));
            s.title = title;
            s.artist = o.value(QStringLiteral("artistName")).toString();
            s.album = o.value(QStringLiteral("collectionName")).toString();
            s.source = QStringLiteral("online");
            s.coverUrl = o.value(QStringLiteral("artworkUrl100")).toString();
            s.durationMs = o.value(QStringLiteral("trackTimeMillis")).toInt();
            songs.append(s);
        }
        emit finished(kw, songs);
    });
}
