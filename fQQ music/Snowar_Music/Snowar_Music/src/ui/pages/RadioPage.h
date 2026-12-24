#ifndef SNOWAR_RADIOPAGE_H
#define SNOWAR_RADIOPAGE_H

#include <QList>
#include <QString>
#include <QWidget>
#include "Song.h"

class Library;
class RadioCard;

// 电台页：4 个主题频道，每个频道循环播放一组演示曲目
class RadioPage : public QWidget
{
    Q_OBJECT
public:
    explicit RadioPage(Library *lib, QWidget *parent = nullptr);

    void refresh();
    void setNowPlaying(const QString &songId, bool playing);

signals:
    void playListRequested(const QList<Song> &songs, int startIndex, const QString &label);

private:
    struct RadioDef {
        QString title;
        QString desc;
        QString seed;
        QList<int> trackNumbers; // 1-based 曲目编号
    };

    Library *m_lib = nullptr;
    QList<RadioDef> m_defs;
    QList<RadioCard *> m_cards;
    QList<QList<Song>> m_cardSongs;
    int m_currentRadio = -1;
    QString m_nowId;
    bool m_nowPlaying = false;
};

#endif // SNOWAR_RADIOPAGE_H
