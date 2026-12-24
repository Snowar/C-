#include "RadioPage.h"

#include "Cards.h"
#include "DemoMusic.h"
#include "Library.h"

#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

RadioPage::RadioPage(Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
{
    m_defs = {
        {QStringLiteral("深夜书房 FM"), QStringLiteral("安静的钢琴与轻音乐，陪你读一本书"), QStringLiteral("radio:study"), {1, 4, 5}},
        {QStringLiteral("通勤节拍 FM"), QStringLiteral("为早晚高峰加一点律动"), QStringLiteral("radio:commute"), {2, 6, 3}},
        {QStringLiteral("周末咖啡馆 FM"), QStringLiteral("慵懒午后，一杯拿铁的时间"), QStringLiteral("radio:cafe"), {5, 4, 1}},
        {QStringLiteral("清晨唤醒 FM"), QStringLiteral("从第一缕阳光开始的一天"), QStringLiteral("radio:morning"), {3, 2}},
    };

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("Page"));
    auto *lay = new QVBoxLayout(content);
    lay->setContentsMargins(28, 20, 28, 26);
    lay->setSpacing(14);

    auto *title = new QLabel(QStringLiteral("电台"), content);
    title->setProperty("role", "pageTitle");
    auto *sub = new QLabel(QStringLiteral("选一个频道，让音乐陪你做手边的事"), content);
    sub->setProperty("role", "pageSub");
    lay->addWidget(title);
    lay->addWidget(sub);
    lay->addSpacing(4);

    for (int i = 0; i < m_defs.size(); ++i) {
        const RadioDef &def = m_defs.at(i);
        auto *card = new RadioCard(def.title, def.desc, def.seed, 0, content);
        connect(card, &RadioCard::clicked, this, [this, i]() {
            const QList<Song> songs = (i >= 0 && i < m_cardSongs.size()) ? m_cardSongs.at(i) : QList<Song>();
            if (songs.isEmpty())
                return;
            emit playListRequested(songs, 0, m_defs.at(i).title);
        });
        lay->addWidget(card);
        m_cards.append(card);
    }

    lay->addStretch(1);
    scroll->setWidget(content);
    root->addWidget(scroll);
}

void RadioPage::refresh()
{
    const QList<Song> all = m_lib->allSongs();
    m_cardSongs.clear();
    for (int i = 0; i < m_cards.size(); ++i) {
        const QList<Song> songs = DemoMusic::tracksByNumber(all, m_defs.at(i).trackNumbers);
        m_cardSongs.append(songs);
        m_cards.at(i)->setSongCount(songs.size());
    }
    setNowPlaying(m_nowId, m_nowPlaying);
}

void RadioPage::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    int radio = -1;
    for (int i = 0; i < m_cardSongs.size(); ++i) {
        for (const Song &s : m_cardSongs.at(i)) {
            if (s.id == songId) {
                radio = i;
                break;
            }
        }
        if (radio >= 0)
            break;
    }
    m_currentRadio = radio;
    for (int i = 0; i < m_cards.size(); ++i)
        m_cards.at(i)->setNowPlaying(i == radio, playing);
}
