#include "RadioPage.h"

#include "Cards.h"
#include "Library.h"
#include "PlayerEngine.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QVBoxLayout>
#include <algorithm>

namespace {

void shuffleSongs(QList<Song> &list)
{
    // Fisher-Yates 洗牌（跨 Qt 版本稳定）
    for (int i = list.size() - 1; i > 0; --i) {
        const int j = QRandomGenerator::global()->bounded(i + 1);
        list.swapItemsAt(i, j);
    }
}

} // namespace

RadioPage::RadioPage(Library *lib, PlayerEngine *engine, QWidget *parent)
    : QWidget(parent)
    , m_lib(lib)
    , m_engine(engine)
{
    m_channels = {
        {QStringLiteral("深夜书房 FM"), QStringLiteral("钢琴与纯音乐，适合阅读、刷题与静心"),
         QStringLiteral("钢琴 纯音乐 安静"), QString(), QString(), {}, {}},
        {QStringLiteral("通勤节拍 FM"), QStringLiteral("轻快节奏的流行旋律，给路上加点动力"),
         QStringLiteral("流行 节奏 欢快 通勤"), QString(), QString(), {}, {}},
        {QStringLiteral("咖啡时光 FM"), QStringLiteral("慵懒午后，爵士与民谣的慢时光"),
         QStringLiteral("爵士 民谣 咖啡 午后"), QString(), QString(), {}, {}},
        {QStringLiteral("清晨唤醒 FM"), QStringLiteral("清新治愈的人声旋律，元气满满开场"),
         QStringLiteral("清晨 治愈 清新 人声"), QString(), QString(), {}, {}},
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

    auto *titleRow = new QHBoxLayout;
    auto *titleCol = new QVBoxLayout;
    auto *title = new QLabel(QStringLiteral("电台"), content);
    title->setProperty("role", "pageTitle");
    auto *sub = new QLabel(QStringLiteral("场景电台 · 在线随机点歌、自动续播、看逐字歌词，永远听不完"), content);
    sub->setProperty("role", "pageSub");
    titleCol->addWidget(title);
    titleCol->addWidget(sub);
    titleRow->addLayout(titleCol);
    titleRow->addStretch(1);

    m_shuffleBtn = new QPushButton(QStringLiteral("换一批"), content);
    m_shuffleBtn->setObjectName(QStringLiteral("GhostButton"));
    m_shuffleBtn->setCursor(Qt::PointingHandCursor);
    m_shuffleBtn->setFocusPolicy(Qt::NoFocus);
    m_shuffleBtn->setToolTip(QStringLiteral("当前电台随机换一批歌曲重新播放"));
    connect(m_shuffleBtn, &QPushButton::clicked, this, [this]() {
        const int ch = m_activeChannel >= 0 ? m_activeChannel : 0;
        playChannel(ch, true);
    });
    titleRow->addWidget(m_shuffleBtn, 0, Qt::AlignBottom);
    lay->addLayout(titleRow);

    m_status = new QLabel(QStringLiteral("点击任意电台卡片即可在线收听；曲目剩余不足 3 首时自动补充新歌。"), content);
    m_status->setProperty("role", "sub");
    m_status->setWordWrap(true);
    lay->addWidget(m_status);
    lay->addSpacing(4);

    for (int i = 0; i < m_channels.size(); ++i) {
        const Channel &ch = m_channels.at(i);
        const char *seeds[4] = {"radio:study", "radio:commute", "radio:cafe", "radio:morning"};
        auto *card = new RadioCard(ch.title, ch.desc, QString::fromLatin1(seeds[i % 4]), 0, content);
        connect(card, &RadioCard::clicked, this, [this, i]() { playChannel(i, false); });
        lay->addWidget(card);
        m_cards.append(card);
    }

    lay->addStretch(1);
    scroll->setWidget(content);
    root->addWidget(scroll);

    bindEngine(m_engine);
    resolveChannelMeta();
}

void RadioPage::bindEngine(PlayerEngine *engine)
{
    m_engine = engine;
    if (!m_engine)
        return;
    connect(m_engine, &PlayerEngine::currentChanged, this, [this](const Song &) { maybeRefill(); });
    connect(m_engine, &PlayerEngine::queueChanged, this, [this]() { maybeRefill(); });
}

void RadioPage::resolveChannelMeta()
{
    for (int i = 0; i < m_channels.size(); ++i) {
        OnlineMusic::inst().searchPlaylists(m_channels.at(i).keyword, 2, this,
            [this, i](const QList<OnlineMusic::PlaylistInfo> &list, const QString &) {
                if (i < 0 || i >= m_channels.size() || list.isEmpty())
                    return;
                m_channels[i].playlistId = list.first().id;
                m_channels[i].sourceName = list.first().name;
                if (i < m_cards.size() && !m_channels[i].sourceName.isEmpty())
                    m_status->setToolTip(QStringLiteral("频道曲库来自公开歌单，随机抽取免登录可播放曲目"));
            });
    }
}

void RadioPage::playChannel(int index, bool freshBatch)
{
    if (index < 0 || index >= m_channels.size())
        return;
    Channel &ch = m_channels[index];

    if (ch.playlistId.isEmpty()) {
        // 频道歌单 ID 尚未解析出来：现场搜一次再开播
        m_status->setText(QStringLiteral("正在获取「%1」的频道曲库…").arg(ch.title));
        OnlineMusic::inst().searchPlaylists(ch.keyword, 2, this,
            [this, index](const QList<OnlineMusic::PlaylistInfo> &list, const QString &err) {
                if (!err.isEmpty() || list.isEmpty()) {
                    m_status->setText(QStringLiteral("频道曲库获取失败：%1，请检查网络后重试").arg(err));
                    emit toast(QStringLiteral("电台曲库获取失败：%1").arg(err));
                    return;
                }
                m_channels[index].playlistId = list.first().id;
                m_channels[index].sourceName = list.first().name;
                playChannel(index, true);
            });
        return;
    }

    // 有候选池且不是强制换一批：直接池内随机开播（秒开零等待）
    if (!freshBatch && ch.pool.size() >= 12) {
        QList<Song> bag = ch.pool;
        shuffleSongs(bag);
        const QList<Song> initial = bag.mid(0, 20);
        ch.pool = bag.mid(20);
        m_activeChannel = index;
        m_playingFromRadio = true;
        ch.playedSongs.append(initial);
        if (!initial.isEmpty())
            m_lib->upsertSongs(initial, false);
        m_cards.at(index)->setSongCount(ch.pool.size() + initial.size());
        m_status->setText(QStringLiteral("正在收听「%1」 · 随机在线电台，自动续播中").arg(ch.title));
        m_engine->playQueue(initial, 0, QStringLiteral("电台 · %1").arg(ch.title));
        refresh();
        return;
    }

    m_status->setText(QStringLiteral("正在为「%1」精选可在线播放的歌曲…").arg(ch.title));
    m_shuffleBtn->setEnabled(false);

    OnlineMusic::inst().fetchPlayablePlaylist(ch.playlistId, 60, this,
        [this, index](bool ok, const QList<Song> &songs, const OnlineMusic::PlaylistInfo &info, const QString &err) {
            m_shuffleBtn->setEnabled(true);
            if (!ok) {
                m_status->setText(QStringLiteral("「%1」加载失败：%2").arg(m_channels.at(index).title, err));
                emit toast(QStringLiteral("电台加载失败：%1").arg(err));
                return;
            }
            if (songs.isEmpty()) {
                m_status->setText(QStringLiteral("「%1」当前没有找到免登录可播的歌曲，请换个频道试试").arg(m_channels.at(index).title));
                return;
            }

            Channel &ch = m_channels[index];
            QList<Song> bag = songs;
            shuffleSongs(bag);
            const QList<Song> initial = bag.mid(0, 20);
            ch.pool = bag.mid(20);
            ch.sourceName = info.name;
            m_activeChannel = index;
            m_playingFromRadio = true;
            ch.playedSongs = initial;
            m_lib->upsertSongs(initial, false);

            m_cards.at(index)->setSongCount(songs.size());
            m_status->setText(QStringLiteral("正在收听「%1」 · 已为你随机挑选 %2 首（已过滤 VIP）")
                                  .arg(ch.title).arg(initial.size()));
            m_engine->playQueue(initial, 0, QStringLiteral("电台 · %1").arg(ch.title));
            refresh();
            emit toast(QStringLiteral("已开启「%1」，随机播放 %2 首在线歌曲").arg(ch.title).arg(initial.size()));
        });
}

void RadioPage::maybeRefill()
{
    if (!m_engine || m_activeChannel < 0 || !m_playingFromRadio)
        return;
    if (!m_engine->queueLabel().startsWith(QStringLiteral("电台")))
        return;
    const int remaining = m_engine->queue().size() - 1 - m_engine->currentIndex();
    if (remaining >= 3)
        return;

    Channel &ch = m_channels[m_activeChannel];
    QSet<QString> inQueue;
    for (const Song &s : m_engine->queue())
        inQueue.insert(s.id);

    QList<Song> fresh;
    for (const Song &s : ch.pool) {
        if (!inQueue.contains(s.id)) {
            fresh.append(s);
            inQueue.insert(s.id);
        }
        if (fresh.size() >= 15)
            break;
    }
    if (!fresh.isEmpty()) {
        m_engine->appendQueue(fresh);
        ch.playedSongs.append(fresh);
    }

    // 候选池余量不足时后台再拉一批补池
    if (ch.pool.size() < 15 && !ch.playlistId.isEmpty() && ch.playlistId != QStringLiteral("__loading__")) {
        const QString pid = ch.playlistId;
        ch.playlistId = QStringLiteral("__loading__"); // 防止并发重复拉取
        OnlineMusic::inst().fetchPlayablePlaylist(pid, 50, this,
            [this, idx = m_activeChannel, pid](bool ok, const QList<Song> &songs, const OnlineMusic::PlaylistInfo &, const QString &) {
                if (idx < 0 || idx >= m_channels.size())
                    return;
                Channel &c = m_channels[idx];
                c.playlistId = pid;
                if (ok) {
                    for (const Song &s : songs)
                        c.pool.append(s);
                    shuffleSongs(c.pool);
                }
            });
        return;
    }

    if (!fresh.isEmpty())
        m_status->setText(QStringLiteral("正在收听「%1」 · 已自动续播 %2 首新歌").arg(ch.title).arg(fresh.size()));
}

void RadioPage::refresh()
{
    for (int i = 0; i < m_cards.size(); ++i) {
        bool isCurrent = (m_playingFromRadio && m_nowId.startsWith(QLatin1String("ne:"))
                          && i == m_activeChannel);
        m_cards.at(i)->setNowPlaying(isCurrent, m_nowPlaying);
    }
}

void RadioPage::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    if (!songId.startsWith(QLatin1String("ne:")))
        m_playingFromRadio = false;
    refresh();
}
