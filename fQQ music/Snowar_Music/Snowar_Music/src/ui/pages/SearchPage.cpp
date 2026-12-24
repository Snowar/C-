#include "SearchPage.h"

#include "Library.h"
#include "OnlineSearch.h"
#include "SongListView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

SearchPage::SearchPage(Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
    , m_online(new OnlineSearch(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 20, 28, 14);
    root->setSpacing(8);

    m_title = new QLabel(QStringLiteral("搜索"), this);
    m_title->setProperty("role", "pageTitle");
    m_status = new QLabel(QStringLiteral("在顶部搜索框输入关键词，回车即可同时搜索本地曲库与互联网"), this);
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

    m_onlineHeader = new QLabel(QStringLiteral("联网搜索"), this);
    m_onlineHeader->setProperty("role", "section");
    root->addWidget(m_onlineHeader);

    m_onlineList = new SongListView(this);
    root->addWidget(m_onlineList, 1);

    connect(m_online, &OnlineSearch::started, this, &SearchPage::onOnlineStarted);
    connect(m_online, &OnlineSearch::finished, this, &SearchPage::onOnlineFinished);
    connect(m_online, &OnlineSearch::failed, this, &SearchPage::onOnlineFailed);

    connect(m_localList, &SongListView::playRequested, this, [this](int index) {
        if (index < 0 || index >= m_localSongs.size())
            return;
        const Song &s = m_localSongs.at(index);
        if (!s.hasLocalFile()) {
            emit toast(QStringLiteral("「%1」是在线歌曲元数据，不支持本地播放").arg(s.title));
            return;
        }
        emit playLocalResults(m_localSongs, index);
    });
    connect(m_onlineList, &SongListView::playRequested, this, [this](int index) {
        if (index < 0 || index >= m_onlineSongs.size())
            return;
        emit toast(QStringLiteral("「%1」为 iTunes 元数据，当前环境未集成在线音频解码，暂不支持试听").arg(m_onlineSongs.at(index).title));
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

    m_onlineSongs.clear();
    m_onlineError.clear();
    m_onlineLoading = true;

    refreshLocal();
    refreshOnlineView();
    m_online->search(kw);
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

void SearchPage::refreshOnlineView()
{
    QString emptyText;
    if (m_onlineLoading)
        emptyText = QStringLiteral("正在联网搜索…");
    else if (!m_onlineError.isEmpty())
        emptyText = QStringLiteral("联网搜索不可用：%1\n已自动降级为本地结果").arg(m_onlineError);
    else if (m_keyword.isEmpty())
        emptyText = QStringLiteral("在顶部搜索框输入关键词开始联网搜索");
    else
        emptyText = QStringLiteral("互联网上没有找到相关歌曲");

    m_onlineList->setSongs(m_onlineSongs, m_lib->favoriteIds(), emptyText);
    m_onlineList->setNowPlaying(m_nowId, m_nowPlaying);
    m_onlineHeader->setText(m_onlineLoading ? QStringLiteral("联网搜索（搜索中…）")
                                            : QStringLiteral("联网搜索（%1 首 · iTunes）").arg(m_onlineSongs.size()));
    updateStatus();
}

void SearchPage::updateStatus()
{
    if (m_keyword.isEmpty())
        return;
    QStringList parts;
    parts << QStringLiteral("本地 %1 首").arg(m_localSongs.size());
    if (m_onlineLoading)
        parts << QStringLiteral("联网搜索中…");
    else if (!m_onlineError.isEmpty())
        parts << QStringLiteral("联网搜索不可用（%1），已降级").arg(m_onlineError);
    else
        parts << QStringLiteral("联网搜索 %1 首 · 数据来源 iTunes Search API").arg(m_onlineSongs.size());
    m_status->setText(parts.join(QStringLiteral("  ·  ")));
}

void SearchPage::onOnlineStarted(const QString &keyword)
{
    if (keyword != m_keyword)
        return;
    m_onlineLoading = true;
    updateStatus();
}

void SearchPage::onOnlineFinished(const QString &keyword, const QList<Song> &songs)
{
    if (keyword != m_keyword)
        return;
    m_onlineLoading = false;
    m_onlineError.clear();
    m_onlineSongs = songs;

    // 写入 songs 表（不触发全局刷新），这样收藏在线歌曲后仍能关联回歌曲信息
    if (!songs.isEmpty())
        m_lib->upsertSongs(songs, false);

    refreshOnlineView();
}

void SearchPage::onOnlineFailed(const QString &keyword, const QString &error)
{
    if (keyword != m_keyword)
        return;
    m_onlineLoading = false;
    m_onlineError = error;
    m_onlineSongs.clear();
    refreshOnlineView();
}
