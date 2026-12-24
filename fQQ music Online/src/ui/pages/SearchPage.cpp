#include "SearchPage.h"

#include "Library.h"
#include "OnlineMusic.h"
#include "SongListView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

SearchPage::SearchPage(Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 20, 28, 14);
    root->setSpacing(8);

    m_title = new QLabel(QStringLiteral("搜索"), this);
    m_title->setProperty("role", "pageTitle");
    m_status = new QLabel(QStringLiteral("在顶部搜索框输入关键词，回车即可同时搜索本地曲库、QQ音乐与网易云音乐"), this);
    m_status->setProperty("role", "pageSub");
    m_status->setWordWrap(true);
    root->addWidget(m_title);
    root->addWidget(m_status);
    root->addSpacing(2);

    m_localHeader = new QLabel(QStringLiteral("本地结果"), this);
    m_localHeader->setProperty("role", "section");
    root->addWidget(m_localHeader);

    m_localList = new SongListView(this);
    root->addWidget(m_localList, 1);

    m_onlineHeader = new QLabel(QStringLiteral("在线音乐（QQ音乐 / 网易云）"), this);
    m_onlineHeader->setProperty("role", "section");
    root->addWidget(m_onlineHeader);

    m_onlineList = new SongListView(this);
    root->addWidget(m_onlineList, 1);

    connect(m_localList, &SongListView::playRequested, this, [this](int index) {
        if (index < 0 || index >= m_localSongs.size())
            return;
        emit playLocalResults(m_localSongs, index);
    });
    connect(m_onlineList, &SongListView::playRequested, this, [this](int index) {
        if (index < 0 || index >= m_onlineSongs.size())
            return;
        emit playOnlineResults(m_onlineSongs, index);
    });

    auto favHandler = [this](const QString &id) { m_lib->toggleFavorite(id); };
    connect(m_localList, &SongListView::favoriteToggled, this, favHandler);
    connect(m_onlineList, &SongListView::favoriteToggled, this, favHandler);
}

void SearchPage::runSearch(const QString &keyword)
{
    const QString kw = keyword.trimmed();
    if (kw.isEmpty())
        return;
    m_keyword = kw;
    m_title->setText(QStringLiteral("搜索 “%1”").arg(kw));

    m_qqSongs.clear();
    m_neSongs.clear();
    m_onlineSongs.clear();
    m_qqError.clear();
    m_neError.clear();
    m_qqLoading = true;
    m_neLoading = true;

    refreshLocal();
    refreshOnlineView();
    m_localList->scrollToTop();
    m_onlineList->scrollToTop();
    const int searchSeq = ++m_searchSeq;

    // QQ音乐：保留原始搜索顺序与会员曲（行内标 VIP），不与网易云去重
    OnlineMusic::inst().searchQqSongs(kw, 30, this,
        [this, kw, searchSeq](bool ok, const QList<Song> &songs, const QString &err) {
            if (searchSeq != m_searchSeq || kw != m_keyword)
                return;
            m_qqLoading = false;
            m_qqError = ok ? QString() : err;
            m_qqSongs = ok ? songs : QList<Song>();
            if (!m_qqSongs.isEmpty())
                m_lib->upsertSongs(m_qqSongs, false); // 保存元数据供收藏联表与重启后重播
            rebuildOnlineList();
        });

    // 网易云：沿用 3B 过滤，只返回可直接播放的歌曲
    OnlineMusic::inst().searchPlayableSongs(kw, 30, this,
        [this, kw, searchSeq](bool ok, const QList<Song> &songs, const QString &err) {
            if (searchSeq != m_searchSeq || kw != m_keyword)
                return;
            m_neLoading = false;
            m_neError = ok ? QString() : err;
            m_neSongs = ok ? songs : QList<Song>();
            if (!m_neSongs.isEmpty())
                m_lib->upsertSongs(m_neSongs, false);
            rebuildOnlineList();
        });
}

void SearchPage::refreshLocal()
{
    m_localSongs.clear();
    if (!m_keyword.isEmpty()) {
        for (const Song &s : m_lib->allSongs()) {
            if (s.source == QLatin1String("online"))
                continue; // 在线元数据只出现在联网结果与收藏中，不算本地结果
            if (s.title.contains(m_keyword, Qt::CaseInsensitive)
                || s.artist.contains(m_keyword, Qt::CaseInsensitive)
                || s.album.contains(m_keyword, Qt::CaseInsensitive)) {
                m_localSongs.append(s);
            }
        }
    }
    m_localList->setSongs(m_localSongs, m_lib->favoriteIds(),
                          m_keyword.isEmpty() ? QStringLiteral("输入关键词开始搜索")
                                              : QStringLiteral("本地曲库中没有匹配的歌曲"));
    m_localList->setNowPlaying(m_nowId, m_nowPlaying);
    m_localList->setVisible(!m_localSongs.isEmpty());
    if (auto *lay = qobject_cast<QVBoxLayout *>(layout())) {
        lay->setStretchFactor(m_localList, m_localSongs.isEmpty() ? 0 : 1);
        lay->setStretchFactor(m_onlineList, 1);
    }
    m_localHeader->setText(QStringLiteral("本地结果（%1 首）").arg(m_localSongs.size()));
    updateStatus();
}

void SearchPage::refreshFavorites()
{
    const QSet<QString> favs = m_lib->favoriteIds();
    m_localList->setFavoriteIds(favs);
    m_onlineList->setFavoriteIds(favs);
}

void SearchPage::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    m_localList->setNowPlaying(songId, playing);
    m_onlineList->setNowPlaying(songId, playing);
}

void SearchPage::rebuildOnlineList()
{
    // 不去重：QQ 结果在前（保持 QQ 平台自身热度/相关度排序），网易云可播结果在后
    m_onlineSongs = m_qqSongs + m_neSongs;
    refreshOnlineView();
}

void SearchPage::refreshOnlineView()
{
    const bool anyLoading = m_qqLoading || m_neLoading;
    QString emptyText;
    if (anyLoading) {
        emptyText = QStringLiteral("正在同时搜索 QQ音乐 与 网易云，已找到 %1 首…").arg(m_onlineSongs.size());
    } else if (m_onlineSongs.isEmpty() && !m_qqError.isEmpty() && !m_neError.isEmpty()) {
        emptyText = QStringLiteral("QQ音乐 与 网易云搜索均不可用：\n%1；%2").arg(m_qqError, m_neError);
    } else if (m_keyword.isEmpty()) {
        emptyText = QStringLiteral("在顶部搜索框输入关键词开始联网搜索");
    } else if (m_onlineSongs.isEmpty()) {
        emptyText = QStringLiteral("QQ音乐 与 网易云都没有找到《%1》相关的单曲").arg(m_keyword);
    }

    m_onlineList->setSongs(m_onlineSongs, m_lib->favoriteIds(), emptyText);
    m_onlineList->setNowPlaying(m_nowId, m_nowPlaying);
    if (anyLoading) {
        m_onlineHeader->setText(QStringLiteral("在线音乐（QQ音乐 %1 首 · 网易云 %2 首，搜索中…）")
                                    .arg(m_qqSongs.size()).arg(m_neSongs.size()));
    } else {
        m_onlineHeader->setText(QStringLiteral("在线音乐（QQ音乐 %1 首 + 网易云 %2 首，共 %3 首）")
                                    .arg(m_qqSongs.size()).arg(m_neSongs.size()).arg(m_onlineSongs.size()));
    }
    updateStatus();
}

void SearchPage::updateStatus()
{
    if (m_keyword.isEmpty())
        return;
    QStringList parts;
    parts << QStringLiteral("本地 %1 首").arg(m_localSongs.size());
    if (m_qqLoading)
        parts << QStringLiteral("QQ音乐 搜索中…");
    else if (!m_qqError.isEmpty())
        parts << QStringLiteral("QQ音乐 搜索失败（%1）").arg(m_qqError);
    else
        parts << QStringLiteral("QQ音乐 %1 首（含 VIP 标注）").arg(m_qqSongs.size());

    if (m_neLoading)
        parts << QStringLiteral("网易云 搜索筛选中…");
    else if (!m_neError.isEmpty())
        parts << QStringLiteral("网易云 搜索失败（%1）").arg(m_neError);
    else
        parts << QStringLiteral("网易云可播 %1 首").arg(m_neSongs.size());

    parts << QStringLiteral("点哪行播哪个来源 · 双击即播");
    m_status->setText(parts.join(QStringLiteral("  ·  ")));
}
