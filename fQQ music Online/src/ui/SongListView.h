#ifndef SNOWAR_SONGLISTVIEW_H
#define SNOWAR_SONGLISTVIEW_H

#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>
#include <QWidget>
#include "Song.h"

class Library;
class QLabel;
class QScrollArea;
class QVBoxLayout;
class SongRow;

// 可复用的歌曲列表：自绘行（序号/标题/歌手/专辑/时长/爱心/播放），带滚动与空状态
class SongListView : public QWidget
{
    Q_OBJECT
public:
    explicit SongListView(QWidget *parent = nullptr);

    void setSongs(const QList<Song> &songs, const QSet<QString> &favoriteIds,
                  const QString &emptyText = QStringLiteral("暂无歌曲"));
    void setFavoriteIds(const QSet<QString> &favoriteIds);
    void setNowPlaying(const QString &songId, bool playing);
    void clearNowPlaying();
    void setDeletable(bool deletable); // 是否为导入的本地歌曲显示删除按钮 / 右键删除
    // 专辑列改名 / 用文本覆盖（收藏页把该列当“分类”显示每首歌的收藏分类）
    void setAlbumColumnTitle(const QString &title);
    void setAlbumOverride(bool enabled, const QHash<QString, QString> &textBySongId);
    QString albumColumnTitle() const { return m_albumTitle; }
    // 设置曲库指针后，右键菜单自动提供「收藏并移入分类」入口（所有列表页通用，支持多分类）
    void setLibrary(Library *lib);
    void scrollToTop(); // 新搜索等场景切换列表后回到顶部（收藏刷新不调用以免跳动）

    const QList<Song> &songs() const { return m_songs; }
    int count() const { return m_songs.size(); }

signals:
    void playRequested(int index);
    void favoriteToggled(const QString &songId);
    void removeRequested(const QString &songId);
    void downloadRequested(const Song &song); // 在线歌曲下载到本地曲库（library/ 文件夹）
    void toast(const QString &message);

private:
    void rebuildRows();
    void showSongMenu(int index, const QPoint &globalPos);
    int promptNewCategory(); // 弹输入框创建分类，返回新分类 id（0=取消/失败）
    void showCategoryPickerDialog(const Song &song); // 多选勾选归属对话框

    QWidget *m_header = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_container = nullptr;
    QVBoxLayout *m_rowsLayout = nullptr;
    QList<SongRow *> m_rows;
    QWidget *m_emptyWidget = nullptr;
    QLabel *m_emptyLabel = nullptr;

    QList<Song> m_songs;
    QSet<QString> m_favoriteIds;
    QString m_nowId;
    bool m_nowPlaying = false;
    bool m_deletable = false;
    QString m_emptyText;
    QString m_albumTitle = QStringLiteral("专辑");
    bool m_albumOverrideEnabled = false;
    QHash<QString, QString> m_albumOverride;
    Library *m_lib = nullptr;
};

#endif // SNOWAR_SONGLISTVIEW_H
