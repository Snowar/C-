#include "PlaylistPage.h"

#include "Cards.h"
#include "Library.h"
#include "SongListView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

PlaylistPage::PlaylistPage(Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
{
    setObjectName(QStringLiteral("Page"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 18, 28, 14);
    root->setSpacing(10);

    // 顶部返回栏
    auto *topRow = new QHBoxLayout;
    m_backBtn = new QPushButton(QStringLiteral("← 返回"), this);
    m_backBtn->setObjectName(QStringLiteral("GhostButton"));
    m_backBtn->setCursor(Qt::PointingHandCursor);
    m_backBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_backBtn, &QPushButton::clicked, this, &PlaylistPage::backRequested);
    topRow->addWidget(m_backBtn);

    m_tip = new QLabel(QStringLiteral("双击任意歌曲开始播放 · 右键可「收藏并移入分类」"), this);
    m_tip->setProperty("role", "sub");
    topRow->addSpacing(14);
    topRow->addWidget(m_tip);
    topRow->addStretch(1);

    m_refreshBtn = new QPushButton(QStringLiteral("刷新"), this);
    m_refreshBtn->setObjectName(QStringLiteral("GhostButton"));
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    m_refreshBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_refreshBtn, &QPushButton::clicked, this, [this]() {
        if (!m_playlistId.isEmpty())
            openPlaylist(m_playlistId);
    });
    topRow->addWidget(m_refreshBtn);
    root->addLayout(topRow);

    // 歌单头部：封面 + 名称/统计/简介 + 操作按钮
    auto *headRow = new QHBoxLayout;
    headRow->setSpacing(18);
    m_cover = new CoverWidget(128, this);
    headRow->addWidget(m_cover, 0, Qt::AlignTop);

    auto *infoCol = new QVBoxLayout;
    infoCol->setSpacing(6);
    m_title = new QLabel(QStringLiteral("歌单详情"), this);
    m_title->setProperty("role", "pageTitle");
    m_title->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: 700;"));
    m_title->setWordWrap(true);
    infoCol->addWidget(m_title);

    m_sub = new QLabel(QString(), this);
    m_sub->setProperty("role", "sub");
    infoCol->addWidget(m_sub);

    m_desc = new QLabel(QString(), this);
    m_desc->setProperty("role", "sub");
    m_desc->setWordWrap(true);
    m_desc->setMaximumHeight(44);
    infoCol->addWidget(m_desc);

    auto *btnRow = new QHBoxLayout;
    m_playBtn = new QPushButton(QStringLiteral("播放全部"), this);
    m_playBtn->setObjectName(QStringLiteral("PillButton"));
    m_playBtn->setCursor(Qt::PointingHandCursor);
    m_playBtn->setFocusPolicy(Qt::NoFocus);
    m_playBtn->setEnabled(false);
    connect(m_playBtn, &QPushButton::clicked, this, [this]() {
        if (!m_songs.isEmpty())
            emit playListRequested(m_songs, 0, m_info.name);
    });
    btnRow->addWidget(m_playBtn);
    btnRow->addStretch(1);
    infoCol->addLayout(btnRow);
    infoCol->addStretch(1);

    headRow->addLayout(infoCol, 1);
    root->addLayout(headRow);

    m_list = new SongListView(this);
    m_list->setLibrary(m_lib);
    root->addWidget(m_list, 1);

    connect(m_list, &SongListView::playRequested, this, [this](int index) {
        if (index >= 0 && index < m_songs.size())
            emit playListRequested(m_songs, index, m_info.name);
    });
    connect(m_list, &SongListView::favoriteToggled, this, [this](const QString &songId) {
        m_lib->toggleFavorite(songId);
    });
}

void PlaylistPage::openPlaylist(const QString &playlistId, const QString &titleHint,
                                const QString &coverUrlHint)
{
    if (playlistId.isEmpty())
        return;
    m_playlistId = playlistId;
    const int seq = ++m_reqSeq;
    m_loading = true;
    m_songs.clear();

    m_title->setText(titleHint.isEmpty() ? QStringLiteral("正在加载歌单…") : titleHint);
    m_cover->setSeed(QStringLiteral("playlist:") + playlistId);
    m_cover->setCoverUrl(coverUrlHint);
    m_sub->setText(QStringLiteral("正在拉取曲目并筛选可直接在线播放的版本…"));
    m_desc->setText(QString());
    m_playBtn->setEnabled(false);
    m_refreshBtn->setEnabled(false);
    m_list->setSongs({}, m_lib->favoriteIds(), QStringLiteral("正在加载歌单，请稍候…"));
    m_list->clearNowPlaying();

    OnlineMusic::inst().fetchPlayablePlaylist(
        playlistId, 60, this,
        [this, seq](bool ok, const QList<Song> &songs, const OnlineMusic::PlaylistInfo &info, const QString &err) {
            if (seq != m_reqSeq)
                return; // 已切换到别的歌单，忽略旧回调
            m_loading = false;
            m_refreshBtn->setEnabled(true);

            if (!ok) {
                m_title->setText(QStringLiteral("歌单加载失败"));
                m_sub->setText(QStringLiteral("无法获取歌单：%1").arg(err));
                m_list->setSongs({}, m_lib->favoriteIds(), QStringLiteral("网络异常或歌单不可用：%1").arg(err));
                m_playBtn->setEnabled(false);
                emit toast(QStringLiteral("歌单加载失败：%1").arg(err));
                return;
            }

            m_info = info;
            m_songs = songs;
            // 将歌曲元数据写入曲库（不触发全局刷新），收藏在线歌曲后重启也能找回 neteaseId 和封面
            if (!m_songs.isEmpty())
                m_lib->upsertSongs(m_songs, false);

            m_title->setText(m_info.name.isEmpty() ? QStringLiteral("歌单") : m_info.name);
            m_cover->setCoverUrl(m_info.coverUrl);
            m_desc->setText(m_info.desc.simplified().isEmpty()
                                ? QStringLiteral("来自网易云音乐的歌单")
                                : m_info.desc.simplified());
            m_sub->setText(QStringLiteral("可在线播放 %1 首（原歌单共 %2 首，已自动过滤会员专享曲目）")
                               .arg(m_songs.size()).arg(m_info.trackCount > 0 ? m_info.trackCount : m_songs.size()));
            m_playBtn->setEnabled(!m_songs.isEmpty());
            m_list->setSongs(m_songs, m_lib->favoriteIds(),
                             m_songs.isEmpty()
                                 ? QStringLiteral("该歌单暂未找到免登录可在线播放的歌曲")
                                 : QStringLiteral("暂无歌曲"));
            m_list->setNowPlaying(m_nowId, m_nowPlaying);
        });
}

void PlaylistPage::refreshFavorites()
{
    m_list->setFavoriteIds(m_lib->favoriteIds());
}

void PlaylistPage::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    m_list->setNowPlaying(songId, playing);
}
