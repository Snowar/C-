#include "LyricsPage.h"

#include "Art.h"
#include "Cards.h"
#include "LyricsService.h"
#include "LyricsWidget.h"
#include "PlayerEngine.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QShowEvent>
#include <QVBoxLayout>

namespace {

QFont pxFont(int px, bool bold = false)
{
    QFont f;
    f.setPixelSize(px);
    f.setBold(bold);
    return f;
}

} // namespace

LyricsPage::LyricsPage(PlayerEngine *engine, LyricsService *lyricsService, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
    , m_service(lyricsService)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(30, 16, 30, 20);
    root->setSpacing(6);

    auto *top = new QHBoxLayout;
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(10);
    auto *back = new QPushButton(QStringLiteral("← 返回"), this);
    back->setObjectName(QStringLiteral("GhostButton"));
    back->setCursor(Qt::PointingHandCursor);
    back->setFocusPolicy(Qt::NoFocus);
    connect(back, &QPushButton::clicked, this, &LyricsPage::backRequested);
    top->addWidget(back);
    top->addStretch(1);
    auto *hint = new QLabel(QStringLiteral("逐字同步 · 点击歌词行可跳转到对应时间"), this);
    hint->setProperty("role", "muted");
    top->addWidget(hint);
    root->addLayout(top);

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 10, 0, 0);
    body->setSpacing(40);

    // 左：大封面 + 歌曲信息
    auto *left = new QWidget(this);
    left->setFixedWidth(320);
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(8);

    m_cover = new CoverWidget(300, left);
    lv->addWidget(m_cover);
    lv->addSpacing(8);

    m_title = new QLabel(left);
    m_title->setObjectName(QStringLiteral("LyricsTitle"));
    m_title->setFixedWidth(318);
    m_artist = new QLabel(left);
    m_artist->setObjectName(QStringLiteral("LyricsArtist"));
    m_artist->setFixedWidth(318);
    m_album = new QLabel(left);
    m_album->setObjectName(QStringLiteral("LyricsAlbum"));
    m_album->setFixedWidth(318);
    m_source = new QLabel(left);
    m_source->setObjectName(QStringLiteral("LyricsSource"));
    m_source->setFixedWidth(318);
    m_source->setWordWrap(true);

    lv->addWidget(m_title);
    lv->addWidget(m_artist);
    lv->addWidget(m_album);
    lv->addSpacing(2);
    lv->addWidget(m_source);
    lv->addStretch(1);
    body->addWidget(left);

    // 右：逐字同步歌词
    m_lyricsWidget = new LyricsWidget(this);
    body->addWidget(m_lyricsWidget, 1);
    root->addLayout(body, 1);

    connect(m_engine, &PlayerEngine::currentChanged, this, &LyricsPage::onCurrentChanged);
    connect(m_engine, &PlayerEngine::positionChanged, this, &LyricsPage::onPositionChanged);
    if (m_service)
        connect(m_service, &LyricsService::lyricsAvailable, this, &LyricsPage::onLyricsAvailable);
    connect(m_lyricsWidget, &LyricsWidget::lineSeekRequested, this, [this](int ms) {
        if (m_hasCurrent)
            m_engine->seek(ms);
    });

    onCurrentChanged(m_engine->hasCurrent() ? m_engine->currentSong() : Song());
}

void LyricsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // 每次进入页面都重新同步：隐藏期间可能切过歌/拖过进度/歌词已联网更新
    onCurrentChanged(m_engine->hasCurrent() ? m_engine->currentSong() : Song());
    if (m_hasCurrent)
        onPositionChanged(m_engine->position(), m_engine->duration());
}

void LyricsPage::reloadLyrics()
{
    m_lyrics = (m_hasCurrent && m_service) ? m_service->lyricsFor(m_song) : Lyrics();
    // 本地没有逐字时间轴（无歌词或只有行级 LRC）时，触发一次联网逐字歌词检索
    if (m_hasCurrent && m_service && !m_lyrics.hasWordTimings())
        m_service->requestOnline(m_song);
}

void LyricsPage::applyLyricsToWidget()
{
    m_lyricsWidget->setLyrics(m_lyrics);
    if (m_lyrics.isEmpty()) {
            m_lyricsWidget->setPlaceholder(m_hasCurrent
                                           ? QStringLiteral("暂无歌词\n可放置同名 .yrc / .lrc 到音频同目录；联网可用时会自动检索逐字歌词")
                                           : QStringLiteral("播放歌曲后在这里逐字同步显示歌词"));
    } else {
        m_lyricsWidget->setPosition(m_engine->position());
    }
}

void LyricsPage::onCurrentChanged(const Song &song)
{
    m_hasCurrent = m_engine->hasCurrent() && !song.id.isEmpty();
    m_song = m_hasCurrent ? song : Song();
    reloadLyrics();
    refreshSongInfo();
    applyLyricsToWidget();
}

void LyricsPage::onLyricsAvailable(const QString &songId)
{
    if (!m_hasCurrent || m_song.id != songId)
        return;
    reloadLyrics();
    refreshSongInfo();
    m_lyricsWidget->setLyrics(m_lyrics);
    if (!m_lyrics.isEmpty())
        m_lyricsWidget->setPosition(m_engine->position());
}

void LyricsPage::onPositionChanged(qint64 pos, qint64)
{
    if (!isVisible() || !m_hasCurrent || m_lyrics.isEmpty())
        return;
    m_lyricsWidget->setPosition(pos);
}

void LyricsPage::refreshSongInfo()
{
    if (!m_hasCurrent) {
        m_cover->setSeed(QString());
        m_cover->setCoverUrl(QString());
        m_title->setText(QStringLiteral("未在播放"));
        m_title->setToolTip(QString());
        m_artist->setText(QStringLiteral("在任意列表中选择歌曲开始聆听"));
        m_artist->setToolTip(QString());
        m_album->setVisible(false);
        m_source->setVisible(false);
        return;
    }

    m_cover->setSeed(m_song.id);
        m_cover->setCoverUrl(m_song.coverUrl);
    m_title->setText(Util::elide(m_song.title, pxFont(22, true), 318));
    m_title->setToolTip(m_song.title);
    const QString artist = m_song.artist.isEmpty() ? QStringLiteral("未知歌手") : m_song.artist;
    m_artist->setText(Util::elide(artist, pxFont(14), 318));
    m_artist->setToolTip(artist);
    m_album->setVisible(!m_song.album.isEmpty());
    m_album->setText(Util::elide(QStringLiteral("专辑：%1").arg(m_song.album), pxFont(12), 318));
    m_source->setVisible(true);

    if (m_lyrics.isEmpty())
        m_source->setText(QStringLiteral("暂无歌词 · 可放置同名 .yrc / .lrc，或等待联网逐字歌词"));
    else if (m_lyrics.hasWordTimings())
        m_source->setText(QStringLiteral("逐字歌词（卡拉 OK 同步） · 共 %1 行，其中 %2 行逐字")
                              .arg(m_lyrics.count())
                              .arg(m_lyrics.wordTimedLineCount()));
    else
        m_source->setText(QStringLiteral("行级歌词 · 共 %1 行（逐字按行时间均匀扫过）").arg(m_lyrics.count()));
}
