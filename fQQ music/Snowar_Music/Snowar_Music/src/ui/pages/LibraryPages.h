#ifndef SNOWAR_LIBRARYPAGES_H
#define SNOWAR_LIBRARYPAGES_H

#include <QList>
#include <QString>
#include <QWidget>
#include "Song.h"

class Library;
class QHBoxLayout;
class QLabel;
class QPoint;
class QPushButton;
class QScrollArea;
class SongListView;

// 通用集合页：本地下载 / 我的收藏 / 播放记录
class CollectionPage : public QWidget
{
    Q_OBJECT
public:
    enum class Kind { Local, Favorites, History };

    CollectionPage(Kind kind, Library *lib, QWidget *parent = nullptr);

    void refresh();
    void setNowPlaying(const QString &songId, bool playing);

signals:
    void playListRequested(const QList<Song> &songs, int startIndex, const QString &label);
    void toast(const QString &message);
    void songRemoved(const QString &songId);  // 歌曲已从曲库删除（供主窗口清理播放队列）
    void songPathChanged(const QString &songId, const QString &newPath); // 歌曲在文件夹内改名/移动后通知队列更新路径

private:
    void importLocalFiles();
    void scanMusicFolder();
    void removeSongById(const QString &songId);
    void clearHistoryWithConfirm();
    // 收藏分类（仅 Kind::Favorites 使用）
    void refreshCategoryBar();
    int promptCreateCategory();
    void showCategoryContextMenu(int categoryId, const QString &name, const QPoint &globalPos);
    void renameCategory(int categoryId, const QString &oldName);
    void deleteCategory(int categoryId, const QString &name);

    Kind m_kind;
    Library *m_lib = nullptr;
    SongListView *m_list = nullptr;
    QLabel *m_sub = nullptr;
    QPushButton *m_primary = nullptr;
    QPushButton *m_secondary = nullptr;
    QPushButton *m_scanBtn = nullptr;
    QPushButton *m_folderBtn = nullptr;
    QString m_subBase;
    QString m_contextLabel;
    QString m_nowId;
    bool m_nowPlaying = false;

    // 收藏分类筛选条 & 当前筛选（-1 全部 / 0 未分类 / >0 分类 id）
    QScrollArea *m_categoryScroll = nullptr;
    QWidget *m_categoryBar = nullptr;
    QHBoxLayout *m_categoryLayout = nullptr;
    int m_categoryFilter = -1;
};

#endif // SNOWAR_LIBRARYPAGES_H
