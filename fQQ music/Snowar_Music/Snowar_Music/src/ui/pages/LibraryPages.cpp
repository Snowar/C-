#include "LibraryPages.h"

#include "Library.h"
#include "MediaDecoder.h"
#include "MediaImport.h"
#include "InputPrompt.h"
#include "SongListView.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

CollectionPage::CollectionPage(Kind kind, Library *lib, QWidget *parent)
    : QWidget(parent)
    , m_kind(kind)
    , m_lib(lib)
{
    switch (m_kind) {
    case Kind::Local:
        m_subBase = QStringLiteral("歌曲归档到「歌曲文件夹」，直接拖进去也会自动入库");
        m_contextLabel = QStringLiteral("本地音乐");
        break;
    case Kind::Favorites:
        m_subBase = QStringLiteral("自定义分类整理收藏 · 一首歌可属于多个分类");
        m_contextLabel = QStringLiteral("我的收藏");
        break;
    case Kind::History:
        m_subBase = QStringLiteral("最近听过的歌曲，按时间从新到旧排列");
        m_contextLabel = QStringLiteral("播放记录");
        break;
    }

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 20, 28, 14);
    root->setSpacing(10);

    auto *headRow = new QHBoxLayout;
    headRow->setSpacing(10);

    auto *headCol = new QVBoxLayout;
    headCol->setSpacing(4);
    auto *title = new QLabel(this);
    title->setProperty("role", "pageTitle");
    m_sub = new QLabel(m_subBase, this);
    m_sub->setProperty("role", "pageSub");
    headCol->addWidget(title);
    headCol->addWidget(m_sub);
    headRow->addLayout(headCol);
    headRow->addStretch(1);

    // 次级操作（左）+ 主操作（右）
    if (m_kind == Kind::Local) {
        m_secondary = new QPushButton(QStringLiteral("＋ 导入本地音乐"), this);
        m_secondary->setObjectName(QStringLiteral("GhostButton"));
        connect(m_secondary, &QPushButton::clicked, this, &CollectionPage::importLocalFiles);

        m_scanBtn = new QPushButton(QStringLiteral("扫描音乐目录"), this);
        m_scanBtn->setObjectName(QStringLiteral("GhostButton"));
        m_scanBtn->setToolTip(QStringLiteral("扫描音乐目录（%1）导入新增，并核对歌曲文件夹（新增/改名/移动/移出）")
                                  .arg(QDir::toNativeSeparators(MediaImport::musicDirectory())));
        connect(m_scanBtn, &QPushButton::clicked, this, &CollectionPage::scanMusicFolder);

        m_folderBtn = new QPushButton(QStringLiteral("歌曲文件夹"), this);
        m_folderBtn->setObjectName(QStringLiteral("GhostButton"));
        m_folderBtn->setToolTip(QStringLiteral("歌曲都在这里：%1\n可直接把音频/歌词拖进此文件夹：应用运行时新增文件约 1 秒自动入库；\n改名、移入子文件夹或移出，会在切回应用窗口时同步")
                                    .arg(QDir::toNativeSeparators(MediaImport::libraryDirectory())));
        connect(m_folderBtn, &QPushButton::clicked, this, []() { MediaImport::openLibraryFolder(); });
    } else if (m_kind == Kind::History) {
        m_secondary = new QPushButton(QStringLiteral("清空记录"), this);
        m_secondary->setObjectName(QStringLiteral("DangerButton"));
        connect(m_secondary, &QPushButton::clicked, this, &CollectionPage::clearHistoryWithConfirm);
    }
    if (m_secondary) {
        m_secondary->setCursor(Qt::PointingHandCursor);
        m_secondary->setFocusPolicy(Qt::NoFocus);
        headRow->addWidget(m_secondary, 0, Qt::AlignBottom);
    }
    if (m_scanBtn) {
        m_scanBtn->setCursor(Qt::PointingHandCursor);
        m_scanBtn->setFocusPolicy(Qt::NoFocus);
        headRow->addWidget(m_scanBtn, 0, Qt::AlignBottom);
    }
    if (m_folderBtn) {
        m_folderBtn->setCursor(Qt::PointingHandCursor);
        m_folderBtn->setFocusPolicy(Qt::NoFocus);
        headRow->addWidget(m_folderBtn, 0, Qt::AlignBottom);
    }

    m_primary = new QPushButton(QStringLiteral("播放全部"), this);
    m_primary->setObjectName(QStringLiteral("PillButton"));
    m_primary->setCursor(Qt::PointingHandCursor);
    m_primary->setFocusPolicy(Qt::NoFocus);
    connect(m_primary, &QPushButton::clicked, this, [this]() {
        if (!m_list->songs().isEmpty())
            emit playListRequested(m_list->songs(), 0, m_contextLabel);
    });
    headRow->addWidget(m_primary, 0, Qt::AlignBottom);
    root->addLayout(headRow);

    // 我的收藏：自定义分类筛选条（横向滚动；右侧“＋ 新建分类”；右键分类可重命名/删除）
    if (m_kind == Kind::Favorites) {
        m_categoryScroll = new QScrollArea(this);
        m_categoryScroll->setObjectName(QStringLiteral("CategoryScroll"));
        m_categoryScroll->setFrameShape(QFrame::NoFrame);
        m_categoryScroll->setWidgetResizable(true);
        m_categoryScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        m_categoryScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_categoryScroll->setFixedHeight(52);
        m_categoryBar = new QWidget(m_categoryScroll);
        m_categoryBar->setObjectName(QStringLiteral("CategoryBar"));
        m_categoryLayout = new QHBoxLayout(m_categoryBar);
        m_categoryLayout->setContentsMargins(0, 4, 0, 4);
        m_categoryLayout->setSpacing(8);
        m_categoryScroll->setWidget(m_categoryBar);
        root->addWidget(m_categoryScroll);
    }

    m_list = new SongListView(this);
    m_list->setDeletable(true); // 导入的本地歌曲行显示删除按钮，支持右键删除
    root->addWidget(m_list, 1);

    connect(m_list, &SongListView::removeRequested, this, &CollectionPage::removeSongById);

    if (m_kind == Kind::Favorites) {
        m_list->setAlbumColumnTitle(QStringLiteral("分类"));
        m_list->setLibrary(m_lib);
    }

    connect(m_list, &SongListView::playRequested, this, [this](int index) {
        if (index < 0 || index >= m_list->songs().size())
            return;
        emit playListRequested(m_list->songs(), index, m_contextLabel);
    });
    connect(m_list, &SongListView::favoriteToggled, this, [this](const QString &songId) {
        m_lib->toggleFavorite(songId);
    });

    switch (m_kind) {
    case Kind::Local:
        title->setText(QStringLiteral("本地下载"));
        break;
    case Kind::Favorites:
        title->setText(QStringLiteral("我的收藏"));
        break;
    case Kind::History:
        title->setText(QStringLiteral("播放记录"));
        break;
    }

    refresh();
}

void CollectionPage::refresh()
{
    QList<Song> songs;
    QString emptyText;

    switch (m_kind) {
    case Kind::Local:
        songs = m_lib->localSongs();
        emptyText = QStringLiteral("还没有本地音乐：点右上角「导入本地音乐」/「扫描音乐目录」，或把音频文件、文件夹直接拖进窗口，或直接拖进「歌曲文件夹」（应用运行时约 1 秒自动入库）");
        break;
    case Kind::Favorites:
        if (m_categoryFilter > 0 && m_lib->favoriteCategoryName(m_categoryFilter).isEmpty())
            m_categoryFilter = -1; // 分类被删后回到“全部”
        songs = m_lib->favoriteSongs(m_categoryFilter);
        refreshCategoryBar(); // 重建筛选芯片 + 配置列表右键分类菜单 / “分类”列
        if (m_categoryFilter < 0)
            emptyText = QStringLiteral("还没有收藏歌曲，在列表里点亮爱心即可收藏");
        else if (m_categoryFilter == 0)
            emptyText = QStringLiteral("没有未分类的收藏歌曲：点普通爱心收藏的歌默认在这里");
        else
            emptyText = QStringLiteral("这个分类里还没有歌曲：任意歌曲右键 →「收藏并移入分类」即可加入");
        break;
    case Kind::History:
        songs = m_lib->historySongs();
        emptyText = QStringLiteral("暂无播放记录，去推荐页听一首歌吧");
        break;
    }

    if (m_kind == Kind::Favorites) {
        if (m_categoryFilter < 0)
            m_sub->setText(QStringLiteral("%1 · 共 %2 首").arg(m_subBase).arg(songs.size()));
        else if (m_categoryFilter == 0)
            m_sub->setText(QStringLiteral("收藏分类：未分类 · 共 %1 首").arg(songs.size()));
        else
            m_sub->setText(QStringLiteral("收藏分类「%1」· 共 %2 首")
                               .arg(m_lib->favoriteCategoryName(m_categoryFilter))
                               .arg(songs.size()));
    } else {
        m_sub->setText(QStringLiteral("%1 · 共 %2 首").arg(m_subBase).arg(songs.size()));
    }
    m_list->setSongs(songs, m_lib->favoriteIds(), emptyText);
    m_list->setNowPlaying(m_nowId, m_nowPlaying);

    m_primary->setEnabled(!songs.isEmpty());
    if (m_secondary && m_kind == Kind::History)
        m_secondary->setEnabled(!songs.isEmpty());
}

void CollectionPage::setNowPlaying(const QString &songId, bool playing)
{
    m_nowId = songId;
    m_nowPlaying = playing;
    m_list->setNowPlaying(songId, playing);
}

void CollectionPage::importLocalFiles()
{
    const QString startDir = MediaImport::musicDirectory();
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("导入本地音乐（WAV / MP3 / FLAC / M4A / AAC / NCM）"), startDir,
        MediaDecoder::fileDialogFilter());
    if (files.isEmpty())
        return;

    const MediaImport::Result res = MediaImport::importFiles(m_lib, files, false);
    if (!res.errors.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("部分文件未导入"),
                             QStringLiteral("以下文件无法导入：\n\n") + res.errors.join(QLatin1Char('\n')));
    }
    if (res.imported > 0)
        emit toast(QStringLiteral("已导入 %1 首本地音乐").arg(res.imported));
}

void CollectionPage::scanMusicFolder()
{
    // 1) 从系统「音乐」目录（网易云下载目录）导入新增并归档进 library；
    // 2) 完整同步歌曲文件夹：拖入的新歌、改名/移动（内容指纹）、移出/删除（1A）
    const MediaImport::Result res = MediaImport::scanMusicLocation(m_lib);
    const MediaImport::SyncResult sync = MediaImport::syncLibraryFolder(m_lib);

    for (const QString &id : sync.removedIds)
        emit songRemoved(id);
    for (const auto &p : sync.renamedPaths)
        emit songPathChanged(p.first, p.second);

    const int added = res.imported + sync.added;
    const int failed = res.failed + sync.failed;

    QStringList parts;
    if (added > 0)
        parts << QStringLiteral("新增 %1 首").arg(added);
    if (sync.renamed > 0)
        parts << QStringLiteral("更新 %1 首（改名/移动）").arg(sync.renamed);
    if (sync.removed > 0)
        parts << QStringLiteral("移除 %1 首").arg(sync.removed);

    if (parts.isEmpty()) {
        if (failed > 0)
            emit toast(QStringLiteral("有 %1 个音频无法导入").arg(failed));
        else
            emit toast(QStringLiteral("没有发现新歌"));
        return;
    }
    QString msg = QStringLiteral("扫描完成：") + parts.join(QStringLiteral("、"));
    if (failed > 0)
        msg += QStringLiteral("，%1 个文件无法导入").arg(failed);
    emit toast(msg);
}

void CollectionPage::removeSongById(const QString &songId)
{
    const Song s = m_lib->song(songId);
    if (s.id.isEmpty())
        return;
    const QString title = s.title.isEmpty() ? QStringLiteral("这首歌曲") : QStringLiteral("《%1》").arg(s.title);
    const bool isDemo = s.source == QLatin1String("demo");
    const QString text = isDemo
        ? QStringLiteral("确定删除内置演示曲%1吗？\n\n将从曲库移除，并删除程序生成的演示音频与歌词文件，\n之后启动时不会再自动生成。").arg(title)
        : QStringLiteral("确定删除%1吗？\n\n将从曲库移除，并删除歌曲文件夹里归档的音频与歌词副本；\n你原来的下载文件不受影响。").arg(title);

    QMessageBox box(QMessageBox::Question,
                    isDemo ? QStringLiteral("删除内置演示曲") : QStringLiteral("删除本地歌曲"),
                    text, QMessageBox::NoButton, this);
    QPushButton *delBtn = box.addButton(QStringLiteral("删除"), QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(cancelBtn);
    box.exec();
    if (box.clickedButton() != delBtn)
        return;

    if (MediaImport::removeLocalSong(m_lib, songId)) {
        emit songRemoved(songId); // 主窗口据此把歌曲从播放队列移除 / 停止当前播放
        emit toast(QStringLiteral("已删除%1").arg(title));
    }
}

void CollectionPage::clearHistoryWithConfirm()
{
    const auto ret = QMessageBox::question(this, QStringLiteral("清空播放记录"),
                                           QStringLiteral("确定要清空全部播放记录吗？此操作不可恢复。"),
                                           QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret == QMessageBox::Yes)
        m_lib->clearHistory();
}

// ---------------------------- 收藏分类（我的收藏页） ----------------------------

void CollectionPage::refreshCategoryBar()
{
    if (m_kind != Kind::Favorites || !m_categoryLayout || !m_categoryBar || !m_list)
        return;

    // 重建前清空旧芯片（先 hide 再 deleteLater，避免在芯片自身点击回调里销毁发送者）
    while (QLayoutItem *it = m_categoryLayout->takeAt(0)) {
        if (QWidget *w = it->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete it;
    }

    const QList<FavoriteCategory> cats = m_lib->favoriteCategories();
    if (m_categoryFilter > 0) {
        bool exists = false;
        for (const FavoriteCategory &c : cats) {
            if (c.id == m_categoryFilter) {
                exists = true;
                break;
            }
        }
        if (!exists)
            m_categoryFilter = -1; // 当前分类被删：回到“全部”
    }

    auto makeChip = [this](const QString &text, bool checkable, bool checked, const QString &objName) {
        auto *b = new QPushButton(text, m_categoryBar);
        b->setObjectName(objName);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCheckable(checkable);
        b->setMinimumHeight(34);
        if (checkable)
            b->setChecked(checked);
        return b;
    };

    const QList<Song> allFav = m_lib->favoriteSongs();

    QPushButton *allBtn = makeChip(QStringLiteral("全部 (%1)").arg(allFav.size()), true,
                                   m_categoryFilter < 0, QStringLiteral("CategoryChip"));
    connect(allBtn, &QPushButton::clicked, this, [this]() {
        if (m_categoryFilter != -1) {
            m_categoryFilter = -1;
            refresh();
        }
    });
    m_categoryLayout->addWidget(allBtn);

    QPushButton *unBtn = makeChip(QStringLiteral("未分类 (%1)").arg(m_lib->unassignedFavoriteCount()),
                                  true, m_categoryFilter == 0, QStringLiteral("CategoryChip"));
    connect(unBtn, &QPushButton::clicked, this, [this]() {
        if (m_categoryFilter != 0) {
            m_categoryFilter = 0;
            refresh();
        }
    });
    m_categoryLayout->addWidget(unBtn);

    for (const FavoriteCategory &c : cats) {
        QPushButton *chip = makeChip(QStringLiteral("%1 (%2)").arg(c.name).arg(c.count), true,
                                     m_categoryFilter == c.id, QStringLiteral("CategoryChip"));
        const int cid = c.id;
        const QString cname = c.name;
        connect(chip, &QPushButton::clicked, this, [this, cid]() {
            if (m_categoryFilter != cid) {
                m_categoryFilter = cid;
                refresh();
            }
        });
        // 右键分类芯片：重命名 / 删除
        chip->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(chip, &QWidget::customContextMenuRequested, this,
                [this, cid, cname, chip](const QPoint &pos) {
                    showCategoryContextMenu(cid, cname, chip->mapToGlobal(pos));
                });
        m_categoryLayout->addWidget(chip);
    }

    QPushButton *addBtn = makeChip(QStringLiteral("＋ 新建分类"), false, false,
                                   QStringLiteral("CategoryChipAdd"));
    addBtn->setToolTip(QStringLiteral("新建自定义收藏分类；右键已有分类可重命名/删除"));
    connect(addBtn, &QPushButton::clicked, this, [this]() {
        const int id = promptCreateCategory();
        if (id > 0) {
            m_categoryFilter = id;
            refresh();
        }
    });
    m_categoryLayout->addWidget(addBtn);
    m_categoryLayout->addStretch(1);
    m_categoryBar->setMinimumHeight(44);
    m_categoryLayout->activate();
    m_categoryBar->adjustSize();
    m_categoryBar->setMinimumHeight(0);

    // “分类”列：显示每首收藏歌所属的全部分类名（多分类用「、」连接）
    QHash<int, QString> nameById;
    for (const FavoriteCategory &c : cats)
        nameById.insert(c.id, c.name);
    const QHash<QString, QSet<int>> membership = m_lib->favoriteCategoryMembership();
    QHash<QString, QString> overrides;
    for (const Song &s : allFav) {
        QList<int> ids = membership.value(s.id).values();
        std::sort(ids.begin(), ids.end());
        QStringList parts;
        for (int cid : ids) {
            if (cid == 0)
                parts << QStringLiteral("未分类");
            else if (nameById.contains(cid))
                parts << nameById.value(cid);
        }
        overrides.insert(s.id, parts.isEmpty() ? QStringLiteral("未分类") : parts.join(QStringLiteral("、")));
    }
    m_list->setAlbumOverride(true, overrides);
}

int CollectionPage::promptCreateCategory()
{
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
    emit toast(QStringLiteral("已创建分类「%1」").arg(name));
    return id;
}

void CollectionPage::showCategoryContextMenu(int categoryId, const QString &name, const QPoint &globalPos)
{
    QMenu menu(this);
    QAction *renameAct = menu.addAction(QStringLiteral("重命名分类…"));
    QAction *deleteAct = menu.addAction(QStringLiteral("删除分类…"));
    QAction *chosen = menu.exec(globalPos);
    if (chosen == renameAct)
        renameCategory(categoryId, name);
    else if (chosen == deleteAct)
        deleteCategory(categoryId, name);
}

void CollectionPage::renameCategory(int categoryId, const QString &oldName)
{
    QString name;
    if (!UiPrompt::text(this, QStringLiteral("重命名分类"),
                        QStringLiteral("分类名称："), name, oldName) || name == oldName)
        return;
    QString err;
    if (!m_lib->renameFavoriteCategory(categoryId, name, &err)) {
        QMessageBox::warning(this, QStringLiteral("无法重命名分类"), err);
        return;
    }
    emit toast(QStringLiteral("分类已重命名为「%1」").arg(name));
}

void CollectionPage::deleteCategory(int categoryId, const QString &name)
{
    QMessageBox box(QMessageBox::Question, QStringLiteral("删除收藏分类"),
                    QStringLiteral("确定删除分类「%1」吗？\n\n只移除该分类与歌曲的关联：仍属于其他分类的歌曲保持收藏；\n不再属于任何分类的歌曲会被自动取消收藏。")
                        .arg(name),
                    QMessageBox::NoButton, this);
    QPushButton *delBtn = box.addButton(QStringLiteral("删除"), QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(cancelBtn);
    box.exec();
    if (box.clickedButton() != delBtn)
        return;
    if (m_categoryFilter == categoryId)
        m_categoryFilter = -1;
    m_lib->deleteFavoriteCategory(categoryId);
    emit toast(QStringLiteral("已删除分类「%1」").arg(name));
}
