#ifndef SNOWAR_SEARCHPAGE_H
#define SNOWAR_SEARCHPAGE_H

#include <QList>
#include <QString>
#include <QWidget>
#include "Song.h"

class Library;
class QLabel;
class SongListView;

// 联机版搜索页：本地曲库检索 + QQ音乐与网易云双平台在线搜索
// 两个平台结果直接拼接（不做跨平台去重），每行标注来源「QQ音乐」或「网易云」，QQ 会员曲标 VIP 角标。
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
    void playOnlineResults(const QList<Song> &songs, int startIndex);
    void toast(const QString &message);

private:
    void refreshOnlineView();
    void rebuildOnlineList(); // QQ 在前、网易云在后拼接（不去重）
    void updateStatus();
    int m_searchSeq = 0;

    Library *m_lib = nullptr;

    QString m_keyword;
    QList<Song> m_localSongs;
    QList<Song> m_qqSongs;
    QList<Song> m_neSongs;
    QList<Song> m_onlineSongs; // m_qqSongs + m_neSongs 的合并结果
    QString m_qqError;
    QString m_neError;
    bool m_qqLoading = false;
    bool m_neLoading = false;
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
