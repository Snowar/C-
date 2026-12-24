#ifndef SNOWAR_ONLINESEARCH_H
#define SNOWAR_ONLINESEARCH_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include "Song.h"

class QNetworkAccessManager;
class QNetworkReply;

// 联网搜索（拓展功能）：调用 iTunes Search API 检索歌曲元数据。
// 所有异常（超时、断网、非 200、解析失败）都通过 failed() 上报，由界面降级为本地结果。
class OnlineSearch : public QObject
{
    Q_OBJECT
public:
    explicit OnlineSearch(QObject *parent = nullptr);

    void search(const QString &keyword);
    void cancel();

signals:
    void started(const QString &keyword);
    void finished(const QString &keyword, const QList<Song> &songs);
    void failed(const QString &keyword, const QString &error);

private:
    QNetworkAccessManager *m_nam = nullptr;
    QPointer<QNetworkReply> m_reply;
    QString m_keyword;
};

#endif // SNOWAR_ONLINESEARCH_H
