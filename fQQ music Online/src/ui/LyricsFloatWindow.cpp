#include "LyricsFloatWindow.h"

#include "Art.h"
#include "Cards.h"
#include "IconButton.h"
#include "LyricPaint.h"
#include "LyricsService.h"
#include "PlayerEngine.h"
#include "Theme.h"

#include <QCursor>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <QVBoxLayout>

namespace {

constexpr int kWidth = 404;
constexpr int kHeight = 164;
constexpr int kTitleWidth = 252;

QFont pxFont(int px, bool bold = false)
{
    QFont f;
    f.setPixelSize(px);
    f.setBold(bold);
    return f;
}

} // namespace

// 桌面歌词的当前行：卡拉 OK 式逐字填充（已唱到的字用主题色，未唱到的字用次要色）
class SweepLabel : public QWidget
{
public:
    explicit SweepLabel(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(28);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    // 静态整行（歌名提示 / 暂无歌词）
    void setStatic(const QString &text)
    {
        if (m_static && m_staticText == text)
            return;
        m_static = true;
        m_staticText = text;
        update();
    }

    // 逐字/逐行歌词行：text 完整文本，words 可为空（行级回退）
    void setLine(const QString &text, const QList<LyricWord> &words, int lineStart, int lineEnd)
    {
        m_static = false;
        m_text = text;
        m_words = words;
        m_lineStart = lineStart;
        m_lineEnd = lineEnd;
        update();
    }

    void setTime(qint64 ms)
    {
        if (m_timeMs == ms)
            return;
        m_timeMs = ms;
        if (!m_static)
            update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        const ThemePalette &c = ThemeManager::inst().palette();

        const QFont f = pxFont(16, true);
        const QFontMetricsF fm(f);
        const QString src = m_static ? m_staticText : m_text;
        if (src.isEmpty())
            return;

        const qreal fullW = fm.horizontalAdvance(src);
        const bool elided = fullW > width();
        const QString shown = elided ? Util::elide(src, f, width()) : src;
        const qreal totalW = fm.horizontalAdvance(shown);
        const qreal x0 = (width() - totalW) / 2.0;
        const qreal yBase = (height() - fm.height()) / 2.0 + fm.ascent();
        p.setFont(f);

        if (m_static) {
            p.setPen(c.accent);
            p.drawText(QPointF(x0, yBase), shown);
            return;
        }

        qreal filled = LyricPaint::filledWidthPx(f, m_text, m_words, m_lineStart, m_lineEnd, m_timeMs);
        if (elided && fullW > 0.0)
            filled = totalW * (filled / fullW);
        filled = qBound<qreal>(0.0, filled, totalW);

        // 未唱到的部分
        p.setPen(c.subText);
        p.drawText(QPointF(x0, yBase), shown);
        // 已唱到的部分（逐字裁剪填充）
        if (filled > 0.5) {
            p.save();
            p.setClipRect(QRectF(x0, 0, filled + 0.75, height()));
            p.setPen(c.accent);
            p.drawText(QPointF(x0, yBase), shown);
            p.restore();
        }
    }

private:
    bool m_static = true;
    QString m_staticText;
    QString m_text;
    QList<LyricWord> m_words;
    int m_lineStart = 0;
    int m_lineEnd = 4000;
    qint64 m_timeMs = 0;
};

LyricsFloatWindow::LyricsFloatWindow(PlayerEngine *engine, LyricsService *lyricsService, QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , m_engine(engine)
    , m_service(lyricsService)
{
    setObjectName(QStringLiteral("LyricsFloatWindow"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setWindowTitle(QStringLiteral("Snowar Music · 桌面歌词"));
    setFixedSize(kWidth, kHeight);
    setCursor(Qt::SizeAllCursor);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 12, 16);
    root->setSpacing(2);

    // 第 1 行：小封面 + 歌名/歌手 + 返回主窗口
    auto *row1 = new QHBoxLayout;
    row1->setContentsMargins(0, 0, 0, 0);
    row1->setSpacing(8);
    m_cover = new CoverWidget(36, this);
    row1->addWidget(m_cover);

    auto *info = new QVBoxLayout;
    info->setContentsMargins(0, 0, 0, 0);
    info->setSpacing(1);
    m_title = new QLabel(this);
    m_title->setFixedWidth(kTitleWidth);
    m_artist = new QLabel(this);
    m_artist->setFixedWidth(kTitleWidth);
    info->addWidget(m_title);
    info->addWidget(m_artist);
    row1->addLayout(info);
    row1->addStretch(1);
    m_backBtn = new IconButton(QStringLiteral("expand"), QStringLiteral("返回主窗口"), 30, 15, this);
    row1->addWidget(m_backBtn, 0, Qt::AlignTop);
    root->addLayout(row1);

    root->addSpacing(2);

    // 当前歌词（逐字填充）/ 下一句
    m_lyric = new SweepLabel(this);
    m_lyric->setToolTip(QStringLiteral("桌面歌词"));
    root->addWidget(m_lyric);

    m_next = new QLabel(this);
    m_next->setAlignment(Qt::AlignCenter);
    m_next->setFixedHeight(18);
    root->addWidget(m_next);

    root->addStretch(1);

    // 控制：上一首 / 播放暂停 / 下一首
    auto *ctrl = new QHBoxLayout;
    ctrl->setContentsMargins(0, 0, 0, 0);
    ctrl->setSpacing(10);
    ctrl->addStretch(1);
    m_prevBtn = new IconButton(QStringLiteral("prev"), QStringLiteral("上一首"), 34, 17, this);
    m_playBtn = new IconButton(QStringLiteral("play"), QStringLiteral("播放"), 38, 17, this);
    m_playBtn->setVariant(IconButton::Variant::Solid);
    m_nextBtn = new IconButton(QStringLiteral("next"), QStringLiteral("下一首"), 34, 17, this);
    ctrl->addWidget(m_prevBtn);
    ctrl->addWidget(m_playBtn);
    ctrl->addWidget(m_nextBtn);
    ctrl->addStretch(1);
    root->addLayout(ctrl);

    connect(m_backBtn, &QAbstractButton::clicked, this, &LyricsFloatWindow::backToMainRequested);
    connect(m_prevBtn, &QAbstractButton::clicked, this, [this]() { m_engine->previous(); });
    connect(m_nextBtn, &QAbstractButton::clicked, this, [this]() { m_engine->next(); });
    connect(m_playBtn, &QAbstractButton::clicked, this, [this]() { m_engine->togglePlayPause(); });

    connect(m_engine, &PlayerEngine::currentChanged, this, &LyricsFloatWindow::onCurrentChanged);
    connect(m_engine, &PlayerEngine::playingChanged, this, &LyricsFloatWindow::onPlayingChanged);
    connect(m_engine, &PlayerEngine::positionChanged, this, &LyricsFloatWindow::onPositionChanged);
    if (m_service)
        connect(m_service, &LyricsService::lyricsAvailable, this, &LyricsFloatWindow::onLyricsAvailable);
    connect(&ThemeManager::inst(), &ThemeManager::themeChanged, this, &LyricsFloatWindow::refreshTheme);

    refreshTheme();
    syncFromEngine();
}

void LyricsFloatWindow::refreshTheme()
{
    const ThemePalette &c = ThemeManager::inst().palette();
    m_title->setStyleSheet(QStringLiteral("color:%1; font-size:13px; font-weight:600; background:transparent;")
                               .arg(c.text.name()));
    m_artist->setStyleSheet(QStringLiteral("color:%1; font-size:11px; background:transparent;")
                                .arg(c.subText.name()));
    m_next->setStyleSheet(QStringLiteral("color:%1; font-size:12px; background:transparent;")
                              .arg(c.subText.name()));
    if (m_lyric)
        m_lyric->update();
    update();
}

void LyricsFloatWindow::applySong(const Song &song)
{
    m_hasSong = m_engine->hasCurrent() && !song.id.isEmpty();
    m_song = m_hasSong ? song : Song();
    m_shownLine = -99;

    if (!m_hasSong) {
        m_cover->setSeed(QString());
        m_cover->setCoverUrl(QString());
        m_title->setText(QStringLiteral("未在播放"));
        m_title->setToolTip(QString());
        m_artist->setText(QStringLiteral("在列表里点一首歌开始聆听"));
        m_artist->setToolTip(QString());
        m_lyrics = Lyrics();
        return;
    }

    m_cover->setSeed(m_song.id);
        m_cover->setCoverUrl(m_song.coverUrl);
    m_title->setText(Util::elide(m_song.title, pxFont(13, true), kTitleWidth));
    m_title->setToolTip(m_song.title);
    const QString artist = m_song.artist.isEmpty() ? QStringLiteral("未知歌手") : m_song.artist;
    m_artist->setText(Util::elide(artist, pxFont(11), kTitleWidth));
    m_artist->setToolTip(artist);

    m_lyrics = m_service ? m_service->lyricsFor(m_song) : Lyrics();
    if (m_service && !m_lyrics.hasWordTimings())
        m_service->requestOnline(m_song); // 本地无逐字歌词：异步拉取逐字歌词，回来后再升级
}

void LyricsFloatWindow::syncFromEngine()
{
    applySong(m_engine->hasCurrent() ? m_engine->currentSong() : Song());
    m_playing = m_engine->isPlaying();
    updatePlayButton();
    m_pos = m_engine->position();
    m_dur = m_engine->duration();
    updateLyricTexts();
    m_lyric->setTime(m_pos);
    update();
}

void LyricsFloatWindow::updatePlayButton()
{
    m_playBtn->setIconName(m_playing ? QStringLiteral("pause") : QStringLiteral("play"));
    m_playBtn->setToolTip(m_playing ? QStringLiteral("暂停") : QStringLiteral("播放"));
}

void LyricsFloatWindow::updateLyricTexts()
{
    int key = 0;
    if (!m_hasSong)
        key = -3;
    else if (m_lyrics.isEmpty())
        key = -2;
    else {
        const int idx = m_lyrics.indexAt(m_pos);
        key = idx < 0 ? -1 : idx;
    }
    if (key == m_shownLine)
        return;
    m_shownLine = key;

    const int textWidth = kWidth - 32;
    if (key == -3) {
        m_lyric->setStatic(QStringLiteral("♪ Snowar Music"));
        m_next->setText(QStringLiteral("最小化时继续陪你听歌"));
        return;
    }
    if (key == -2) {
        m_lyric->setStatic(Util::elide(QStringLiteral("♪ %1").arg(m_song.title), pxFont(16, true), textWidth));
        m_next->setText(QStringLiteral("暂无歌词 · 将同名 .yrc/.lrc 放到音频同目录"));
        return;
    }
    if (key == -1) {
        // 第一句歌词之前：显示歌名 + 预告第一句
        m_lyric->setStatic(Util::elide(QStringLiteral("♪ %1").arg(m_song.title), pxFont(16, true), textWidth));
        m_next->setText(Util::elide(m_lyrics.line(0).text, pxFont(12), textWidth));
        return;
    }

    // 当前行：卡拉 OK 逐字填充
    const LyricLine &line = m_lyrics.line(key);
    int lineEnd = line.timeMs + qMax(6000, line.durationMs);
    if (key + 1 < m_lyrics.count())
        lineEnd = qMin(lineEnd, m_lyrics.line(key + 1).timeMs);
    if (lineEnd <= line.timeMs)
        lineEnd = line.timeMs + 6000;
    m_lyric->setLine(line.text, line.words, line.timeMs, lineEnd);

    if (key + 1 < m_lyrics.count())
        m_next->setText(Util::elide(m_lyrics.line(key + 1).text, pxFont(12), textWidth));
    else
        m_next->setText(QStringLiteral("— 完 —"));
}

void LyricsFloatWindow::onCurrentChanged(const Song &song)
{
    applySong(song);
    m_pos = m_engine->position();
    m_dur = m_engine->duration();
    updateLyricTexts();
    m_lyric->setTime(m_pos);
    update();
}

void LyricsFloatWindow::onPlayingChanged(bool playing)
{
    m_playing = playing;
    updatePlayButton();
}

void LyricsFloatWindow::onPositionChanged(qint64 pos, qint64 dur)
{
    m_pos = pos;
    m_dur = dur;
    if (!isVisible())
        return;
    updateLyricTexts();
    m_lyric->setTime(pos); // 逐字进度
    update();              // 进度细条
}

void LyricsFloatWindow::onLyricsAvailable(const QString &songId)
{
    if (!m_hasSong || m_song.id != songId || !m_service)
        return;
    m_lyrics = m_service->lyricsFor(m_song);
    m_shownLine = -99;
    updateLyricTexts();
    m_lyric->setTime(m_pos);
    update();
}

void LyricsFloatWindow::showFloating()
{
    refreshTheme();
    syncFromEngine();

    QSettings st;
    QPoint pos = st.value(QStringLiteral("float/pos")).toPoint();
    bool ok = false;
    if (!pos.isNull()) {
        const QRect wanted(pos, size());
        for (QScreen *s : QGuiApplication::screens()) {
            if (s->availableGeometry().contains(wanted)) {
                ok = true;
                break;
            }
        }
    }
    if (!ok) {
        QScreen *scr = QGuiApplication::screenAt(QCursor::pos());
        if (!scr)
            scr = QGuiApplication::primaryScreen();
        if (scr) {
            const QRect a = scr->availableGeometry();
            pos = QPoint(a.right() - width() - 28, a.bottom() - height() - 28);
        } else {
            pos = QPoint(800, 500);
        }
    }
    move(pos);
    show();
    raise();
    update();
}

void LyricsFloatWindow::savePosition()
{
    QSettings st;
    st.setValue(QStringLiteral("float/pos"), pos());
}

void LyricsFloatWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemePalette &c = ThemeManager::inst().palette();

    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QColor bg = c.card;
    bg.setAlpha(246);
    p.setPen(QPen(c.border, 1.0));
    p.setBrush(bg);
    p.drawRoundedRect(r, 16, 16);

    // 底部播放进度细条
    const QRectF track(16, height() - 8.0, width() - 32, 3.0);
    p.setPen(Qt::NoPen);
    QColor tc = c.scroll;
    tc.setAlpha(110);
    p.setBrush(tc);
    p.drawRoundedRect(track, 1.5, 1.5);
    if (m_dur > 0) {
        const qreal ratio = qBound(0.0, double(m_pos) / double(m_dur), 1.0);
        QRectF fill = track;
        fill.setWidth(qMax(3.0, track.width() * ratio));
        p.setBrush(c.accent);
        p.drawRoundedRect(fill, 1.5, 1.5);
    }
}

void LyricsFloatWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void LyricsFloatWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        move(event->globalPosition().toPoint() - m_dragOffset);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void LyricsFloatWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging && event->button() == Qt::LeftButton) {
        m_dragging = false;
        savePosition();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void LyricsFloatWindow::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        emit backToMainRequested();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
