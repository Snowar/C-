#ifndef SNOWAR_MUSICHALLPAGE_H
#define SNOWAR_MUSICHALLPAGE_H

#include <QList>
#include <QString>
#include <QWidget>
#include "Song.h"

class Library;
class QLabel;
class QPushButton;
class SongListView;

// 音乐馆：4 个榜单（飙升 / 新歌 / 热歌 / 治愈），切歌单并播放
class MusicHallPage : public QWidget
{
    Q_OBJECT
public:
    explicit MusicHallPage(Library *lib, QWidget *parent = nullptr);

    void refresh();
    void setNowPlaying(const QString &songId, bool playing);

signals:
    void playListRequested(const QList<Song> &songs, int startIndex, const QString &label);

private:
    struct ChartDef {
        QString title;
        QString subtitle;
        QList<int> order;
    };

    void selectChart(int index);
    void rebuildList();

    Library *m_lib = nullptr;
    QList<ChartDef> m_charts;
    QList<QPushButton *> m_tags;
    SongListView *m_list = nullptr;
    QLabel *m_chartDesc = nullptr;
    QPushButton *m_playAll = nullptr;
    QList<Song> m_demoSongs;
    int m_current = 0;
    QString m_nowId;
    bool m_nowPlaying = false;
};

#endif // SNOWAR_MUSICHALLPAGE_H
