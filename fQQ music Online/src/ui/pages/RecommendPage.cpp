#include "RecommendPage.h"

#include "Cards.h"
#include "Library.h"
#include "OnlineMusic.h"
#include "SongListView.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

RecommendPage::RecommendPage(Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
{
    // 4 个推荐入口：飙升榜 + 3 个场景歌单（关键词异步解析真实歌单 ID）
    m_sources = {
        {QStringLiteral("19723756"), QString(), QStringLiteral("官方飙升榜"), true},
        {QString(), QStringLiteral("安静 轻音乐 钢琴"), QStringLiteral("安静纯音歌单"), false},
        {QString(), QStringLiteral("深夜 律动 电子"), QStringLiteral("深夜律动歌单"), false},
        {QString(), QStringLiteral("专注 学习 纯音乐"), QStringLiteral("专注学习歌单"), false},
    };
    m_cardMetas.resize(m_sources.size());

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
    lay->setSpacing(16);

    auto *titleRow = new QHBoxLayout;
    auto *titleCol = new QVBoxLayout;
    auto *title = new QLabel(QStringLiteral("推荐"), content);
    title->setProperty("role", "pageTitle");
    auto *sub = new QLabel(QStringLiteral("网易云音乐 · 实时榜单与精选歌单（免登录在线畅听）"), content);
    sub->setProperty("role", "pageSub");
    titleCol->addWidget(title);
    titleCol->addWidget(sub);
    titleRow->addLayout(titleCol);
    titleRow->addStretch(1);
    m_refreshBtn = new QPushButton(QStringLiteral("刷新推荐"), content);
    m_refreshBtn->setObjectName(QStringLiteral("GhostButton"));
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    m_refreshBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_refreshBtn, &QPushButton::clicked, this, [this]() { refreshOnline(true); });
    titleRow->addWidget(m_refreshBtn, 0, Qt::AlignBottom);
    lay->addLayout(titleRow);

    m_banner = new BannerWidget(content);
    m_banner->setTitle(QStringLiteral("正在为你加载今日精选…"));
    m_banner->setSubtitle(QStringLiteral("拉取网易云飙升榜与精选歌单，请稍候"));
    m_banner->setPlayEnabled(false);
    lay->addWidget(m_banner);
    connect(m_banner, &BannerWidget::playAllClicked, this, [this]() {
        if (!m_listSongs.isEmpty())
            emit playListRequested(m_listSongs, 0, m_dailyLabel.isEmpty() ? QStringLiteral("推荐精选") : m_dailyLabel);
    });

    auto *secRow = new QHBoxLayout;
    auto *sec = new QLabel(QStringLiteral("为你推荐歌单"), content);
    sec->setProperty("role", "section");
    secRow->addWidget(sec);
    auto *tip = new QLabel(QStringLiteral("点卡片查看完整歌单（自动过滤 VIP 曲目）"), content);
    tip->setProperty("role", "sub");
    secRow->addSpacing(12);
    secRow->addWidget(tip);
    secRow->addStretch(1);
    lay->addLayout(secRow);

    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(16);
    for (int i = 0; i < m_sources.size(); ++i) {
        auto *card = new PlaylistCard(QStringLiteral("精选歌单"),
                                      m_sources.at(i).tag + QStringLiteral(" · 加载中…"),
                                      QStringLiteral("playlist:online") + QString::number(i), content);
        connect(card, &PlaylistCard::clicked, this, [this, i]() {
            if (i < 0 || i >= m_cardMetas.size() || m_cardMetas.at(i).id.isEmpty())
                return;
            const OnlineMusic::PlaylistInfo &m = m_cardMetas.at(i);
            emit playlistCardClicked(m.id, m.name, m.coverUrl);
        });
        grid->addWidget(card, 0, i);
        m_cards.append(card);
    }
    for (int c = 0; c < m_sources.size(); ++c)
        grid->setColumnStretch(c, 1);
    lay->addLayout(grid);

    auto *songSecRow = new QHBoxLayout;
    auto *songSec = new QLabel(QStringLiteral("推荐单曲"), content);
    songSec->setProperty("role", "section");
    songSecRow->addWidget(songSec);
    auto *songTip = new QLabel(QStringLiteral("双击直接在线播放 · 可点歌词页看逐字歌词 · 右键收藏归类"), content);
    songTip->setProperty("role", "sub");
    songSecRow->addSpacing(12);
    songSecRow->addWidget(songTip);
    songSecRow->addStretch(1);
    lay->addLayout(songSecRow);

    m_songList = new SongListView(content);
    m_songList->setLibrary(m_lib);
    m_songList->setMinimumHeight(210);
    lay->addWidget(m_songList);
    connect(m_songList, &SongListView::playRequested, this, [this](int index) {
        if (index >= 0 && index < m_listSongs.size())
            emit playListRequested(m_listSongs, index,
                                   m_dailyLabel.isEmpty() ? QStringLiteral("推荐单曲") : m_dailyLabel);
    });
    connect(m_songList, &SongListView::favoriteToggled, this, [this](const QString &songId) {
        m_lib->toggleFavorite(songId);
    });

    m_hint = new QLabel(QString(), content);
    m_hint->setProperty("role", "sub");
    m_hint->setWordWrap(true);
    lay->addWidget(m_hint);

    lay->addStretch(1);
    scroll->setWidget(content);
    root->addWidget(scroll);
}

void RecommendPage::refresh()
{
    // 只同步收藏爱心与当前播放状态，不重复打网络接口（切页秒开）
    if (!m_listSongs.isEmpty()) {
        m_songList->setSongs(m_listSongs, m_lib->favoriteIds(), m_listSongs.isEmpty() ? QStringLiteral("暂无推荐") : QString());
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

void RecommendPage::refreshOnline(bool force)
{
    if (m_loading || (m_loaded && !force))
        return;
    m_loading = true;
    const int seq = ++m_reqSeq;
    m_refreshBtn->setEnabled(false);
    m_refreshBtn->setText(QStringLiteral("刷新中…"));
    m_hint->setText(QString());

    OnlineMusic &om = OnlineMusic::inst();

    // 1) 4 张歌单卡片：官方榜单直接拿元数据；场景歌单先搜索拿播放量靠前的歌单再取详情
    for (int i = 0; i < m_sources.size(); ++i) {
        const CardSource src = m_sources.at(i);
        if (src.isChart) {
            om.fetchPlaylistMeta(src.playlistId, this, [this, seq, i, src](const OnlineMusic::PlaylistInfo &info, const QString &err) {
                if (seq != m_reqSeq || !err.isEmpty())
                    return;
                m_cardMetas[i] = info;
                m_cards.at(i)->setTitle(info.name);
                m_cards.at(i)->setCoverUrl(info.coverUrl);
                m_cards.at(i)->setSubtitle(QStringLiteral("官方飙升榜 · 共 %1 首").arg(info.trackCount));
                m_cards.at(i)->setText(QString());
            });
            m_cards.at(i)->setCoverUrl(QString());
            m_cards.at(i)->setSubtitle(src.isChart ? QStringLiteral("官方飙升榜 · 加载中…") : QStringLiteral("网易云歌单 · 加载中…"));
            continue;
        }

        om.searchPlaylists(src.keyword, 3, this, [this, seq, i, src](const QList<OnlineMusic::PlaylistInfo> &list, const QString &err) {
            if (seq != m_reqSeq || !err.isEmpty() || list.isEmpty())
                return;
            // 取搜索出的第一个歌单，拉一次详情以获取 trackCount 和封面信息
            const OnlineMusic::PlaylistInfo chosen = list.first();
            m_cardMetas[i] = chosen;
            m_cards.at(i)->setTitle(chosen.name);
            m_cards.at(i)->setCoverUrl(chosen.coverUrl);
            m_cards.at(i)->setSubtitle(QStringLiteral("网易云歌单 · 点击查看"));
            OnlineMusic::inst().fetchPlaylistMeta(chosen.id, this, [this, seq, i, src, chosen](const OnlineMusic::PlaylistInfo &full, const QString &e2) {
                if (seq != m_reqSeq || e2.isEmpty() == false)
                    return;
                OnlineMusic::PlaylistInfo merged = full;
                merged.id = chosen.id;
                m_cardMetas[i] = merged;
                m_cards.at(i)->setTitle(merged.name);
                m_cards.at(i)->setCoverUrl(merged.coverUrl);
                m_cards.at(i)->setSubtitle(QStringLiteral("网易云歌单 · 共 %1 首").arg(merged.trackCount));
            });
        });
        m_cards.at(i)->setCoverUrl(QString());
        m_cards.at(i)->setSubtitle(src.isChart ? QStringLiteral("官方飙升榜 · 加载中…") : QStringLiteral("网易云歌单 · 加载中…"));
    }

    // 2) Banner 与「推荐单曲」：拉飙升榜可播歌曲（3B 过滤 VIP）
    om.fetchPlayablePlaylist(QStringLiteral("19723756"), 40, this,
        [this, seq](bool ok, const QList<Song> &songs, const OnlineMusic::PlaylistInfo &info, const QString &err) {
            m_loading = false;
            m_refreshBtn->setEnabled(true);
            m_refreshBtn->setText(QStringLiteral("刷新推荐"));
            if (seq != m_reqSeq)
                return;
            m_loaded = true;

            if (!ok) {
                m_banner->setTitle(QStringLiteral("在线推荐暂时不可用"));
                m_banner->setSubtitle(QStringLiteral("网络异常：%1，可稍后再试或前往「本地下载」收听本地曲库").arg(err));
                m_banner->setPlayEnabled(false);
                m_listSongs.clear();
                m_songList->setSongs({}, m_lib->favoriteIds(), QStringLiteral("在线推荐加载失败：%1").arg(err));
                m_hint->setText(QStringLiteral("提示：内置演示曲仍可在「本地下载」正常播放。"));
                emit toast(QStringLiteral("推荐页联网失败：%1").arg(err));
                return;
            }

            m_dailySongs = songs;
            m_listSongs = songs.mid(0, 25);
            m_dailyLabel = QStringLiteral("网易云 · %1").arg(info.name.isEmpty() ? QStringLiteral("飙升榜") : info.name);

            m_banner->setTitle(QStringLiteral("今日飙升 · %1").arg(info.name));
            m_banner->setSubtitle(QStringLiteral("网易云实时榜单 · 可在线播放 %1 首（已过滤会员曲目）· 点立即播放一键开听").arg(m_listSongs.size()));
            m_banner->setPlayEnabled(!m_listSongs.isEmpty());

            const int rows = qBound(1, m_listSongs.size(), 8);
            m_songList->setFixedHeight(rows * 58 + 52);
            m_songList->setSongs(m_listSongs, m_lib->favoriteIds(), QStringLiteral("该榜单暂无可在线播放的免费歌曲"));
            m_songList->setNowPlaying(m_nowId, m_nowPlaying);
            m_hint->setText(QStringLiteral("数据来源：网易云音乐公开榜单；播放与歌词按需联网加载。"));
        });
}
