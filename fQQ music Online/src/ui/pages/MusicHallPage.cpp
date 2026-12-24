#include "MusicHallPage.h"

#include "DemoMusic.h"
#include "Library.h"
#include "SongListView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

MusicHallPage::MusicHallPage(Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
{
    m_charts = {
        {QStringLiteral("飙升榜"), QStringLiteral("热度上升最快"), {3, 2, 5, 6, 1, 4}},
        {QStringLiteral("新歌榜"), QStringLiteral("最新上架的旋律"), {6, 5, 4, 3, 2, 1}},
        {QStringLiteral("热歌榜"), QStringLiteral("最近大家都在循环"), {2, 4, 6, 1, 3, 5}},
        {QStringLiteral("治愈榜"), QStringLiteral("慢下来，听一会儿"), {1, 4, 5, 3}},
    };

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 20, 28, 14);
    root->setSpacing(10);

    auto *headRow = new QHBoxLayout;
    auto *headCol = new QVBoxLayout;
    headCol->setSpacing(4);
    auto *title = new QLabel(QStringLiteral("音乐馆"), this);
    title->setProperty("role", "pageTitle");
    auto *sub = new QLabel(QStringLiteral("排行榜 · 按心情挑一份歌单"), this);
    sub->setProperty("role", "pageSub");
    headCol->addWidget(title);
    headCol->addWidget(sub);
    headRow->addLayout(headCol);
    headRow->addStretch(1);

    m_playAll = new QPushButton(QStringLiteral("播放全部"), this);
    m_playAll->setObjectName(QStringLiteral("PillButton"));
    m_playAll->setCursor(Qt::PointingHandCursor);
    m_playAll->setFocusPolicy(Qt::NoFocus);
    headRow->addWidget(m_playAll, 0, Qt::AlignBottom);
    root->addLayout(headRow);

    auto *tagRow = new QHBoxLayout;
    tagRow->setSpacing(6);
    for (int i = 0; i < m_charts.size(); ++i) {
        auto *tag = new QPushButton(m_charts.at(i).title, this);
        tag->setObjectName(QStringLiteral("TagButton"));
        tag->setCheckable(true);
        tag->setCursor(Qt::PointingHandCursor);
        tag->setFocusPolicy(Qt::NoFocus);
        connect(tag, &QPushButton::clicked, this, [this, i]() { selectChart(i); });
        tagRow->addWidget(tag);
        m_tags.append(tag);
    }
    tagRow->addStretch(1);
    m_chartDesc = new QLabel(this);
    m_chartDesc->setProperty("role", "muted");
    tagRow->addWidget(m_chartDesc);
    root->addLayout(tagRow);

    m_list = new SongListView(this);
    root->addWidget(m_list, 1);

    connect(m_list, &SongListView::playRequested, this, [this](int index) {
        if (index < 0 || index >= m_list->songs().size())
            return;
        emit playListRequested(m_list->songs(), index, QStringLiteral("音乐馆 · %1").arg(m_charts.at(m_current).title));
    });
    connect(m_list, &SongListView::favoriteToggled, this, [this](const QString &id) {
        m_lib->toggleFavorite(id);
    });
    connect(m_playAll, &QPushButton::clicked, this, [this]() {
        if (!m_list->songs().isEmpty())
            emit playListRequested(m_list->songs(), 0, QStringLiteral("音乐馆 · %1").arg(m_charts.at(m_current).title));
    });

    refresh();
}

void MusicHallPage::refresh()
{
    rebuildList();
}

void MusicHallPage::selectChart(int index)
{
    if (index < 0 || index >= m_charts.size())
        return;
    m_current = index;
    rebuildList();
}

void MusicHallPage::rebuildList()
{
    for (int i = 0; i < m_tags.size(); ++i)
        m_tags.at(i)->setChecked(i == m_current);
    const QList<Song> songs = DemoMusic::tracksByNumber(m_lib->allSongs(), m_charts.at(m_current).order);
    m_chartDesc->setText(QStringLiteral("%1 · 共 %2 首").arg(m_charts.at(m_current).subtitle).arg(songs.size()));
    m_list->setSongs(songs, m_lib->favoriteIds(), QStringLiteral("这个榜单暂时还没有歌曲"));
    m_list->setNowPlaying(m_nowId, m_nowPlaying);
    m_playAll->setEnabled(!songs.isEmpty());
}

void MusicHallPage::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    m_list->setNowPlaying(songId, playing);
}
