#ifndef SNOWAR_LIBRARY_H
#define SNOWAR_LIBRARY_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QSqlDatabase>
#include <QString>
#include "Song.h"

class QSqlQuery;

// 收藏分类（用户自定义）：一首歌可同时属于多个分类
// category_id = 0 是内置的「未分类」分组（不入 favorite_categories 表）；
// 收藏状态由关联表唯一决定：至少属于一个分类（含未分类）即已收藏，无任何关联即未收藏。
struct FavoriteCategory {
    int id = 0;
    QString name;
    int count = 0; // 该分类下的收藏歌曲数
};

// 本地曲库：SQLite 持久化歌曲、收藏、播放记录
class Library : public QObject
{
    Q_OBJECT
public:
    explicit Library(QObject *parent = nullptr);
    ~Library() override;

    bool open(const QString &dbPath, QString *error = nullptr);

    // 歌曲
    bool upsertSongs(const QList<Song> &songs, bool notify = true);
    bool hasSong(const QString &id) const;
    Song song(const QString &id) const;
    QList<Song> allSongs() const;
    QList<Song> localSongs() const;       // 有本地文件、可播放
    bool removeSong(const QString &id);

    // 收藏
    static constexpr int UncategorizedCategoryId = 0; // 关联表里的内置「未分类」分组 id
    QSet<QString> favoriteIds() const;
    bool isFavorite(const QString &id) const;          // 等价于在关联表中至少属于一个分类
    bool toggleFavorite(const QString &id); // 返回切换后的收藏状态：取消收藏清空全部分类；点爱心收藏进「未分类」
    QList<Song> favoriteSongs(int categoryId = -1) const; // -1 全部 / 0 未分类 / >0 指定分类

    // 收藏分类（多对多：一首歌可同时属于多个自定义分类；变更发 favoritesChanged）
    QList<FavoriteCategory> favoriteCategories() const;
    QString favoriteCategoryName(int id) const;
    int addFavoriteCategory(const QString &name, QString *error = nullptr); // 返回新分类 id；失败返回 0
    bool renameFavoriteCategory(int id, const QString &name, QString *error = nullptr);
    // 删除分类只移除该分类的关联：仍属其他分类的歌保留收藏；不再属于任何分类的歌自动取消收藏
    bool deleteFavoriteCategory(int id);

    QSet<int> favoriteCategoriesOf(const QString &songId) const; // 所属全部分类 id（含 0=未分类）
    QHash<QString, QSet<int>> favoriteCategoryMembership() const; // songId → 分类 id 集合
    // 直接选择分类完成收藏与归类（幂等，不重复插入）：
    // 未收藏时自动加入该分类即成为已收藏；仅属于「未分类」的歌移入自定义分类时会顺带移出未分类；
    // 已属于其他自定义分类时再归入新分类则追加（多分类并存）。categoryId=0 表示仅归入「未分类」。
    bool assignFavoriteCategory(const QString &songId, int categoryId, bool *alreadyMember = nullptr);
    // 移出某一个分类关联：若移出后不属于任何分类，自动取消收藏并返回 true（仍收藏也返回 true，见 removedLast）
    bool removeFavoriteCategoryMember(const QString &songId, int categoryId, bool *removedLast = nullptr);
    // 多选编辑一次性提交目标分类集合：空集合表示不再属于任何分类 → 自动取消收藏
    bool setFavoriteCategories(const QString &songId, const QSet<int> &categoryIds);
    int unassignedFavoriteCount() const; // 「未分类」分组内歌曲数

    // 播放记录
    void recordPlay(const QString &id);
    QList<Song> historySongs() const;
    void clearHistory();

    // 已忽略的来源路径（用户删除过的本地歌曲来源；自动扫描不再导入，手动导入会解除）
    QSet<QString> ignoredSourcePaths() const;
    bool addIgnoredSource(const QString &path);
    bool removeIgnoredSource(const QString &path);

    // 已删除的内置演示曲 id（启动时不再重新生成/入库）
    QSet<QString> removedBuiltinIds() const;
    bool addRemovedBuiltin(const QString &id);

signals:
    void songsChanged();
    void favoritesChanged();
    void historyChanged();

private:
    bool exec(const QString &sql);
    QList<Song> querySongs(QSqlQuery &q) const;
    bool categoryExists(int id) const;
    void syncFavoriteRow(const QString &songId); // 按关联行数增删 favorites 行（保持两表强一致）

    QSqlDatabase m_db;
    QString m_conn;
};

#endif // SNOWAR_LIBRARY_H
