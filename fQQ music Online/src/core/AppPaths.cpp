#include "AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QPair>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

namespace {

QString normalized(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

bool copySingleFile(const QString &from, const QString &to)
{
    if (!QFileInfo::exists(from))
        return false;
    QDir().mkpath(QFileInfo(to).absolutePath());
    if (QFileInfo::exists(to))
        QFile::remove(to);
    return QFile::copy(from, to);
}

void copyDirRecursive(const QString &from, const QString &to)
{
    const QDir src(from);
    if (!src.exists())
        return;
    QDir().mkpath(to);
    const QFileInfoList files = src.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : files)
        copySingleFile(fi.absoluteFilePath(), to + QLatin1Char('/') + fi.fileName());
    const QFileInfoList dirs = src.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : dirs)
        copyDirRecursive(fi.absoluteFilePath(), to + QLatin1Char('/') + fi.fileName());
}

bool pathUnderRoot(const QString &path, const QString &root)
{
    if (path.isEmpty() || root.isEmpty())
        return false;
    const QString p = normalized(path);
    const QString r = normalized(root);
#ifdef Q_OS_WIN
    return p.compare(r, Qt::CaseInsensitive) == 0
           || p.startsWith(r + QLatin1Char('/'), Qt::CaseInsensitive);
#else
    return p == r || p.startsWith(r + QLatin1Char('/'));
#endif
}

QString rewritePath(const QString &path, const QString &oldRoot, const QString &newRoot)
{
    if (!pathUnderRoot(path, oldRoot))
        return path;
    const QString suffix = normalized(path).mid(normalized(oldRoot).size());
    return normalized(newRoot) + suffix;
}

// 把数据库里以旧数据根开头的绝对路径改为新数据根（songs 的 file_path/source_path、ignored_sources.path）
void rewriteDbPaths(const QString &dbFile, const QString &oldRoot, const QString &newRoot)
{
    const QString conn = QStringLiteral("snowar_migrate_") + QUuid::createUuid().toString(QUuid::Id128);
    bool opened = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        db.setDatabaseName(dbFile);
        opened = db.open();
        if (opened) {
            QList<QPair<QString, QPair<QString, QString>>> songUpdates; // id -> (file_path, source_path)
            QSqlQuery q(db);
            if (q.exec(QStringLiteral("SELECT id, file_path, source_path FROM songs"))) {
                while (q.next()) {
                    const QString id = q.value(0).toString();
                    const QString fp = rewritePath(q.value(1).toString(), oldRoot, newRoot);
                    const QString sp = rewritePath(q.value(2).toString(), oldRoot, newRoot);
                    if (fp != q.value(1).toString() || sp != q.value(2).toString())
                        songUpdates.append(qMakePair(id, qMakePair(fp, sp)));
                }
            }
            for (const auto &u : songUpdates) {
                QSqlQuery up(db);
                up.prepare(QStringLiteral("UPDATE songs SET file_path = ?, source_path = ? WHERE id = ?"));
                up.addBindValue(u.second.first);
                up.addBindValue(u.second.second);
                up.addBindValue(u.first);
                up.exec();
            }

            // 旧库可能还没有 ignored_sources 表（新表由 Library::open 创建），查不到就跳过
            QList<QPair<QString, QString>> ignoredUpdates;
            QSqlQuery iq(db);
            if (iq.exec(QStringLiteral("SELECT path FROM ignored_sources"))) {
                while (iq.next()) {
                    const QString oldP = iq.value(0).toString();
                    const QString newP = rewritePath(oldP, oldRoot, newRoot);
                    if (newP != oldP)
                        ignoredUpdates.append(qMakePair(oldP, newP));
                }
            }
            for (const auto &u : ignoredUpdates) {
                QSqlQuery up(db);
                up.prepare(QStringLiteral("UPDATE ignored_sources SET path = ? WHERE path = ?"));
                up.addBindValue(u.second);
                up.addBindValue(u.first);
                up.exec();
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(conn);
}

} // namespace

namespace AppPaths {

QString legacyDataRoot()
{
    const QString p = normalized(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    return p.isEmpty() ? QString() : p;
}

QString dataRoot()
{
    static QString cached;
    if (!cached.isEmpty())
        return cached;

    // 1) 强制指定（自测 / 多曲库）
    const QString env = qEnvironmentVariable("SNOWAR_DATA_DIR").trimmed();
    if (!env.isEmpty()) {
        cached = normalized(env);
        QDir().mkpath(cached);
        return cached;
    }

    // 2) 软件文件夹：开发布局取工程目录（build/ 的上级，删 build 不丢数据）；
    //    部署布局取 exe 所在目录（便携软件文件夹）
    const QString appDir = normalized(QCoreApplication::applicationDirPath());
    QString candidate;
    if (QFileInfo::exists(appDir + QStringLiteral("/../CMakeLists.txt"))) {
        const QString canonical = normalized(QFileInfo(appDir + QStringLiteral("/..")).canonicalFilePath());
        candidate = canonical.isEmpty() ? normalized(appDir + QStringLiteral("/..")) : canonical;
    } else if (!appDir.isEmpty()) {
        candidate = appDir;
    }

    // 3) 不可写（如装进 Program Files）则回退 AppData
    if (!candidate.isEmpty() && QDir().mkpath(candidate) && QFileInfo(candidate).isWritable())
        cached = candidate;
    else
        cached = legacyDataRoot();

    if (cached.isEmpty()) {
        cached = normalized(QDir::homePath() + QStringLiteral("/.snowar_music"));
        QDir().mkpath(cached);
    }
    return cached;
}

QString dbPath()
{
    return dataRoot() + QStringLiteral("/snowar.db");
}

QString libraryDir()
{
    const QString dir = dataRoot() + QStringLiteral("/library");
    QDir().mkpath(dir);
    return dir;
}

QString demoDir()
{
    const QString dir = dataRoot() + QStringLiteral("/music/demo");
    QDir().mkpath(dir);
    return dir;
}

QString lyricsDir()
{
    const QString dir = dataRoot() + QStringLiteral("/lyrics");
    QDir().mkpath(dir);
    return dir;
}

bool migrateLegacyDataIfNeeded()
{
    const QString newRoot = dataRoot();
    const QString oldRoot = legacyDataRoot();
    if (newRoot.isEmpty() || oldRoot.isEmpty())
        return false;
#ifdef Q_OS_WIN
    if (newRoot.compare(oldRoot, Qt::CaseInsensitive) == 0)
        return false;
#else
    if (newRoot == oldRoot)
        return false;
#endif
    // 新目录已有曲库，或旧版没有可迁移的数据
    if (QFileInfo::exists(dbPath()) || !QFileInfo::exists(oldRoot + QStringLiteral("/snowar.db")))
        return false;

    // 1) 复制数据文件（旧 AppData 原样保留作为备份）
    copyDirRecursive(oldRoot + QStringLiteral("/library"), newRoot + QStringLiteral("/library"));
    copyDirRecursive(oldRoot + QStringLiteral("/music"), newRoot + QStringLiteral("/music"));
    copyDirRecursive(oldRoot + QStringLiteral("/lyrics"), newRoot + QStringLiteral("/lyrics"));
    copySingleFile(oldRoot + QStringLiteral("/snowar.db"), dbPath());
    // 若有未合并的 WAL，一并复制，SQLite 打开时会自动恢复
    copySingleFile(oldRoot + QStringLiteral("/snowar.db-wal"), dbPath() + QStringLiteral("-wal"));

    // 2) 把数据库中的绝对路径改到新数据根（songs.file_path / source_path / ignored_sources.path）
    rewriteDbPaths(dbPath(), oldRoot, newRoot);
    return true;
}

} // namespace AppPaths
