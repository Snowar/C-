#include "SongListView.h"

#include "Art.h"
#include "Icon.h"
#include "InputPrompt.h"
#include "Library.h"
#include "MediaImport.h"
#include "OnlineMusic.h"
#include "Theme.h"

#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEnterEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

namespace {

struct Columns {
    int titleX = 46;
    int titleW = 120;
    int albumX = 0;
    int albumW = 0;
    int durX = 0;
    int durW = 56;
};

Columns columnsFor(int width)
{
    Columns col;
    col.titleX = 46;
    col.titleW = qBound(96, int(width * 0.32), 280);
    col.albumX = col.titleX + col.titleW + 16;
    col.durX = width - 202; // 右侧预留：删除 / 爱心 / 播放三个悬停按钮
    col.durW = 56;
    col.albumW = col.durX - col.albumX - 8;
    if (col.albumW < 60)
        col.albumW = 0;
    return col;
}

} // namespace

// 列表表头（歌曲 / 专辑 / 时长）
class SongListHeader : public QWidget
{
public:
    explicit SongListHeader(SongListView *view)
        : QWidget(view)
        , m_view(view)
    {
        setFixedHeight(30);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const ThemePalette &c = ThemeManager::inst().palette();
        const Columns col = columnsFor(width());
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(c.muted);
        p.drawText(QRectF(col.titleX, 0, col.titleW, height()), Qt::AlignVCenter | Qt::AlignLeft,
                   QStringLiteral("歌曲 / 歌手"));
        if (col.albumW > 0)
            p.drawText(QRectF(col.albumX, 0, col.albumW, height()), Qt::AlignVCenter | Qt::AlignLeft,
                       m_view ? m_view->albumColumnTitle() : QStringLiteral("专辑"));
        p.drawText(QRectF(col.durX, 0, col.durW, height()), Qt::AlignVCenter | Qt::AlignRight,
                   QStringLiteral("时长"));
    }

private:
    SongListView *m_view = nullptr;
};

// 单行歌曲：全自绘，hover 显示播放按钮与爱心
class SongRow : public QWidget
{
    Q_OBJECT
public:
    SongRow(const Song &song, int index, bool favorite, bool current, bool playing,
            bool removable, const QString &albumOverride, bool hasAlbumOverride, QWidget *parent = nullptr)
        : QWidget(parent)
        , m_song(song)
        , m_index(index)
        , m_fav(favorite)
        , m_current(current)
        , m_playing(playing)
        , m_removable(removable)
        , m_albumOverride(albumOverride)
        , m_hasAlbumOverride(hasAlbumOverride)
    {
        setFixedHeight(56);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover, true);
        if (!m_song.coverUrl.isEmpty())
            OnlineMusic::inst().ensureCover(m_song.coverUrl);
        connect(&OnlineMusic::inst(), &OnlineMusic::coverReady, this, [this](const QString &u) {
            if (u == m_song.coverUrl)
                update();
        });
    }

    void setFavorite(bool fav)
    {
        if (m_fav != fav) {
            m_fav = fav;
            update();
        }
    }

    void setNowPlaying(bool current, bool playing)
    {
        if (m_current != current || m_playing != playing) {
            m_current = current;
            m_playing = playing;
            update();
        }
    }

signals:
    void playNow(int index);
    void favoriteClicked(const QString &songId);
    void removeClicked(const QString &songId);
    void downloadNow(int index);
    void menuRequested(int index, const QPoint &globalPos);

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QWidget::enterEvent(event);
        m_hover = true;
        update();
    }

    void leaveEvent(QEvent *event) override
    {
        QWidget::leaveEvent(event);
        m_hover = false;
        m_hoverHeart = false;
        m_hoverRemove = false;
        m_hoverDownload = false;
        unsetCursor();
        update();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const QPoint pos = event->position().toPoint();
        const bool h = heartRect().contains(pos);
        if (h != m_hoverHeart) {
            m_hoverHeart = h;
            update();
        }
        const bool r = m_removable && removeRect().contains(pos);
        if (r != m_hoverRemove) {
            m_hoverRemove = r;
            update();
        }
        const bool d = m_song.isOnline() && downloadRect().contains(pos);
        if (d != m_hoverDownload) {
            m_hoverDownload = d;
            update();
        }
        if (h || r || d || playRect().contains(pos))
            setCursor(Qt::PointingHandCursor);
        else
            unsetCursor();
        QWidget::mouseMoveEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            event->ignore();
            return;
        }
        const QPoint pos = event->position().toPoint();
        if (m_removable && removeRect().contains(pos)) {
            emit removeClicked(m_song.id);
            event->accept();
            return;
        }
        if (m_song.isOnline() && downloadRect().contains(pos)) {
            emit downloadNow(m_index);
            event->accept();
            return;
        }
        if (heartRect().contains(pos)) {
            emit favoriteClicked(m_song.id);
            event->accept();
            return;
        }
        if (playRect().contains(pos)) {
            emit playNow(m_index);
            event->accept();
            return;
        }
        event->ignore();
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            event->ignore();
            return;
        }
        const QPoint pos = event->position().toPoint();
        if ((m_removable && removeRect().contains(pos)) || heartRect().contains(pos)
            || playRect().contains(pos) || (m_song.isOnline() && downloadRect().contains(pos))) {
            event->accept();
            return;
        }
        emit playNow(m_index);
        event->accept();
    }

    // 右键菜单统一由 SongListView 构建（需要分类/删除等上下文）
    void contextMenuEvent(QContextMenuEvent *event) override
    {
        emit menuRequested(m_index, event->globalPos());
        event->accept();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const ThemePalette &c = ThemeManager::inst().palette();
        const qreal dpr = devicePixelRatioF();
        const int W = width();
        const int H = height();

        // 行背景
        const QRectF rr = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        if (m_current) {
            p.setPen(Qt::NoPen);
            p.setBrush(c.accentSoft);
            p.drawRoundedRect(rr, 8, 8);
        } else if (m_hover) {
            p.setPen(Qt::NoPen);
            p.setBrush(c.hover);
            p.drawRoundedRect(rr, 8, 8);
        }

        const Columns col = columnsFor(W);

        // 封面缩略图（在线歌曲有真实封面）或序号 / 播放状态
        const QRectF numRect(10, 0, 30, H);
        if (!m_song.coverUrl.isEmpty()) {
            const QRectF cr(8, (H - 30) / 2.0, 30, 30);
            QPixmap pm = OnlineMusic::inst().coverPixmap(m_song.coverUrl);
            if (pm.isNull()) {
                OnlineMusic::inst().ensureCover(m_song.coverUrl);
                Art::paintCover(&p, cr, 6, m_song.id);
            } else {
                p.save();
                QPainterPath cp;
                cp.addRoundedRect(cr, 6, 6);
                p.setClipPath(cp);
                p.setRenderHint(QPainter::SmoothPixmapTransform, true);
                p.drawPixmap(cr, pm, QRectF(0, 0, pm.width(), pm.height()));
                p.restore();
            }
            if (m_current) {
                // 当前播放歌曲：封面右下角画小主题色圆点提示
                p.setPen(Qt::NoPen);
                p.setBrush(c.accent);
                p.drawEllipse(QPointF(cr.right() - 4, cr.bottom() - 4), 4, 4);
            }
        } else if (m_current) {
            const QPixmap pm = Icon::pixmap(m_playing ? QStringLiteral("volume") : QStringLiteral("pause"), c.accent, 16, dpr);
            p.drawPixmap(QPointF(numRect.center().x() - 8, numRect.center().y() - 8), pm);
        } else if (m_hover) {
            const QPixmap pm = Icon::pixmap(QStringLiteral("play"), c.text, 15, dpr);
            p.drawPixmap(QPointF(numRect.center().x() - 7.5, numRect.center().y() - 7.5), pm);
        } else {
            QFont nf = font();
            nf.setPixelSize(12);
            p.setFont(nf);
            p.setPen(c.muted);
            p.drawText(numRect, Qt::AlignCenter, QString::number(m_index + 1));
        }

        // 标题 + 紧跟歌名的来源胶囊（QQ音乐 / 网易云）+ VIP 小角标
        QFont tf = font();
        tf.setPixelSize(14);
        tf.setBold(true);
        p.setFont(tf);
        const bool onlineSong = m_song.isOnline();
        const QString srcLabel = m_song.isQqOnline() ? QStringLiteral("QQ音乐") : QStringLiteral("网易云");
        QFont bf = font();
        bf.setPixelSize(10);
        bf.setBold(true);
        const QFontMetrics bfm(bf);
        const int srcW = onlineSong ? (bfm.horizontalAdvance(srcLabel) + 14) : 0;
        const int vipW = (onlineSong && m_song.platformVip)
                             ? (bfm.horizontalAdvance(QStringLiteral("VIP")) + 12) : 0;
        int badgeAreaW = 0;
        if (srcW > 0)
            badgeAreaW += srcW + 6;
        if (vipW > 0)
            badgeAreaW += vipW + 5;
        const int titleMaxW = qMax(40, col.titleW - badgeAreaW);
        const QString elidedTitle = Util::elide(m_song.title, tf, titleMaxW);
        p.setFont(tf);
        p.setPen(m_current ? c.accent : c.text);
        p.drawText(QRectF(col.titleX, 8, titleMaxW, 22), Qt::AlignVCenter | Qt::AlignLeft, elidedTitle);

        qreal bx = col.titleX + QFontMetrics(tf).horizontalAdvance(elidedTitle) + 6;
        auto drawPill = [&](const QString &text, int pw, const QColor &fg, const QColor &bg) {
            p.setPen(Qt::NoPen);
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(bx, 11, pw, 18), 9, 9);
            p.setFont(bf);
            p.setPen(fg);
            p.drawText(QRectF(bx, 11, pw, 18), Qt::AlignCenter, text);
            bx += pw + 5;
        };
        if (onlineSong) {
            const QColor fg = m_song.isQqOnline()
                                  ? (c.dark ? QColor(0x4a, 0xd9, 0x95) : QColor(0x12, 0x8c, 0x55))
                                  : (c.dark ? QColor(0xff, 0x80, 0x8a) : QColor(0xd8, 0x2c, 0x3a));
            drawPill(srcLabel, srcW, fg, QColor(fg.red(), fg.green(), fg.blue(), 30));
        }
        if (vipW > 0) {
            const QColor vfg = c.dark ? QColor(0xf5, 0xc2, 0x4c) : QColor(0xa8, 0x64, 0x00);
            drawPill(QStringLiteral("VIP"), vipW, vfg, QColor(0xe6, 0xa2, 0x3c, 44));
        }

        // 歌手
        QFont sf = font();
        sf.setPixelSize(12);
        p.setFont(sf);
        p.setPen(c.subText);
        const QString artist = m_song.artist.isEmpty() ? QStringLiteral("未知歌手") : m_song.artist;
        p.drawText(QRectF(col.titleX, 29, col.titleW, 18), Qt::AlignVCenter | Qt::AlignLeft,
                   Util::elide(artist, sf, col.titleW));

        // 专辑（收藏页可覆盖为“收藏分类”列）
        if (col.albumW > 0) {
            QString album;
            if (m_hasAlbumOverride) {
                album = m_albumOverride.isEmpty() ? QStringLiteral("—") : m_albumOverride;
            } else {
                album = m_song.album;
                if (m_song.source == QLatin1String("online")) {
                    const QString tag = m_song.isQqOnline() ? QStringLiteral("QQ音乐") : QStringLiteral("网易云");
                    album = album.isEmpty() ? tag : album + QStringLiteral(" · ") + tag;
                }
                else if (album.isEmpty())
                    album = QStringLiteral("—");
            }
            p.setPen(c.subText);
            p.drawText(QRectF(col.albumX, 0, col.albumW, H), Qt::AlignVCenter | Qt::AlignLeft,
                       Util::elide(album, sf, col.albumW));
        }

        // 时长
        p.setPen(c.subText);
        p.drawText(QRectF(col.durX, 0, col.durW, H), Qt::AlignVCenter | Qt::AlignRight,
                   Util::formatTime(m_song.durationMs));

        // 爱心
        const QRect hr = heartRect();
        if (m_hoverHeart) {
            p.setPen(Qt::NoPen);
            p.setBrush(c.hover);
            p.drawEllipse(QRectF(hr).adjusted(1, 1, -1, -1));
        }
        if (m_fav || m_hover) {
            const QColor hc = m_fav ? c.danger : c.subText;
            const QPixmap pm = Icon::pixmap(m_fav ? QStringLiteral("heart-filled") : QStringLiteral("heart"), hc, 17, dpr);
            p.drawPixmap(QPointF(hr.center().x() - 8.5, hr.center().y() - 8.5), pm);
        }

        // 删除（本地/演示曲）或 下载（在线歌曲）：两者槽位不冲突，悬停显示
        if (m_removable) {
            const QRect tr = removeRect();
            if (m_hoverRemove) {
                p.setPen(Qt::NoPen);
                p.setBrush(c.hover);
                p.drawEllipse(QRectF(tr).adjusted(1, 1, -1, -1));
            }
            const QPixmap pm = Icon::pixmap(QStringLiteral("trash"),
                                            m_hoverRemove ? c.danger : c.subText, 16, dpr);
            p.drawPixmap(QPointF(tr.center().x() - 8, tr.center().y() - 8), pm);
        } else if (m_song.isOnline() && (m_hover || m_downloading)) {
            const QRect dr = downloadRect();
            if (m_hoverDownload) {
                p.setPen(Qt::NoPen);
                p.setBrush(c.hover);
                p.drawEllipse(QRectF(dr).adjusted(1, 1, -1, -1));
            }
            const QPixmap pm = Icon::pixmap(QStringLiteral("download"),
                                            m_hoverDownload ? c.accent : c.subText, 16, dpr);
            p.drawPixmap(QPointF(dr.center().x() - 8, dr.center().y() - 8), pm);
        }

        // 悬停出现播放按钮
        if (m_hover) {
            const QRect pr = playRect();
            p.setPen(Qt::NoPen);
            p.setBrush(c.accentSoft);
            p.drawEllipse(QRectF(pr));
            const QPixmap pm = Icon::pixmap(QStringLiteral("play"), c.accent, 15, dpr);
            p.drawPixmap(QPointF(pr.center().x() - 7.5, pr.center().y() - 7.5), pm);
        }
    }

private:
    QRect removeRect() const { return QRect(width() - 145, height() / 2 - 17, 34, 34); }
    QRect downloadRect() const { return removeRect(); } // 在线歌曲无删除按钮，复用该槽位显示下载
    QRect heartRect() const { return QRect(width() - 99, height() / 2 - 17, 34, 34); }
    QRect playRect() const { return QRect(width() - 53, height() / 2 - 15, 30, 30); }

    Song m_song;
    int m_index = 0;
    bool m_fav = false;
    bool m_current = false;
    bool m_playing = false;
    bool m_hover = false;
    bool m_hoverHeart = false;
    bool m_hoverRemove = false;
    bool m_hoverDownload = false;
    bool m_downloading = false;
    bool m_removable = false;
    QString m_albumOverride;
    bool m_hasAlbumOverride = false;
};

SongListView::SongListView(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(2);

    m_header = new SongListHeader(this);
    root->addWidget(m_header);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    m_container = new QWidget;
    m_container->setObjectName(QStringLiteral("SongListContainer"));
    m_rowsLayout = new QVBoxLayout(m_container);
    m_rowsLayout->setContentsMargins(0, 0, 6, 8);
    m_rowsLayout->setSpacing(2);
    m_rowsLayout->addStretch(1);
    m_scroll->setWidget(m_container);
    root->addWidget(m_scroll, 1);

    // 空状态
    m_emptyWidget = new QWidget(this);
    auto *ev = new QVBoxLayout(m_emptyWidget);
    ev->setContentsMargins(0, 30, 0, 30);
    ev->setSpacing(12);
    ev->addStretch(1);
    auto *iconLabel = new QLabel(m_emptyWidget);
    iconLabel->setObjectName(QStringLiteral("EmptyStateIcon"));
    iconLabel->setAlignment(Qt::AlignHCenter);
    ev->addWidget(iconLabel);
    m_emptyLabel = new QLabel(m_emptyWidget);
    m_emptyLabel->setAlignment(Qt::AlignHCenter);
    m_emptyLabel->setProperty("role", "sub");
    m_emptyLabel->setWordWrap(true);
    ev->addWidget(m_emptyLabel);
    ev->addStretch(1);
    m_emptyWidget->hide();
    root->addWidget(m_emptyWidget, 1);
}

void SongListView::setSongs(const QList<Song> &songs, const QSet<QString> &favoriteIds, const QString &emptyText)
{
    m_songs = songs;
    m_favoriteIds = favoriteIds;
    m_emptyText = emptyText;
    rebuildRows();
}

void SongListView::rebuildRows()
{
    // 清空旧行（先 hide 再 deleteLater，避免在行自身信号回调中立即销毁）
    while (QLayoutItem *it = m_rowsLayout->takeAt(0)) {
        if (QWidget *w = it->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete it;
    }
    m_rows.clear();

    for (int i = 0; i < m_songs.size(); ++i) {
        const Song &s = m_songs.at(i);
        const bool removable = m_deletable
                               && (s.source == QLatin1String("local") || s.source == QLatin1String("demo"));
        const QString albumOverride = m_albumOverrideEnabled
                                          ? m_albumOverride.value(s.id, QStringLiteral("未分类"))
                                          : QString();
        auto *row = new SongRow(s, i, m_favoriteIds.contains(s.id), s.id == m_nowId, m_nowPlaying,
                                removable, albumOverride, m_albumOverrideEnabled, m_container);
        connect(row, &SongRow::playNow, this, &SongListView::playRequested);
        connect(row, &SongRow::downloadNow, this, [this](int idx) {
            if (idx >= 0 && idx < m_songs.size())
                emit downloadRequested(m_songs.at(idx));
        });
        connect(row, &SongRow::favoriteClicked, this, &SongListView::favoriteToggled);
        connect(row, &SongRow::removeClicked, this, &SongListView::removeRequested);
        connect(row, &SongRow::menuRequested, this, &SongListView::showSongMenu);
        m_rowsLayout->addWidget(row);
        m_rows.append(row);
    }
    m_rowsLayout->addStretch(1);

    const bool empty = m_songs.isEmpty();
    m_header->setVisible(!empty);
    m_scroll->setVisible(!empty);
    m_emptyWidget->setVisible(empty);
    if (empty) {
        m_emptyLabel->setText(m_emptyText);
        if (auto *iconLabel = m_emptyWidget->findChild<QLabel *>(QStringLiteral("EmptyStateIcon"))) {
            iconLabel->setPixmap(Icon::pixmap(QStringLiteral("note"), ThemeManager::inst().palette().muted, 40, 2.0));
        }
    }
}

void SongListView::setFavoriteIds(const QSet<QString> &favoriteIds)
{
    m_favoriteIds = favoriteIds;
    for (int i = 0; i < m_rows.size() && i < m_songs.size(); ++i)
        m_rows.at(i)->setFavorite(m_favoriteIds.contains(m_songs.at(i).id));
}

void SongListView::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    for (int i = 0; i < m_rows.size() && i < m_songs.size(); ++i)
        m_rows.at(i)->setNowPlaying(m_songs.at(i).id == songId, playing);
}

void SongListView::clearNowPlaying()
{
    setNowPlaying(QString(), false);
}

void SongListView::setDeletable(bool deletable)
{
    if (m_deletable == deletable)
        return;
    m_deletable = deletable;
    rebuildRows();
}

void SongListView::setAlbumColumnTitle(const QString &title)
{
    m_albumTitle = title;
    if (m_header)
        m_header->update();
}

void SongListView::setAlbumOverride(bool enabled, const QHash<QString, QString> &textBySongId)
{
    m_albumOverrideEnabled = enabled;
    m_albumOverride = textBySongId;
}

void SongListView::setLibrary(Library *lib)
{
    m_lib = lib;
}

void SongListView::scrollToTop()
{
    if (m_scroll && m_scroll->verticalScrollBar())
        m_scroll->verticalScrollBar()->setValue(0);
}

namespace {

// 把归属 id 集合（0=未分类）按稳定顺序拼成可读名称串
QString formatCategoryIds(const QSet<int> &ids, const QList<FavoriteCategory> &cats)
{
    if (ids.isEmpty())
        return QStringLiteral("未收藏");
    QHash<int, QString> names;
    for (const FavoriteCategory &c : cats)
        names.insert(c.id, c.name);
    QList<int> sorted = ids.values();
    std::sort(sorted.begin(), sorted.end());
    QStringList parts;
    for (int id : sorted) {
        if (id == 0)
            parts << QStringLiteral("未分类");
        else if (names.contains(id))
            parts << names.value(id);
    }
    return parts.isEmpty() ? QStringLiteral("未分类") : parts.join(QStringLiteral("、"));
}

} // namespace

void SongListView::showSongMenu(int index, const QPoint &globalPos)
{
    if (index < 0 || index >= m_songs.size())
        return;
    // 必须值拷贝：菜单内的收藏/分类操作会同步发出 favoritesChanged 刷新本列表，
    // 使 m_songs 重新分配；若按引用持有元素会在此处变成悬空引用。
    const Song song = m_songs.at(index);
    QMenu menu(this);

    QAction *reveal = menu.addAction(QStringLiteral("打开歌曲所在文件夹"));
    reveal->setEnabled(!song.filePath.isEmpty());

    QAction *download = nullptr;
    if (song.isOnline()) {
        download = menu.addAction(song.platformVip
                                      ? QStringLiteral("下载歌曲（会员曲，可能无法下载）")
                                      : QStringLiteral("下载歌曲到本地曲库"));
    }

    QAction *remove = nullptr;
    if (m_deletable && (song.source == QLatin1String("local") || song.source == QLatin1String("demo"))) {
        menu.addSeparator();
        remove = menu.addAction(song.source == QLatin1String("demo")
                                    ? QStringLiteral("删除内置演示曲…")
                                    : QStringLiteral("删除本地歌曲…"));
    }

    // 「收藏并移入分类」入口：所有设置了曲库的列表页（本地下载/推荐单曲/收藏/音乐馆/搜索/历史）通用
    QMenu *catMenu = nullptr;
    QHash<QAction *, int> catActions;
    QAction *unCatAct = nullptr;
    QAction *newCatAct = nullptr;
    QAction *multiAct = nullptr;
    if (m_lib) {
        menu.addSeparator();
        catMenu = menu.addMenu(QStringLiteral("收藏并移入分类"));

        const QList<FavoriteCategory> cats = m_lib->favoriteCategories();
        const QSet<int> curIds = m_lib->favoriteCategoriesOf(song.id);
        const bool wasFav = m_lib->isFavorite(song.id);

        QAction *curInfo = catMenu->addAction(
            QStringLiteral("当前：%1").arg(wasFav ? formatCategoryIds(curIds, cats)
                                                  : QStringLiteral("未收藏")));
        curInfo->setEnabled(false);
        catMenu->addSeparator();

        // 自定义分类：直接点选即完成收藏与归类（重复点已归属分类只提示，不重复插入）
        for (const FavoriteCategory &c : cats) {
            const QString text = curIds.contains(c.id)
                                     ? QStringLiteral("✓ ") + c.name
                                     : c.name;
            QAction *a = catMenu->addAction(text);
            a->setToolTip(QStringLiteral("将《%1》加入分类「%2」").arg(song.title, c.name));
            catActions.insert(a, c.id);
        }
        if (cats.isEmpty()) {
            QAction *hint = catMenu->addAction(QStringLiteral("（暂无自定义分类，可在下方新建）"));
            hint->setEnabled(false);
        }

        catMenu->addSeparator();
        unCatAct = catMenu->addAction(
            curIds.contains(0) ? QStringLiteral("✓ 未分类（默认分组）")
                               : QStringLiteral("移回未分类（默认分组）"));
        newCatAct = catMenu->addAction(QStringLiteral("＋ 新建分类并移入…"));
        multiAct = catMenu->addAction(QStringLiteral("多选编辑分类归属…"));
    }

    QAction *chosen = menu.exec(globalPos);
    if (!chosen)
        return;
    if (chosen == reveal) {
        MediaImport::revealInFolder(song.filePath);
        return;
    }
    if (download && chosen == download) {
        emit downloadRequested(song);
        return;
    }
    if (remove && chosen == remove) {
        emit removeRequested(song.id);
        return;
    }
    if (!m_lib)
        return;

    if (catActions.contains(chosen)) {
        const int cid = catActions.value(chosen);
        const QString cname = m_lib->favoriteCategoryName(cid);
        const bool wasFav = m_lib->isFavorite(song.id);
        const QSet<int> before = m_lib->favoriteCategoriesOf(song.id);
        bool already = false;
        if (m_lib->assignFavoriteCategory(song.id, cid, &already)) {
            if (already) {
                emit toast(QStringLiteral("《%1》已在分类「%2」中，无需重复归类").arg(song.title, cname));
            } else if (!wasFav) {
                emit toast(QStringLiteral("已收藏《%1》并移入分类「%2」").arg(song.title, cname));
            } else if (before == QSet<int>{0}) {
                emit toast(QStringLiteral("已将《%1》移入分类「%2」").arg(song.title, cname));
            } else {
                emit toast(QStringLiteral("已将《%1》也归入「%2」（现属多个分类）").arg(song.title, cname));
            }
        } else {
            emit toast(QStringLiteral("归类失败：分类可能已被删除"));
        }
        return;
    }
    if (unCatAct && chosen == unCatAct) {
        const QSet<int> before = m_lib->favoriteCategoriesOf(song.id);
        if (m_lib->assignFavoriteCategory(song.id, 0)) {
            if (before == QSet<int>{0})
                emit toast(QStringLiteral("《%1》本来就在未分类中").arg(song.title));
            else
                emit toast(QStringLiteral("已将《%1》归入未分类（移出自定义分类）").arg(song.title));
        }
        return;
    }
    if (newCatAct && chosen == newCatAct) {
        const bool wasFavBefore = m_lib->isFavorite(song.id);
        const int id = promptNewCategory();
        if (id > 0) {
            if (m_lib->assignFavoriteCategory(song.id, id)) {
                emit toast(wasFavBefore
                               ? QStringLiteral("已将《%1》归入新分类「%2」").arg(song.title, m_lib->favoriteCategoryName(id))
                               : QStringLiteral("已收藏《%1》并移入新分类「%2」").arg(song.title, m_lib->favoriteCategoryName(id)));
            }
        }
        return;
    }
    if (multiAct && chosen == multiAct) {
        showCategoryPickerDialog(song);
        return;
    }
}

int SongListView::promptNewCategory()
{
    if (!m_lib)
        return 0;
    QString name;
    if (!UiPrompt::text(this, QStringLiteral("新建收藏分类"),
                        QStringLiteral("给分类起个名字（最多 24 个字符）："), name))
        return 0;
    QString err;
    const int id = m_lib->addFavoriteCategory(name, &err);
    if (id <= 0) {
        QMessageBox::warning(this, QStringLiteral("无法创建分类"), err);
        return 0;
    }
    return id;
}

void SongListView::showCategoryPickerDialog(const Song &song)
{
    if (!m_lib)
        return;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("编辑收藏分类归属"));
    dlg.setMinimumWidth(380);
    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(10);

    auto *tip = new QLabel(
        QStringLiteral("勾选《%1》所属的分类（可多选）；\n若取消全部分类（含未分类），确定后将自动取消收藏。")
            .arg(song.title), &dlg);
    tip->setWordWrap(true);
    tip->setProperty("role", "sub");
    lay->addWidget(tip);

    auto *list = new QListWidget(&dlg);
    list->setObjectName(QStringLiteral("CategoryPickList"));
    list->setMinimumHeight(180);
    lay->addWidget(list, 1);

    QMap<QListWidgetItem *, int> itemIds;

    const QSet<int> curIds = m_lib->favoriteCategoriesOf(song.id);
    auto addItem = [&](int cid, const QString &text) {
        auto *it = new QListWidgetItem(text, list);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(curIds.contains(cid) ? Qt::Checked : Qt::Unchecked);
        itemIds.insert(it, cid);
    };
    addItem(Library::UncategorizedCategoryId, QStringLiteral("未分类（默认收藏分组）"));
    const QList<FavoriteCategory> cats = m_lib->favoriteCategories();
    for (const FavoriteCategory &c : cats)
        addItem(c.id, c.name);

    auto *btnRow = new QHBoxLayout;
    auto *newBtn = new QPushButton(QStringLiteral("＋ 新建分类"), &dlg);
    newBtn->setObjectName(QStringLiteral("GhostButton"));
    newBtn->setCursor(Qt::PointingHandCursor);
    btnRow->addWidget(newBtn);
    btnRow->addStretch(1);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    box->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    box->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("PillButton"));
    box->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("GhostButton"));
    btnRow->addWidget(box);
    lay->addLayout(btnRow);

    QObject::connect(newBtn, &QPushButton::clicked, &dlg, [this, list, &itemIds]() {
        const int id = promptNewCategory();
        if (id <= 0)
            return;
        auto *it = new QListWidgetItem(m_lib->favoriteCategoryName(id), list);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(Qt::Checked);
        itemIds.insert(it, id);
        list->setCurrentItem(it);
    });
    QObject::connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted)
        return;

    QSet<int> checked;
    for (auto it = itemIds.begin(); it != itemIds.end(); ++it) {
        if (it.key()->checkState() == Qt::Checked)
            checked.insert(it.value());
    }
    const bool wasFav = m_lib->isFavorite(song.id);
    if (m_lib->setFavoriteCategories(song.id, checked)) {
        if (checked.isEmpty())
            emit toast(QStringLiteral("《%1》不属于任何分类，已取消收藏").arg(song.title));
        else if (!wasFav)
            emit toast(QStringLiteral("已收藏《%1》并归入 %2 个分类").arg(song.title).arg(checked.size()));
        else
            emit toast(QStringLiteral("已更新《%1》的收藏分类（共 %2 个）").arg(song.title).arg(checked.size()));
    }
}

#include "SongListView.moc"
