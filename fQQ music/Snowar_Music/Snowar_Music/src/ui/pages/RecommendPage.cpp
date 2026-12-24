#include "RecommendPage.h"

#include "Cards.h"
#include "DemoMusic.h"
#include "Library.h"
#include "SongListView.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

RecommendPage::RecommendPage(Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
{
    m_defs = {
        {QStringLiteral("每日推荐"), QStringLiteral("轻快与安静交织"), QStringLiteral("playlist:daily"), {3, 1, 2, 5, 4, 6}},
        {QStringLiteral("安静时刻"), QStringLiteral("钢琴与轻旋律"), QStringLiteral("playlist:quiet"), {1, 4, 5}},
        {QStringLiteral("深夜律动"), QStringLiteral("霓虹与电子节拍"), QStringLiteral("playlist:night"), {2, 6}},
        {QStringLiteral("专注心流"), QStringLiteral("工作与学习的背景乐"), QStringLiteral("playlist:focus"), {5, 4, 1}},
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
    lay->setSpacing(18);

    // 页面标题
    auto *head = new QVBoxLayout;
    head->setContentsMargins(0, 0, 0, 0);
    head->setSpacing(4);
    auto *title = new QLabel(QStringLiteral("推荐"), content);
    title->setProperty("role", "pageTitle");
    auto *sub = new QLabel(QStringLiteral("每天都有好音乐 · 根据你的口味挑选今日歌单"), content);
    sub->setProperty("role", "pageSub");
    head->addWidget(title);
    head->addWidget(sub);
    lay->addLayout(head);

    // Banner
    m_banner = new BannerWidget(content);
    lay->addWidget(m_banner);
    connect(m_banner, &BannerWidget::playAllClicked, this, [this]() {
        if (!m_demoSongs.isEmpty())
            emit playListRequested(m_demoSongs, 0, QStringLiteral("每日精选"));
    });

    // 歌单卡片
    auto *secRow = new QHBoxLayout;
    secRow->setContentsMargins(0, 6, 0, 0);
    auto *sec = new QLabel(QStringLiteral("为你推荐"), content);
    sec->setProperty("role", "section");
    secRow->addWidget(sec);
    secRow->addStretch(1);
    lay->addLayout(secRow);

    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(16);
    for (int i = 0; i < m_defs.size(); ++i) {
        const PlaylistDef &def = m_defs.at(i);
        auto *card = new PlaylistCard(def.title, def.subtitle, def.seed, content);
        connect(card, &PlaylistCard::clicked, this, [this, i]() {
            if (i >= 0 && i < m_cardSongs.size() && !m_cardSongs.at(i).isEmpty())
                emit playListRequested(m_cardSongs.at(i), 0, m_defs.at(i).title);
        });
        grid->addWidget(card, i / 4, i % 4);
        m_cards.append(card);
    }
    for (int c = 0; c < 4; ++c)
        grid->setColumnStretch(c, 1);
    lay->addLayout(grid);

    // 推荐单曲列表：每首歌支持点亮爱心、双击播放、右键「收藏并移入分类」
    auto *songSecRow = new QHBoxLayout;
    songSecRow->setContentsMargins(0, 6, 0, 0);
    auto *songSec = new QLabel(QStringLiteral("推荐单曲"), content);
    songSec->setProperty("role", "section");
    songSecRow->addWidget(songSec);
    auto *songTip = new QLabel(QStringLiteral("右键歌曲「收藏并移入分类」可直接归类，无需先点爱心"), content);
    songTip->setProperty("role", "sub");
    songSecRow->addWidget(songTip);
    songSecRow->addStretch(1);
    lay->addLayout(songSecRow);

    m_songList = new SongListView(content);
    m_songList->setLibrary(m_lib);
    m_songList->setMinimumHeight(210);
    lay->addWidget(m_songList);
    connect(m_songList, &SongListView::playRequested, this, [this](int index) {
        if (index >= 0 && index < m_listSongs.size())
            emit playListRequested(m_listSongs, index, QStringLiteral("推荐单曲"));
    });
    connect(m_songList, &SongListView::favoriteToggled, this, [this](const QString &songId) {
        m_lib->toggleFavorite(songId);
    });

    m_hint = new QLabel(QStringLiteral("演示曲库尚未生成，请检查应用数据目录是否可写。"), content);
    m_hint->setProperty("role", "sub");
    m_hint->hide();
    lay->addWidget(m_hint);

    lay->addStretch(1);
    scroll->setWidget(content);
    root->addWidget(scroll);
}

void RecommendPage::refresh()
{
    const QList<Song> all = m_lib->allSongs();
    m_demoSongs = DemoMusic::tracksByNumber(all, {1, 2, 3, 4, 5, 6});

    const bool empty = m_demoSongs.isEmpty();
    m_hint->setVisible(empty);
    m_banner->setTitle(empty ? QStringLiteral("今日好歌，为你开场")
                             : QStringLiteral("今日好歌，为你精选 %1 首旋律").arg(m_demoSongs.size()));
    m_banner->setSubtitle(empty ? QStringLiteral("演示曲目暂未生成，可前往「本地下载」导入本地音乐")
                                : QStringLiteral("Snowar 演示曲库已就绪（%1 首），一键开启音乐时光").arg(m_demoSongs.size()));
    m_banner->setPlayEnabled(!empty);

    m_cardSongs.clear();
    for (int i = 0; i < m_cards.size(); ++i) {
        PlaylistCard *card = m_cards.at(i);
        const QList<Song> songs = DemoMusic::tracksByNumber(all, m_defs.at(i).trackNumbers);
        m_cardSongs.append(songs);
        card->setVisible(!empty);
        card->setSubtitle(songs.isEmpty()
                              ? QStringLiteral("%1 · 暂无曲目").arg(m_defs.at(i).subtitle)
                              : QStringLiteral("%1 · 共 %2 首").arg(m_defs.at(i).subtitle).arg(songs.size()));
    }

    // 推荐单曲：本地可播曲目（演示曲 + 本地导入歌曲，排除仅元数据的在线歌）
    m_listSongs = m_lib->localSongs();
    m_listSongs = m_listSongs.mid(0, 30);
    if (m_songList) {
        // 外层已有页面滚动区，列表自身高度按行数调整，避免双重滚动条
        const int rows = qBound(1, m_listSongs.size(), 8);
        m_songList->setFixedHeight(rows * 58 + 52);
        m_songList->setSongs(m_listSongs, m_lib->favoriteIds(),
                             QStringLiteral("暂无可推荐的本地歌曲"));
        m_songList->setNowPlaying(m_nowId, m_nowPlaying);
    }
}

void RecommendPage::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    if (m_songList)
        m_songList->setNowPlaying(songId, playing);
}
