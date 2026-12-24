#include "PlayerBar.h"

#include "Art.h"
#include "Cards.h"
#include "IconButton.h"
#include "Library.h"
#include "SeekSlider.h"
#include "Theme.h"

#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {

QFont pixFont(int px, bool bold = false)
{
    QFont f;
    f.setPixelSize(px);
    f.setBold(bold);
    return f;
}

} // namespace

// 播放列表弹层
class QueuePopup : public QFrame
{
    Q_OBJECT
public:
    explicit QueuePopup(QWidget *parent = nullptr)
        : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
    {
        setObjectName(QStringLiteral("QueuePopup"));
        setAttribute(Qt::WA_TranslucentBackground, true);
        setFixedSize(348, 430);

        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(14, 14, 14, 12);
        lay->setSpacing(8);

        m_title = new QLabel(QStringLiteral("当前播放"), this);
        m_title->setProperty("role", "section");
        lay->addWidget(m_title);

        m_list = new QListWidget(this);
        m_list->setObjectName(QStringLiteral("QueueList"));
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        lay->addWidget(m_list, 1);

        connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
            if (!item)
                return;
            emit playIndex(item->data(Qt::UserRole).toInt());
            close();
        });
    }

    void setQueue(const QList<Song> &songs, int currentIndex, const QString &label)
    {
        // 透明顶层窗口下自绘圆角背景，避免依赖 QSS 对顶层窗口的渲染
        m_list->clear();
        const QString title = label.isEmpty() ? QStringLiteral("当前播放")
                                              : QStringLiteral("当前播放 · %1").arg(label);
        m_title->setText(QStringLiteral("%1（%2 首）").arg(title).arg(songs.size()));
        const QFont f = pixFont(13);
        for (int i = 0; i < songs.size(); ++i) {
            const Song &s = songs.at(i);
            const QString text = QStringLiteral("%1  %2 - %3").arg(i + 1, 2, 10, QLatin1Char('0')).arg(s.title, s.artist);
            auto *item = new QListWidgetItem(Util::elide(text, f, 286), m_list);
            item->setData(Qt::UserRole, i);
            item->setSizeHint(QSize(0, 42));
            item->setToolTip(QStringLiteral("%1 - %2 · %3").arg(s.title, s.artist, Util::formatTime(s.durationMs)));
        }
        if (currentIndex >= 0 && currentIndex < m_list->count())
            m_list->setCurrentRow(currentIndex);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const ThemePalette &c = ThemeManager::inst().palette();
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(c.border, 1.0));
        p.setBrush(c.card);
        p.drawRoundedRect(r, 14, 14);
    }

signals:
    void playIndex(int index);

private:
    QLabel *m_title = nullptr;
    QListWidget *m_list = nullptr;
};

// ------------------------------------------------------------------ PlayerBar

PlayerBar::PlayerBar(PlayerEngine *engine, Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
    , m_lib(lib)
{
    setObjectName(QStringLiteral("PlayerBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(94);

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(20, 10, 20, 10);
    root->setSpacing(16);

    // ---------------- 左：封面 + 歌名/歌手 + 歌词 + 收藏
    auto *left = new QWidget(this);
    left->setFixedWidth(350);
    auto *lh = new QHBoxLayout(left);
    lh->setContentsMargins(0, 0, 0, 0);
    lh->setSpacing(10);

    m_cover = new CoverWidget(56, left);
    m_cover->setToolTip(QStringLiteral("点击查看歌词页"));
    lh->addWidget(m_cover);

    auto *tv = new QVBoxLayout;
    tv->setContentsMargins(0, 0, 0, 0);
    tv->setSpacing(2);
    m_title = new QLabel(QStringLiteral("未在播放"), left);
    m_title->setObjectName(QStringLiteral("PlayerTitle"));
    m_title->setFixedWidth(176);
    m_artist = new QLabel(QStringLiteral("选择一首歌开始聆听"), left);
    m_artist->setObjectName(QStringLiteral("PlayerArtist"));
    m_artist->setFixedWidth(176);
    tv->addStretch(1);
    tv->addWidget(m_title);
    tv->addWidget(m_artist);
    tv->addStretch(1);
    lh->addLayout(tv);

    m_lyricsBtn = new IconButton(QStringLiteral("lyrics"), QStringLiteral("歌词页"), 34, 18, left);
    lh->addWidget(m_lyricsBtn);

    m_favBtn = new IconButton(QStringLiteral("heart"), QStringLiteral("收藏"), 36, 19, left);
    m_favBtn->setCheckable(true);
    m_favBtn->setIconName(QStringLiteral("heart"), QStringLiteral("heart-filled"));
    m_favBtn->setIconColorOverride(QColor(0xFF, 0x5D, 0x6C), ThemeManager::inst().palette().subText);
    lh->addWidget(m_favBtn);
    lh->addStretch(1);
    root->addWidget(left);

    // 封面 / 歌名 / 歌手 点击进入歌词页
    for (QWidget *w : {static_cast<QWidget *>(m_cover), static_cast<QWidget *>(m_title), static_cast<QWidget *>(m_artist)}) {
        w->installEventFilter(this);
        w->setCursor(Qt::PointingHandCursor);
    }

    // ---------------- 中：控制按钮 + 进度条
    auto *center = new QWidget(this);
    auto *cv = new QVBoxLayout(center);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(2);

    auto *ctrl = new QHBoxLayout;
    ctrl->setContentsMargins(0, 0, 0, 0);
    ctrl->setSpacing(6);
    ctrl->addStretch(1);
    m_modeBtn = new IconButton(QStringLiteral("repeat"), QStringLiteral("播放模式"), 34, 18, center);
    m_prevBtn = new IconButton(QStringLiteral("prev"), QStringLiteral("上一首"), 36, 20, center);
    m_playBtn = new IconButton(QStringLiteral("play"), QStringLiteral("播放"), 46, 22, center);
    m_playBtn->setVariant(IconButton::Variant::Solid);
    m_nextBtn = new IconButton(QStringLiteral("next"), QStringLiteral("下一首"), 36, 20, center);
    ctrl->addWidget(m_modeBtn);
    ctrl->addSpacing(4);
    ctrl->addWidget(m_prevBtn);
    ctrl->addWidget(m_playBtn);
    ctrl->addWidget(m_nextBtn);
    ctrl->addSpacing(4);
    ctrl->addStretch(1);
    cv->addLayout(ctrl);

    auto *prog = new QHBoxLayout;
    prog->setContentsMargins(0, 0, 0, 0);
    prog->setSpacing(10);
    m_curTime = new QLabel(QStringLiteral("00:00"), center);
    m_curTime->setProperty("role", "sub");
    m_curTime->setAlignment(Qt::AlignCenter);
    m_curTime->setFixedWidth(42);
    m_seek = new SeekSlider(Qt::Horizontal, center);
    m_totalTime = new QLabel(QStringLiteral("00:00"), center);
    m_totalTime->setProperty("role", "sub");
    m_totalTime->setAlignment(Qt::AlignCenter);
    m_totalTime->setFixedWidth(42);
    prog->addWidget(m_curTime);
    prog->addWidget(m_seek, 1);
    prog->addWidget(m_totalTime);
    cv->addLayout(prog);
    root->addWidget(center, 1);

    // ---------------- 右：音量 + 播放列表
    auto *right = new QWidget(this);
    right->setFixedWidth(222);
    auto *rh = new QHBoxLayout(right);
    rh->setContentsMargins(0, 0, 0, 0);
    rh->setSpacing(4);
    m_volumeBtn = new IconButton(QStringLiteral("volume"), QStringLiteral("静音"), 34, 19, right);
    m_volumeSlider = new SeekSlider(Qt::Horizontal, right);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setFixedWidth(96);
    m_volumeSlider->setValue(m_engine->volume());
    m_volumeBeforeMute = m_engine->volume() > 0 ? m_engine->volume() : 80;
    m_listBtn = new IconButton(QStringLiteral("list"), QStringLiteral("播放列表"), 36, 19, right);
    rh->addWidget(m_volumeBtn);
    rh->addWidget(m_volumeSlider);
    rh->addSpacing(6);
    rh->addWidget(m_listBtn);
    rh->addStretch(1);
    root->addWidget(right);

    // ---------------- 信号
    connect(m_playBtn, &QAbstractButton::clicked, this, &PlayerBar::onPlayClicked);
    connect(m_prevBtn, &QAbstractButton::clicked, this, &PlayerBar::onPrevClicked);
    connect(m_nextBtn, &QAbstractButton::clicked, this, &PlayerBar::onNextClicked);
    connect(m_lyricsBtn, &QAbstractButton::clicked, this, &PlayerBar::lyricsRequested);
    connect(m_modeBtn, &QAbstractButton::clicked, this, &PlayerBar::onModeClicked);
    connect(m_listBtn, &QAbstractButton::clicked, this, &PlayerBar::onListClicked);
    connect(m_volumeBtn, &QAbstractButton::clicked, this, &PlayerBar::onVolumeClicked);

    connect(m_seek, &SeekSlider::valueChanged, this, [this](int v) {
        if (m_seek->isDragging())
            m_curTime->setText(Util::formatTime(v));
    });
    connect(m_seek, &SeekSlider::seekRequested, this, &PlayerBar::onSeekRequested);
    connect(m_volumeSlider, &SeekSlider::valueChanged, this, [this](int v) {
        m_engine->setVolume(v);
        updateVolumeIcon();
    });
    connect(m_favBtn, &QAbstractButton::clicked, this, [this]() {
        if (!m_engine->hasCurrent())
            return;
        m_lib->toggleFavorite(m_engine->currentSong().id);
        syncFavoriteState();
    });

    connect(m_engine, &PlayerEngine::currentChanged, this, &PlayerBar::onCurrentChanged);
    connect(m_engine, &PlayerEngine::playingChanged, this, &PlayerBar::onPlayingChanged);
    connect(m_engine, &PlayerEngine::positionChanged, this, &PlayerBar::onPositionChanged);
    connect(m_engine, &PlayerEngine::volumeChanged, this, &PlayerBar::onVolumeChanged);
    connect(m_engine, &PlayerEngine::modeChanged, this, &PlayerBar::onModeChanged);
    connect(m_engine, &PlayerEngine::queueChanged, this, [this]() {
        if (m_queuePopup && m_queuePopup->isVisible())
            m_queuePopup->setQueue(m_engine->queue(), m_engine->currentIndex(), m_engine->queueLabel());
    });

    updateVolumeIcon();
    updateModeButton();
    syncFavoriteState();
}

void PlayerBar::refreshTheme()
{
    m_favBtn->setIconColorOverride(QColor(0xFF, 0x5D, 0x6C), ThemeManager::inst().palette().subText);
}

void PlayerBar::onPlayClicked()
{
    if (!m_engine->hasCurrent()) {
        const QList<Song> songs = m_lib->localSongs();
        if (songs.isEmpty())
            return;
        m_engine->playQueue(songs, 0, QStringLiteral("本地音乐"));
        return;
    }
    m_engine->togglePlayPause();
}

void PlayerBar::onPrevClicked()
{
    m_engine->previous();
}

void PlayerBar::onNextClicked()
{
    m_engine->next();
}

void PlayerBar::onModeClicked()
{
    m_engine->cycleMode();
}

void PlayerBar::onListClicked()
{
    showQueuePopup();
}

void PlayerBar::onVolumeClicked()
{
    const int v = m_volumeSlider->value();
    if (v > 0) {
        m_volumeBeforeMute = v;
        m_volumeSlider->setValue(0);
    } else {
        m_volumeSlider->setValue(m_volumeBeforeMute > 0 ? m_volumeBeforeMute : 60);
    }
}

void PlayerBar::onSeekRequested(int ms)
{
    m_engine->seek(ms);
    m_curTime->setText(Util::formatTime(ms));
}

void PlayerBar::onCurrentChanged(const Song &song)
{
    m_cover->setSeed(song.id);
        m_cover->setCoverUrl(song.coverUrl);
    m_title->setText(Util::elide(song.title, pixFont(14, true), 176));
    m_title->setToolTip(song.title);
    m_artist->setText(Util::elide(song.artist, pixFont(12), 176));
    m_artist->setToolTip(song.artist);
    syncFavoriteState();
}

void PlayerBar::onPlayingChanged(bool playing)
{
    m_playBtn->setIconName(playing ? QStringLiteral("pause") : QStringLiteral("play"));
    m_playBtn->setToolTip(playing ? QStringLiteral("暂停") : QStringLiteral("播放"));
}

void PlayerBar::onPositionChanged(qint64 pos, qint64 dur)
{
    const int d = int(qMax<qint64>(0, dur));
    if (d != m_lastDuration) {
        m_lastDuration = d;
        m_seek->setRange(0, d);
        m_totalTime->setText(Util::formatTime(d));
    }
    if (!m_seek->isDragging()) {
        m_seek->setValue(int(qBound<qint64>(qint64(0), pos, qint64(qMax(1, d)))));
        m_curTime->setText(Util::formatTime(int(pos)));
    }
}

void PlayerBar::onVolumeChanged(int volume)
{
    if (m_volumeSlider->value() != volume) {
        QSignalBlocker blocker(m_volumeSlider);
        m_volumeSlider->setValue(volume);
    }
    updateVolumeIcon();
}

void PlayerBar::onModeChanged(PlayerEngine::PlayMode)
{
    updateModeButton();
}

void PlayerBar::updateVolumeIcon()
{
    const int v = m_volumeSlider->value();
    m_volumeBtn->setIconName(v == 0 ? QStringLiteral("volume-x") : QStringLiteral("volume"));
    m_volumeBtn->setToolTip(v == 0 ? QStringLiteral("取消静音") : QStringLiteral("静音"));
}

void PlayerBar::updateModeButton()
{
    switch (m_engine->mode()) {
    case PlayerEngine::PlayMode::ListLoop:
        m_modeBtn->setIconName(QStringLiteral("repeat"));
        m_modeBtn->setToolTip(QStringLiteral("播放模式：列表循环"));
        break;
    case PlayerEngine::PlayMode::SingleLoop:
        m_modeBtn->setIconName(QStringLiteral("repeat-one"));
        m_modeBtn->setToolTip(QStringLiteral("播放模式：单曲循环"));
        break;
    case PlayerEngine::PlayMode::Shuffle:
        m_modeBtn->setIconName(QStringLiteral("shuffle"));
        m_modeBtn->setToolTip(QStringLiteral("播放模式：随机播放"));
        break;
    }
}

void PlayerBar::syncFavoriteState()
{
    const bool has = m_engine->hasCurrent();
    m_favBtn->setEnabled(has);
    const bool fav = has && m_lib->isFavorite(m_engine->currentSong().id);
    if (m_favBtn->isChecked() != fav) {
        QSignalBlocker blocker(m_favBtn);
        m_favBtn->setChecked(fav);
    }
    m_favBtn->update();
}

void PlayerBar::showQueuePopup()
{
    if (!m_queuePopup) {
        m_queuePopup = new QueuePopup(this);
        connect(m_queuePopup, &QueuePopup::playIndex, this, [this](int index) { m_engine->playAt(index); });
    }
    m_queuePopup->setQueue(m_engine->queue(), m_engine->currentIndex(), m_engine->queueLabel());

    const QPoint anchor = m_listBtn->mapToGlobal(QPoint(m_listBtn->width(), 0));
    int x = anchor.x() - m_queuePopup->width() + 26;
    int y = anchor.y() - m_queuePopup->height() - 10;
    if (QScreen *scr = QGuiApplication::screenAt(anchor)) {
        const QRect avail = scr->availableGeometry();
        x = qBound(avail.left() + 8, x, avail.right() - m_queuePopup->width() - 8);
        y = qMax(avail.top() + 8, y);
    }
    m_queuePopup->move(x, y);
    m_queuePopup->show();
}

bool PlayerBar::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_cover || watched == m_title || watched == m_artist)
        && event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            emit lyricsRequested();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

#include "PlayerBar.moc"
