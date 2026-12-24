#ifndef SNOWAR_SEARCHPAGE_H
#define SNOWAR_SEARCHPAGE_H

#include <QList>
#include <QString>
#include <QWidget>
#include "Song.h"

class Library;
class OnlineSearch;
class QLabel;
class SongListView;

// 搜索页：本地曲库检索 + 联网搜索（iTunes Search API），联网失败自动降级
class SearchPage : public QWidget
{
    Q_OBJECT
public:
    explicit SearchPage(Library *lib, QWidget *parent = nullptr);

    void runSearch(const QString &keyword);
    void refreshLocal();     // 本地曲库变化后重新检索当前关键词
    void refreshFavorites(); // 收藏变化后刷新爱心
    void setNowPlaying(const QString &songId, bool playing);

signals:
    void playLocalResults(const QList<Song> &songs, int startIndex);
    void toast(const QString &message);

private slots:
    void onOnlineStarted(const QString &keyword);
    void onOnlineFinished(const QString &keyword, const QList<Song> &songs);
    void onOnlineFailed(const QString &keyword, const QString &error);

private:
    void refreshOnlineView();
    void updateStatus();

    Library *m_lib = nullptr;
    OnlineSearch *m_online = nullptr;

    QString m_keyword;
    QList<Song> m_localSongs;
    QList<Song> m_onlineSongs;
    QString m_onlineError;
    bool m_onlineLoading = false;
    QString m_nowId;
    bool m_nowPlaying = false;

    QLabel *m_title = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_localHeader = nullptr;
    QLabel *m_onlineHeader = nullptr;
    SongListView *m_localList = nullptr;
    SongListView *m_onlineList = nullptr;
};

#endif // SNOWAR_SEARCHPAGE_H
