#include "Library.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {

const char *kSongCols = "id, title, artist, album, file_path, source, cover_url, duration_ms, netease_id, source_path, file_size, content_hash, qq_mid, qq_media_mid, platform_vip";
const char *kSongColsS = "s.id, s.title, s.artist, s.album, s.file_path, s.source, s.cover_url, s.duration_ms, s.netease_id, s.source_path, s.file_size, s.content_hash, s.qq_mid, s.qq_media_mid, s.platform_vip";

Song readSong(const QSqlQuery &q)
{
    Song s;
    s.id = q.value(0).toString();
    s.title = q.value(1).toString();
    s.artist = q.value(2).toString();
    s.album = q.value(3).toString();
    s.filePath = q.value(4).toString();
    s.source = q.value(5).toString();
    s.coverUrl = q.value(6).toString();
    s.durationMs = q.value(7).toInt();
    s.neteaseId = q.value(8).toString();
    s.sourcePath = q.value(9).toString();
    s.fileSize = q.value(10).toLongLong();
    s.contentHash = q.value(11).toString();
    s.qqMid = q.value(12).toString();
    s.qqMediaMid = q.value(13).toString();
    s.platformVip = (q.value(14).toInt() != 0);
    return s;
}

QString nowStamp()
{
    return QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
}

} // namespace

Library::Library(QObject *parent)
    : QObject(parent)
    , m_conn(QStringLiteral("snowar_library"))
{
}

Library::~Library()
{
    if (m_db.isValid()) {
        m_db.close();
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_conn);
    }
}

bool Library::exec(const QString &sql)
{
    QSqlQuery q(m_db);
    if (!q.exec(sql)) {
        qWarning("SQL failed: %s | %s", qPrintable(sql), qPrintable(q.lastError().text()));
        return false;
    }
    return true;
}

bool Library::open(const QString &dbPath, QString *error)
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        if (error)
            *error = QStringLiteral("缺少 SQLite 驱动（QSQLITE）");
        return false;
    }
    if (QSqlDatabase::contains(m_conn))
        m_db = QSqlDatabase::database(m_conn);
    else
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_conn);

    m_db.setDatabaseName(dbPath);
    if (!m_db.open()) {
        if (error)
            *error = m_db.lastError().text();
        return false;
    }

    exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    const bool ok1 = exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS songs ("
        " id TEXT PRIMARY KEY, title TEXT NOT NULL, artist TEXT, album TEXT,"
        " file_path TEXT, source TEXT, cover_url TEXT, duration_ms INTEGER DEFAULT 0,"
        " netease_id TEXT DEFAULT '', source_path TEXT DEFAULT '',"
        " file_size INTEGER DEFAULT 0, content_hash TEXT DEFAULT '',"
        " qq_mid TEXT DEFAULT '', qq_media_mid TEXT DEFAULT '', platform_vip INTEGER DEFAULT 0,"
        " added_at TEXT NOT NULL)"));
    const bool ok2 = exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS favorites ("
        " song_id TEXT PRIMARY KEY, created_at TEXT NOT NULL)"));
    const bool ok3 = exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS history ("
        " song_id TEXT PRIMARY KEY, played_at TEXT NOT NULL)"));
    const bool ok4 = exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS ignored_sources (path TEXT PRIMARY KEY)"));
    const bool ok5 = exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS removed_builtin (id TEXT PRIMARY KEY)"));
    const bool ok6 = exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS favorite_categories ("
        " id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL COLLATE NOCASE UNIQUE,"
        " created_at TEXT NOT NULL)"));
    const bool ok7 = exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS favorite_song_categories ("
        " song_id TEXT NOT NULL, category_id INTEGER NOT NULL,"
        " PRIMARY KEY (song_id, category_id))"));
    if (!(ok1 && ok2 && ok3 && ok4 && ok5 && ok6 && ok7)) {
        if (error)
            *error = QStringLiteral("初始化数据表失败");
        return false;
    }

    // 兼容早期单选版关联表（song_id 单列主键）：升级为 (song_id, category_id) 复合主键
    {
        QStringList pkCols;
        QSqlQuery info(m_db);
        if (info.exec(QStringLiteral("PRAGMA table_info(favorite_song_categories)"))) {
            while (info.next()) {
                if (info.value(5).toInt() > 0)
                    pkCols.append(info.value(1).toString());
            }
        }
        if (pkCols.size() == 1) {
            exec(QStringLiteral(
                "CREATE TABLE favorite_song_categories_new ("
                " song_id TEXT NOT NULL, category_id INTEGER NOT NULL,"
                " PRIMARY KEY (song_id, category_id))"));
            exec(QStringLiteral(
                "INSERT OR IGNORE INTO favorite_song_categories_new (song_id, category_id)"
                " SELECT song_id, category_id FROM favorite_song_categories"));
            exec(QStringLiteral("DROP TABLE favorite_song_categories"));
            exec(QStringLiteral("ALTER TABLE favorite_song_categories_new RENAME TO favorite_song_categories"));
        }
    }

    // 兼容旧数据库：songs 表缺少 netease_id / source_path / file_size / content_hash 列时自动补列
    {
        bool hasNeteaseCol = false;
        bool hasSourcePathCol = false;
        bool hasFileSizeCol = false;
        bool hasContentHashCol = false;
        bool hasQqMidCol = false;
        bool hasQqMediaMidCol = false;
        bool hasPlatformVipCol = false;
        QSqlQuery info(m_db);
        if (info.exec(QStringLiteral("PRAGMA table_info(songs)"))) {
            while (info.next()) {
                const QString col = info.value(1).toString();
                if (col == QLatin1String("netease_id"))
                    hasNeteaseCol = true;
                else if (col == QLatin1String("source_path"))
                    hasSourcePathCol = true;
                else if (col == QLatin1String("file_size"))
                    hasFileSizeCol = true;
                else if (col == QLatin1String("content_hash"))
                    hasContentHashCol = true;
                else if (col == QLatin1String("qq_mid"))
                    hasQqMidCol = true;
                else if (col == QLatin1String("qq_media_mid"))
                    hasQqMediaMidCol = true;
                else if (col == QLatin1String("platform_vip"))
                    hasPlatformVipCol = true;
            }
        }
        if (!hasNeteaseCol)
            exec(QStringLiteral("ALTER TABLE songs ADD COLUMN netease_id TEXT DEFAULT ''"));
        if (!hasSourcePathCol)
            exec(QStringLiteral("ALTER TABLE songs ADD COLUMN source_path TEXT DEFAULT ''"));
        if (!hasFileSizeCol)
            exec(QStringLiteral("ALTER TABLE songs ADD COLUMN file_size INTEGER DEFAULT 0"));
        if (!hasContentHashCol)
            exec(QStringLiteral("ALTER TABLE songs ADD COLUMN content_hash TEXT DEFAULT ''"));
        if (!hasQqMidCol)
            exec(QStringLiteral("ALTER TABLE songs ADD COLUMN qq_mid TEXT DEFAULT ''"));
        if (!hasQqMediaMidCol)
            exec(QStringLiteral("ALTER TABLE songs ADD COLUMN qq_media_mid TEXT DEFAULT ''"));
        if (!hasPlatformVipCol)
            exec(QStringLiteral("ALTER TABLE songs ADD COLUMN platform_vip INTEGER DEFAULT 0"));
    }

    // 兜底一致性校准（静默，不发信号）：
    // 1) 老收藏里有、但没有任何分类关联的歌 → 补进内置「未分类」（category_id = 0）
    // 2) 有关联记录但 favorites 表里漏了的歌 → 补回 favorites（有至少一个分类即已收藏）
    {
        QSqlQuery q1(m_db);
        q1.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO favorite_song_categories (song_id, category_id)"
            " SELECT f.song_id, 0 FROM favorites f"
            " WHERE NOT EXISTS (SELECT 1 FROM favorite_song_categories m WHERE m.song_id = f.song_id)"));
        q1.exec();
        QSqlQuery q2(m_db);
        q2.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO favorites (song_id, created_at)"
            " SELECT DISTINCT m.song_id, ? FROM favorite_song_categories m"
            " WHERE NOT EXISTS (SELECT 1 FROM favorites f WHERE f.song_id = m.song_id)"));
        q2.addBindValue(nowStamp());
        q2.exec();
    }
    return true;
}

bool Library::upsertSongs(const QList<Song> &songs, bool notify)
{
    if (!m_db.isOpen() || songs.isEmpty())
        return false;

    m_db.transaction();
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO songs (id, title, artist, album, file_path, source, cover_url, duration_ms, netease_id, source_path,"
        " file_size, content_hash, qq_mid, qq_media_mid, platform_vip, added_at)"
        " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"
        " ON CONFLICT(id) DO UPDATE SET title=excluded.title, artist=excluded.artist,"
        " album=excluded.album, file_path=excluded.file_path, source=excluded.source,"
        " cover_url=excluded.cover_url, duration_ms=excluded.duration_ms, netease_id=excluded.netease_id,"
        " source_path=excluded.source_path, file_size=excluded.file_size, content_hash=excluded.content_hash,"
        " qq_mid=excluded.qq_mid, qq_media_mid=excluded.qq_media_mid, platform_vip=excluded.platform_vip"));
    const QString now = nowStamp();
    for (const Song &s : songs) {
        if (s.id.isEmpty())
            continue;
        q.addBindValue(s.id);
        q.addBindValue(s.title);
        q.addBindValue(s.artist);
        q.addBindValue(s.album);
        q.addBindValue(s.filePath);
        q.addBindValue(s.source);
        q.addBindValue(s.coverUrl);
        q.addBindValue(s.durationMs);
        q.addBindValue(s.neteaseId);
        q.addBindValue(s.sourcePath);
        q.addBindValue(s.fileSize);
        q.addBindValue(s.contentHash);
        q.addBindValue(s.qqMid);
        q.addBindValue(s.qqMediaMid);
        q.addBindValue(s.platformVip ? 1 : 0);
        q.addBindValue(now);
        if (!q.exec())
            qWarning("upsert failed: %s", qPrintable(q.lastError().text()));
    }
    m_db.commit();

    if (notify)
        emit songsChanged();
    return true;
}

bool Library::hasSong(const QString &id) const
{
    if (!m_db.isOpen())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT 1 FROM songs WHERE id = ? LIMIT 1"));
    q.addBindValue(id);
    return q.exec() && q.next();
}

Song Library::song(const QString &id) const
{
    Song s;
    if (!m_db.isOpen())
        return s;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT %1 FROM songs WHERE id = ?").arg(QLatin1String(kSongCols)));
    q.addBindValue(id);
    if (q.exec() && q.next())
        return readSong(q);
    return s;
}

QList<Song> Library::querySongs(QSqlQuery &q) const
{
    QList<Song> out;
    while (q.next())
        out << readSong(q);
    return out;
}

QList<Song> Library::allSongs() const
{
    QList<Song> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT %1 FROM songs ORDER BY added_at ASC, rowid ASC").arg(QLatin1String(kSongCols))))
        out = querySongs(q);
    return out;
}

QList<Song> Library::localSongs() const
{
    QList<Song> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT %1 FROM songs WHERE file_path <> '' ORDER BY added_at ASC, rowid ASC")
                   .arg(QLatin1String(kSongCols))))
        out = querySongs(q);
    return out;
}

bool Library::removeSong(const QString &id)
{
    if (!m_db.isOpen())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM songs WHERE id = ?"));
    q.addBindValue(id);
    q.exec();
    q.prepare(QStringLiteral("DELETE FROM favorites WHERE song_id = ?"));
    q.addBindValue(id);
    q.exec();
    q.prepare(QStringLiteral("DELETE FROM history WHERE song_id = ?"));
    q.addBindValue(id);
    q.exec();
    q.prepare(QStringLiteral("DELETE FROM favorite_song_categories WHERE song_id = ?"));
    q.addBindValue(id);
    q.exec();
    emit songsChanged();
    emit favoritesChanged();
    emit historyChanged();
    return true;
}

QSet<QString> Library::favoriteIds() const
{
    QSet<QString> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT song_id FROM favorites"))) {
        while (q.next())
            out.insert(q.value(0).toString());
    }
    return out;
}

bool Library::isFavorite(const QString &id) const
{
    if (!m_db.isOpen())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT 1 FROM favorites WHERE song_id = ? LIMIT 1"));
    q.addBindValue(id);
    return q.exec() && q.next();
}

bool Library::toggleFavorite(const QString &id)
{
    if (!m_db.isOpen() || id.isEmpty())
        return false;
    const bool wasFav = isFavorite(id);
    QSqlQuery q(m_db);
    if (wasFav) {
        // 取消收藏 = 清空全部分类归属（含未分类）
        q.prepare(QStringLiteral("DELETE FROM favorite_song_categories WHERE song_id = ?"));
        q.addBindValue(id);
        q.exec();
    } else {
        // 普通点爱心收藏：默认归入内置「未分类」，保证属于至少一个分类
        q.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO favorite_song_categories (song_id, category_id) VALUES (?, 0)"));
        q.addBindValue(id);
        q.exec();
    }
    syncFavoriteRow(id);
    emit favoritesChanged();
    return !wasFav;
}

void Library::syncFavoriteRow(const QString &songId)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT 1 FROM favorite_song_categories WHERE song_id = ? LIMIT 1"));
    q.addBindValue(songId);
    const bool hasMembership = q.exec() && q.next();

    if (hasMembership) {
        QSqlQuery ins(m_db);
        ins.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO favorites (song_id, created_at) VALUES (?, ?)"));
        ins.addBindValue(songId);
        ins.addBindValue(nowStamp());
        ins.exec();
    } else {
        QSqlQuery del(m_db);
        del.prepare(QStringLiteral("DELETE FROM favorites WHERE song_id = ?"));
        del.addBindValue(songId);
        del.exec();
    }
}

bool Library::categoryExists(int id) const
{
    if (!m_db.isOpen() || id <= 0)
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT 1 FROM favorite_categories WHERE id = ? LIMIT 1"));
    q.addBindValue(id);
    return q.exec() && q.next();
}

QList<Song> Library::favoriteSongs(int categoryId) const
{
    QList<Song> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (categoryId < 0) {
        if (q.exec(QStringLiteral(
                "SELECT %1 FROM favorites f JOIN songs s ON s.id = f.song_id"
                " ORDER BY f.created_at DESC, s.rowid ASC")
                       .arg(QLatin1String(kSongColsS))))
            out = querySongs(q);
    } else {
        q.prepare(QStringLiteral(
            "SELECT DISTINCT %1 FROM songs s"
            " JOIN favorite_song_categories c ON c.song_id = s.id"
            " JOIN favorites f ON f.song_id = s.id"
            " WHERE c.category_id = ? ORDER BY f.created_at DESC, s.rowid ASC")
                      .arg(QLatin1String(kSongColsS)));
        q.addBindValue(categoryId);
        if (q.exec())
            out = querySongs(q);
    }
    return out;
}

QList<FavoriteCategory> Library::favoriteCategories() const
{
    QList<FavoriteCategory> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral(
            "SELECT c.id, c.name, COUNT(DISTINCT m.song_id)"
            " FROM favorite_categories c"
            " LEFT JOIN favorite_song_categories m ON m.category_id = c.id"
            " GROUP BY c.id ORDER BY c.id ASC"))) {
        while (q.next()) {
            FavoriteCategory c;
            c.id = q.value(0).toInt();
            c.name = q.value(1).toString();
            c.count = q.value(2).toInt();
            out.append(c);
        }
    }
    return out;
}

QString Library::favoriteCategoryName(int id) const
{
    if (!m_db.isOpen() || id <= 0)
        return QString();
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT name FROM favorite_categories WHERE id = ?"));
    q.addBindValue(id);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return QString();
}

int Library::addFavoriteCategory(const QString &name, QString *error)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return 0;
    };
    if (!m_db.isOpen())
        return fail(QStringLiteral("曲库数据库未打开"));
    const QString clean = name.trimmed();
    if (clean.isEmpty())
        return fail(QStringLiteral("分类名称不能为空"));
    if (clean.size() > 24)
        return fail(QStringLiteral("分类名称最多 24 个字符"));

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT 1 FROM favorite_categories WHERE name = ? COLLATE NOCASE LIMIT 1"));
    q.addBindValue(clean);
    if (q.exec() && q.next())
        return fail(QStringLiteral("已存在同名分类「%1」").arg(clean));

    q.prepare(QStringLiteral("INSERT INTO favorite_categories (name, created_at) VALUES (?, ?)"));
    q.addBindValue(clean);
    q.addBindValue(nowStamp());
    if (!q.exec())
        return fail(QStringLiteral("创建分类失败：%1").arg(q.lastError().text()));
    const int id = q.lastInsertId().toInt();
    emit favoritesChanged();
    return id;
}

bool Library::renameFavoriteCategory(int id, const QString &name, QString *error)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (!m_db.isOpen() || id <= 0)
        return fail(QStringLiteral("分类不存在"));
    const QString clean = name.trimmed();
    if (clean.isEmpty())
        return fail(QStringLiteral("分类名称不能为空"));
    if (clean.size() > 24)
        return fail(QStringLiteral("分类名称最多 24 个字符"));

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT 1 FROM favorite_categories WHERE name = ? COLLATE NOCASE AND id <> ? LIMIT 1"));
    q.addBindValue(clean);
    q.addBindValue(id);
    if (q.exec() && q.next())
        return fail(QStringLiteral("已存在同名分类「%1」").arg(clean));

    q.prepare(QStringLiteral("UPDATE favorite_categories SET name = ? WHERE id = ?"));
    q.addBindValue(clean);
    q.addBindValue(id);
    if (!q.exec())
        return fail(QStringLiteral("重命名失败：%1").arg(q.lastError().text()));
    emit favoritesChanged();
    return true;
}

bool Library::deleteFavoriteCategory(int id)
{
    if (!m_db.isOpen() || id <= 0)
        return false;
    if (!categoryExists(id))
        return false;

    // 先记下受影响的歌，再移除该分类关联
    QStringList affected;
    {
        QSqlQuery q(m_db);
        q.prepare(QStringLiteral(
            "SELECT DISTINCT song_id FROM favorite_song_categories WHERE category_id = ?"));
        q.addBindValue(id);
        if (q.exec()) {
            while (q.next())
                affected.append(q.value(0).toString());
        }
    }
    {
        QSqlQuery q(m_db);
        q.prepare(QStringLiteral("DELETE FROM favorite_song_categories WHERE category_id = ?"));
        q.addBindValue(id);
        q.exec();
        q.prepare(QStringLiteral("DELETE FROM favorite_categories WHERE id = ?"));
        q.addBindValue(id);
        q.exec();
    }
    // 仍属其他分类的歌保留收藏；不再属于任何分类的歌自动取消收藏
    for (const QString &sid : affected)
        syncFavoriteRow(sid);
    emit favoritesChanged();
    return true;
}

QSet<int> Library::favoriteCategoriesOf(const QString &songId) const
{
    QSet<int> out;
    if (!m_db.isOpen() || songId.isEmpty())
        return out;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT category_id FROM favorite_song_categories WHERE song_id = ?"));
    q.addBindValue(songId);
    if (q.exec()) {
        while (q.next())
            out.insert(q.value(0).toInt());
    }
    return out;
}

QHash<QString, QSet<int>> Library::favoriteCategoryMembership() const
{
    QHash<QString, QSet<int>> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT song_id, category_id FROM favorite_song_categories"))) {
        while (q.next())
            out[q.value(0).toString()].insert(q.value(1).toInt());
    }
    return out;
}

bool Library::assignFavoriteCategory(const QString &songId, int categoryId, bool *alreadyMember)
{
    if (alreadyMember)
        *alreadyMember = false;
    if (!m_db.isOpen() || songId.isEmpty() || categoryId < 0 || !hasSong(songId))
        return false;
    if (categoryId > 0 && !categoryExists(categoryId))
        return false;

    const QSet<int> cur = favoriteCategoriesOf(songId);
    if (alreadyMember)
        *alreadyMember = cur.contains(categoryId);

    QSqlQuery q(m_db);
    if (categoryId == 0) {
        // 选「未分类」：归回仅属于未分类的分组（清除自定义分类归属）
        if (cur == QSet<int>{0})
            return true;
        q.prepare(QStringLiteral("DELETE FROM favorite_song_categories WHERE song_id = ?"));
        q.addBindValue(songId);
        q.exec();
    } else {
        // 若歌曲当前仅在「未分类」，移入正式分类时顺带移出未分类，避免未分类永远堆积；
        // 若已属于其他自定义分类，则追加（实现一首歌多分类）。
        if (cur == QSet<int>{Library::UncategorizedCategoryId}) {
            q.prepare(QStringLiteral(
                "DELETE FROM favorite_song_categories WHERE song_id = ? AND category_id = 0"));
            q.addBindValue(songId);
            q.exec();
        }
        if (cur.contains(categoryId))
            return true;
    }

    q.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO favorite_song_categories (song_id, category_id) VALUES (?, ?)"));
    q.addBindValue(songId);
    q.addBindValue(categoryId);
    if (!q.exec())
        return false;
    syncFavoriteRow(songId);
    emit favoritesChanged();
    return true;
}

bool Library::removeFavoriteCategoryMember(const QString &songId, int categoryId, bool *removedLast)
{
    if (removedLast)
        *removedLast = false;
    if (!m_db.isOpen() || songId.isEmpty() || categoryId < 0)
        return false;

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "DELETE FROM favorite_song_categories WHERE song_id = ? AND category_id = ?"));
    q.addBindValue(songId);
    q.addBindValue(categoryId);
    if (!q.exec())
        return false;

    const QSet<int> remain = favoriteCategoriesOf(songId);
    if (removedLast)
        *removedLast = remain.isEmpty();
    syncFavoriteRow(songId); // remain 为空时自动从 favorites 删除（取消收藏）
    emit favoritesChanged();
    return true;
}

bool Library::setFavoriteCategories(const QString &songId, const QSet<int> &categoryIds)
{
    if (!m_db.isOpen() || songId.isEmpty() || !hasSong(songId))
        return false;
    QSet<int> valid;
    for (int id : categoryIds) {
        if (id == 0 || categoryExists(id))
            valid.insert(id);
    }

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM favorite_song_categories WHERE song_id = ?"));
    q.addBindValue(songId);
    q.exec();
    for (int id : valid) {
        QSqlQuery ins(m_db);
        ins.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO favorite_song_categories (song_id, category_id) VALUES (?, ?)"));
        ins.addBindValue(songId);
        ins.addBindValue(id);
        ins.exec();
    }
    // valid 为空 → syncFavoriteRow 删除 favorites 行，自动取消收藏
    syncFavoriteRow(songId);
    emit favoritesChanged();
    return true;
}

int Library::unassignedFavoriteCount() const
{
    if (!m_db.isOpen())
        return 0;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral(
            "SELECT COUNT(DISTINCT song_id) FROM favorite_song_categories WHERE category_id = 0"))
        && q.next())
        return q.value(0).toInt();
    return 0;
}

void Library::recordPlay(const QString &id)
{
    if (!m_db.isOpen() || id.isEmpty())
        return;

    // 连续重复播放同一首（单曲循环/重播）不重复记录
    QSqlQuery last(m_db);
    if (last.exec(QStringLiteral("SELECT song_id FROM history ORDER BY played_at DESC LIMIT 1")) && last.next()) {
        if (last.value(0).toString() == id)
            return;
    }

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO history (song_id, played_at) VALUES (?, ?)"));
    q.addBindValue(id);
    q.addBindValue(nowStamp());
    q.exec();
    emit historyChanged();
}

QList<Song> Library::historySongs() const
{
    QList<Song> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral(
            "SELECT %1"
            " FROM history h JOIN songs s ON s.id = h.song_id"
            " ORDER BY h.played_at DESC LIMIT 100")
                   .arg(QLatin1String(kSongCols))))
        out = querySongs(q);
    return out;
}

void Library::clearHistory()
{
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("DELETE FROM history"));
    emit historyChanged();
}

QSet<QString> Library::ignoredSourcePaths() const
{
    QSet<QString> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT path FROM ignored_sources"))) {
        while (q.next())
            out.insert(q.value(0).toString());
    }
    return out;
}

bool Library::addIgnoredSource(const QString &path)
{
    if (!m_db.isOpen() || path.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO ignored_sources (path) VALUES (?)"));
    q.addBindValue(path);
    return q.exec();
}

bool Library::removeIgnoredSource(const QString &path)
{
    if (!m_db.isOpen() || path.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM ignored_sources WHERE path = ?"));
    q.addBindValue(path);
    return q.exec();
}

QSet<QString> Library::removedBuiltinIds() const
{
    QSet<QString> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT id FROM removed_builtin"))) {
        while (q.next())
            out.insert(q.value(0).toString());
    }
    return out;
}

bool Library::addRemovedBuiltin(const QString &id)
{
    if (!m_db.isOpen() || id.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO removed_builtin (id) VALUES (?)"));
    q.addBindValue(id);
    return q.exec();
}
