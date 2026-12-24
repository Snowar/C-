#include "MediaImport.h"

#include "AppPaths.h"
#include "Library.h"
#include "Lyrics.h"
#include "MediaDecoder.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace {

QString cleanAbsPath(const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString artistPlaceholder()
{
    return QStringLiteral("本地导入");
}

bool isAudioFile(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile())
        return false;
    const QString ext = fi.suffix().toLower();
    return MediaDecoder::supportedExtensions().contains(ext);
}

// 流式计算文件 SHA1（内容指纹：改名/移动匹配用）
QString fileSha1Hex(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    QCryptographicHash h(QCryptographicHash::Sha1);
    if (!h.addData(&f))
        return QString();
    return QString::fromLatin1(h.result().toHex());
}

QString pathKey(const QString &path)
{
    return cleanAbsPath(path).toLower();
}

// 逐块比较两个文件内容（先比大小，避免大文件无谓读取）
bool sameFileContent(const QString &a, const QString &b)
{
    const QFileInfo fa(a);
    const QFileInfo fb(b);
    if (!fa.exists() || !fb.exists() || !fa.isFile() || !fb.isFile() || fa.size() != fb.size())
        return false;
    QFile f1(a);
    QFile f2(b);
    if (!f1.open(QIODevice::ReadOnly) || !f2.open(QIODevice::ReadOnly))
        return false;
    while (!f1.atEnd() || !f2.atEnd()) {
        if (f1.read(1 << 16) != f2.read(1 << 16))
            return false;
    }
    return true;
}

// 把源音频复制进歌曲文件夹：同名且内容一致则复用已有副本；同名不同内容追加序号
QString archiveAudioFile(const QString &sourceFile, QString *error)
{
    const QFileInfo fi(sourceFile);
    const QString dir = MediaImport::libraryDirectory();
    const QString ext = fi.suffix();
    const QString base = fi.completeBaseName();
    const QString dotExt = ext.isEmpty() ? QString() : QLatin1Char('.') + ext;
    for (int n = 0; n < 999; ++n) {
        const QString name = (n == 0)
                                 ? fi.fileName()
                                 : QStringLiteral("%1 (%2)%3").arg(base).arg(n + 1).arg(dotExt);
        const QString target = dir + QLatin1Char('/') + name;
        if (QFileInfo::exists(target)) {
            if (sameFileContent(sourceFile, target))
                return target; // 同一首歌重复导入 / 再次扫描：复用已归档副本
            continue;          // 同名但不是同一首歌：换个名字继续找
        }
        if (!QFile::copy(sourceFile, target)) {
            if (error)
                *error = QStringLiteral("复制到歌曲文件夹失败（磁盘空间或权限不足）");
            return QString();
        }
        // 源文件若带只读属性，归档副本要保证之后可写/可删除
        QFile::setPermissions(target, QFile::permissions(target) | QFileDevice::WriteOwner
                                          | QFileDevice::WriteUser | QFileDevice::ReadOwner
                                          | QFileDevice::ReadUser);
        return target;
    }
    if (error)
        *error = QStringLiteral("歌曲文件夹中同名文件过多");
    return QString();
}

// 把源音频旁的歌词（同名优先，其次按歌名匹配）复制为「归档音频同名 .yrc/.lrc」
void archiveLyrics(const Song &sourceSong, const QString &archivedAudio)
{
    const QStringList files = Lyrics::localLyricFiles(sourceSong);
    if (files.isEmpty())
        return;
    const QFileInfo afi(archivedAudio);
    const QString base = afi.absolutePath() + QLatin1Char('/') + afi.completeBaseName();
    QSet<QString> copiedExt;
    for (const QString &f : files) {
        const QString ext = QFileInfo(f).suffix().toLower();
        if (ext != QLatin1String("lrc") && ext != QLatin1String("yrc"))
            continue;
        if (copiedExt.contains(ext))
            continue; // 每种后缀只复制优先级最高的一个候选
        const QString target = base + QLatin1Char('.') + ext;
        if (QFileInfo::exists(target))
            QFile::remove(target);
        if (QFile::copy(f, target)) {
            QFile::setPermissions(target, QFile::permissions(target) | QFileDevice::WriteOwner
                                              | QFileDevice::WriteUser);
            copiedExt.insert(ext);
        }
    }
}

bool isInsideLibrary(const QString &path)
{
    const QString dir = QDir::cleanPath(MediaImport::libraryDirectory());
    const QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    return p.startsWith(dir + QLatin1Char('/'), cs);
}

// 演示曲生成目录（与 DemoMusic::demoDir 相同：dataRoot/music/demo）
bool isInsideDemoDir(const QString &path)
{
    const QString dir = QDir::cleanPath(AppPaths::demoDir());
    const QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    return p.startsWith(dir + QLatin1Char('/'), cs);
}

// 导入来源路径（用于自动扫描去重）：新记录用 sourcePath，旧记录退回 filePath
QString sourceKeyOf(const Song &s)
{
    const QString src = s.sourcePath.isEmpty() ? s.filePath : s.sourcePath;
    return src.isEmpty() ? QString() : cleanAbsPath(src).toLower();
}

// 改名/移动时顺带把成对歌词（旧base.lrc/.yrc）挪到新音频同名位置（仅 library 内、不覆盖已有文件）
void movePairedLyrics(const QString &oldAudio, const QString &newAudio)
{
    const QFileInfo ofi(oldAudio);
    const QFileInfo nfi(newAudio);
    const QString oldBase = ofi.absolutePath() + QLatin1Char('/') + ofi.completeBaseName();
    const QString newBase = nfi.absolutePath() + QLatin1Char('/') + nfi.completeBaseName();
    if (oldBase == newBase)
        return;
    for (const QString &ext : {QStringLiteral(".yrc"), QStringLiteral(".lrc")}) {
        const QString src = oldBase + ext;
        const QString dst = newBase + ext;
        if (QFileInfo::exists(src) && !QFileInfo::exists(dst) && isInsideLibrary(src)) {
            QDir().mkpath(nfi.absolutePath());
            QFile::rename(src, dst);
        }
    }
}

// 记录被移除时清理它遗留的同名歌词（若没有其它音频仍使用该 base）
void removeOrphanLyrics(const QString &audioPath, const QSet<QString> &activeBases)
{
    if (audioPath.isEmpty())
        return;
    const QFileInfo fi(audioPath);
    const QString base = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName();
    if (activeBases.contains(base.toLower()))
        return;
    if (!isInsideLibrary(base))
        return;
    QFile::remove(base + QStringLiteral(".lrc"));
    QFile::remove(base + QStringLiteral(".yrc"));
}

// 直接放进歌曲文件夹的新文件 → 歌曲实体（sourcePath 留空：文件本来就在库里；标题/歌手/歌词规则同导入）
bool buildLibrarySong(const QString &path, bool needHash, Song *out, QString *error)
{
    MediaDecoder::MediaInfo info;
    QString err;
    if (!MediaDecoder::inspect(path, &info, &err)) {
        if (error)
            *error = err;
        return false;
    }
    Song s;
    MediaImport::resolveTitleArtist(path, info.title, info.artist, &s.title, &s.artist);
    s.album = info.album.trimmed().isEmpty() ? QStringLiteral("本地音乐") : info.album.trimmed();
    s.source = QStringLiteral("local");
    s.durationMs = info.durationMs;
    s.neteaseId = info.neteaseId;
    s.filePath = cleanAbsPath(path);
    s.sourcePath.clear();
    const QByteArray hash = QCryptographicHash::hash(s.filePath.toUtf8(), QCryptographicHash::Sha1).toHex();
    s.id = QStringLiteral("local:") + QString::fromLatin1(hash.left(16));
    s.fileSize = QFileInfo(path).size();
    if (needHash)
        s.contentHash = fileSha1Hex(path);
    *out = s;
    return true;
}

} // namespace

namespace MediaImport {

QString musicDirectory()
{
    // 可选：用环境变量临时指定「音乐」目录（测试或多音乐库目录时用）
    const QString override = qEnvironmentVariable("SNOWAR_MUSIC_DIR").trimmed();
    if (!override.isEmpty())
        return override;
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
}

QString libraryDirectory()
{
    return AppPaths::libraryDir(); // 歌曲文件夹：<软件文件夹>/library
}

void openLibraryFolder()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(libraryDirectory()));
}

void revealInFolder(const QString &filePath)
{
    if (filePath.isEmpty())
        return;
#ifdef Q_OS_WIN
    const QString native = QDir::toNativeSeparators(QFileInfo(filePath).absoluteFilePath());
    if (QFileInfo::exists(native)) {
        QProcess::startDetached(QStringLiteral("explorer.exe"),
                                QStringList{QStringLiteral("/select,"), native});
        return;
    }
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(filePath).absolutePath()));
}

QStringList collectAudioFiles(const QStringList &paths)
{
    QStringList out;
    QSet<QString> seen;
    auto add = [&](const QString &p) {
        const QString clean = cleanAbsPath(p);
        const QString key = clean.toLower(); // Windows 路径大小写不敏感去重
        if (!seen.contains(key)) {
            seen.insert(key);
            out.append(clean);
        }
    };

    for (const QString &raw : paths) {
        if (raw.trimmed().isEmpty())
            continue;
        const QFileInfo fi(raw);
        if (fi.isFile()) {
            if (isAudioFile(fi.absoluteFilePath()))
                add(fi.absoluteFilePath());
            continue;
        }
        if (!fi.isDir())
            continue;

        // 文件夹：递归收集受支持的音频（隐藏目录 / 文件不进入）
        QStringList filters;
        const QStringList exts = MediaDecoder::supportedExtensions();
        for (const QString &ext : exts)
            filters << (QStringLiteral("*.") + ext);

        QDirIterator it(fi.absoluteFilePath(), filters,
                        QDir::Files | QDir::Readable | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        QStringList found;
        while (it.hasNext())
            found << it.next();
        std::sort(found.begin(), found.end(), [](const QString &a, const QString &b) {
            return QString::localeAwareCompare(a, b) < 0;
        });
        for (const QString &f : found)
            add(f);
    }
    return out;
}

void resolveTitleArtist(const QString &filePath, const QString &metaTitle,
                        const QString &metaArtist, QString *title, QString *artist)
{
    const QString base = QFileInfo(filePath).completeBaseName().trimmed();
    QString guessArtist;
    QString guessTitle = base;
    // 常见下载命名约定「歌手 - 歌名」
    const int sep = base.indexOf(QStringLiteral(" - "));
    if (sep > 0) {
        guessArtist = base.left(sep).trimmed();
        guessTitle = base.mid(sep + 3).trimmed();
    }

    QString t = metaTitle.trimmed();
    QString a = metaArtist.trimmed();
    if (t.isEmpty())
        t = guessTitle.isEmpty() ? base : guessTitle;
    if (a.isEmpty())
        a = guessArtist.isEmpty() ? artistPlaceholder() : guessArtist;
    if (title)
        *title = t;
    if (artist)
        *artist = a;
}

Result importFiles(Library *lib, const QStringList &files, bool skipExisting)
{
    Result r;
    if (!lib)
        return r;

    // 曲库已有本地歌曲：来源路径 → 自动扫描去重；归档路径 → 复用原有 id（不产生重复行）
    QSet<QString> knownSources;
    QHash<QString, Song> byArchived;
    const QList<Song> locals = lib->localSongs();
    for (const Song &s : locals) {
        const QString key = sourceKeyOf(s);
        if (!key.isEmpty())
            knownSources.insert(key);
        if (!s.filePath.isEmpty())
            byArchived.insert(cleanAbsPath(s.filePath).toLower(), s);
    }
    const QSet<QString> ignored = lib->ignoredSourcePaths(); // 删除过的来源：自动扫描不再导入

    QList<Song> songs;
    for (const QString &raw : files) {
        const QString abs = cleanAbsPath(raw);
        const QString key = abs.toLower();
        if (skipExisting && (knownSources.contains(key) || ignored.contains(key))) {
            ++r.skipped;
            continue;
        }
        if (!skipExisting && ignored.contains(key))
            lib->removeIgnoredSource(key); // 用户手动导入：解除“已删除忽略”

        MediaDecoder::MediaInfo info;
        QString err;
        if (!MediaDecoder::inspect(abs, &info, &err)) {
            ++r.failed;
            r.errors << QStringLiteral("%1：%2").arg(QFileInfo(abs).fileName(), err);
            continue;
        }

        Song s;
        resolveTitleArtist(abs, info.title, info.artist, &s.title, &s.artist);
        s.album = info.album.trimmed().isEmpty() ? QStringLiteral("本地音乐") : info.album.trimmed();
        s.source = QStringLiteral("local");
        s.durationMs = info.durationMs;
        s.neteaseId = info.neteaseId; // NCM 内嵌的网易云 ID，供歌词服务直接取逐字歌词
        s.sourcePath = abs;

        // 归档进歌曲文件夹（保留原始文件不动），之后播放与歌词都指向归档副本
        QString archErr;
        const QString archived = archiveAudioFile(abs, &archErr);
        if (archived.isEmpty()) {
            ++r.failed;
            r.errors << QStringLiteral("%1：%2").arg(QFileInfo(abs).fileName(), archErr);
            continue;
        }
        s.filePath = archived;
        Song srcSong = s;
        srcSong.filePath = abs; // 以源文件所在目录按「同名 / 歌名」找歌词
        archiveLyrics(srcSong, archived);
        s.fileSize = QFileInfo(archived).size();
        s.contentHash = fileSha1Hex(archived); // 内容指纹：之后在歌曲文件夹内改名/移动可保住收藏与历史

        const QString archKey = cleanAbsPath(archived).toLower();
        const auto exIt = byArchived.constFind(archKey);
        if (exIt != byArchived.constEnd()) {
            s.id = exIt.value().id; // 已归档过：沿用旧 id（含迁移前的老 id），更新元数据
            if (s.neteaseId.isEmpty())
                s.neteaseId = exIt.value().neteaseId;
        } else {
            const QByteArray hash = QCryptographicHash::hash(cleanAbsPath(archived).toUtf8(),
                                                             QCryptographicHash::Sha1).toHex();
            s.id = QStringLiteral("local:") + QString::fromLatin1(hash.left(16));
        }

        // 同一批里重复选中的同一首歌合并为一条
        bool merged = false;
        for (Song &prev : songs) {
            if (prev.id == s.id) {
                prev = s;
                merged = true;
                break;
            }
        }
        if (!merged)
            songs.append(s);
        knownSources.insert(key);
    }

    if (!songs.isEmpty()) {
        lib->upsertSongs(songs);
        r.imported = songs.size();
    }
    return r;
}

Result scanMusicLocation(Library *lib)
{
    const QString dir = musicDirectory();
    if (dir.isEmpty() || !QDir(dir).exists())
        return Result{};
    return importFiles(lib, collectAudioFiles(QStringList{dir}), true);
}

int adoptLegacyImports(Library *lib, bool notify)
{
    if (!lib)
        return 0;
    QList<Song> updated;
    const QList<Song> locals = lib->localSongs();
    for (const Song &s : locals) {
        if (s.source != QLatin1String("local"))
            continue; // 只迁移用户导入的歌曲；演示曲等自带文件不进入歌曲文件夹
        if (s.filePath.isEmpty())
            continue;
        if (isInsideLibrary(s.filePath)) {
            // 已在歌曲文件夹：补齐来源路径（旧逻辑的记录没有）
            if (s.sourcePath.isEmpty()) {
                Song ns = s;
                ns.sourcePath = s.filePath;
                updated.append(ns);
            }
            continue;
        }
        // 旧版本直接引用外部路径：复制进歌曲文件夹后把记录指向归档副本，id 不变
        if (!QFileInfo::exists(s.filePath))
            continue; // 原始文件已不在：保持原记录，播放时按现有逻辑提示找不到
        QString err;
        const QString archived = archiveAudioFile(s.filePath, &err);
        if (archived.isEmpty())
            continue;
        Song srcSong = s;
        srcSong.filePath = s.filePath; // 源目录找歌词
        archiveLyrics(srcSong, archived);
        Song ns = s;
        ns.sourcePath = s.filePath;
        ns.filePath = archived;
        ns.fileSize = QFileInfo(archived).size();
        ns.contentHash = fileSha1Hex(archived);
        updated.append(ns);
    }
    if (!updated.isEmpty())
        lib->upsertSongs(updated, notify);
    return updated.size();
}

bool removeLocalSong(Library *lib, const QString &songId)
{
    if (!lib || songId.isEmpty())
        return false;
    const Song s = lib->song(songId);
    if (s.id.isEmpty())
        return false;

    // 内置演示曲：删除程序生成的音频与同名歌词，并记录已删除（启动时不再重新生成/入库）
    if (s.source == QLatin1String("demo")) {
        if (!s.filePath.isEmpty() && isInsideDemoDir(s.filePath)) {
            const QFileInfo fi(s.filePath);
            const QString base = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName();
            QFile::remove(fi.absoluteFilePath());
            QFile::remove(base + QStringLiteral(".lrc"));
            QFile::remove(base + QStringLiteral(".yrc"));
        }
        lib->addRemovedBuiltin(s.id);
        return lib->removeSong(songId);
    }

    // 只删除歌曲文件夹里的归档副本（音频 + 同名歌词）；原始下载文件绝不动
    if (s.source == QLatin1String("local") && !s.filePath.isEmpty() && isInsideLibrary(s.filePath)) {
        const QFileInfo fi(s.filePath);
        const QString base = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName();
        QFile::remove(fi.absoluteFilePath());
        QFile::remove(base + QStringLiteral(".lrc"));
        QFile::remove(base + QStringLiteral(".yrc"));
    }
    // 记住被删除歌曲的来源路径：原始文件若仍在音乐目录里，后续自动/手动扫描都不会把它重新导入
    if (s.source == QLatin1String("local")) {
        const QString src = !s.sourcePath.isEmpty() ? s.sourcePath : s.filePath;
        if (!src.isEmpty() && !isInsideLibrary(src))
            lib->addIgnoredSource(cleanAbsPath(src).toLower());
    }
    return lib->removeSong(songId);
}

SyncResult syncLibraryAdditions(Library *lib)
{
    SyncResult r;
    if (!lib)
        return r;
    const QStringList diskFiles = collectAudioFiles(QStringList{libraryDirectory()});
    QSet<QString> diskKeys;
    for (const QString &f : diskFiles)
        diskKeys.insert(pathKey(f));

    QSet<QString> existingKeys;
    bool hasMissing = false;
    const QList<Song> locals = lib->localSongs();
    for (const Song &s : locals) {
        if (s.source != QLatin1String("local") || s.filePath.isEmpty() || !isInsideLibrary(s.filePath))
            continue;
        const QString key = pathKey(s.filePath);
        existingKeys.insert(key);
        if (!diskKeys.contains(key))
            hasMissing = true;
    }
    if (hasMissing) {
        // 有记录的音频缺失（文件名/位置变了或已删）：等切回窗口/启动/手动扫描做完整同步，
        // 避免监听把“改名/移出”误判成“新增一首歌”
        r.deferred = true;
        return r;
    }

    QList<Song> additions;
    for (const QString &path : diskFiles) {
        if (existingKeys.contains(pathKey(path)))
            continue;
        Song s;
        QString err;
        if (!buildLibrarySong(path, true, &s, &err)) {
            ++r.failed;
            r.errors << QStringLiteral("%1：%2").arg(QFileInfo(path).fileName(), err);
            continue;
        }
        additions.append(s);
        ++r.added;
        r.addedTitles << s.title;
    }
    if (!additions.isEmpty())
        lib->upsertSongs(additions); // 触发界面刷新
    return r;
}

SyncResult syncLibraryFolder(Library *lib)
{
    SyncResult r;
    if (!lib)
        return r;
    const QStringList diskFiles = collectAudioFiles(QStringList{libraryDirectory()});
    QHash<QString, QString> diskByKey; // 小写路径 → 实际路径
    QSet<QString> activeBases;
    for (const QString &f : diskFiles) {
        diskByKey.insert(pathKey(f), f);
        const QFileInfo fi(f);
        activeBases.insert((fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName()).toLower());
    }

    // 曲库中位于歌曲文件夹内的本地歌曲
    QList<Song> libSongs;
    QHash<QString, Song> existingByKey;
    const QList<Song> locals = lib->localSongs();
    for (const Song &s : locals) {
        if (s.source != QLatin1String("local") || s.filePath.isEmpty() || !isInsideLibrary(s.filePath))
            continue;
        libSongs.append(s);
        existingByKey.insert(pathKey(s.filePath), s);
    }

    QList<Song> updates; // 回填 / 改名迁移 / 新增
    // 1) 仍在文件夹里的旧记录：回填 fileSize/contentHash（旧库一次性补全，后续改名/移动才能按指纹匹配）
    for (const Song &s : libSongs) {
        const QString key = pathKey(s.filePath);
        if (!diskByKey.contains(key))
            continue;
        if (s.fileSize <= 0 || s.contentHash.isEmpty()) {
            Song ns = s;
            ns.fileSize = QFileInfo(s.filePath).size();
            ns.contentHash = fileSha1Hex(s.filePath);
            if (!ns.contentHash.isEmpty())
                updates.append(ns);
        }
    }

    // 2) 新出现文件 vs 缺失记录：按 [大小 + SHA1] 匹配改名/移动（4B）
    QStringList newPaths;
    for (auto it = diskByKey.constBegin(); it != diskByKey.constEnd(); ++it) {
        if (!existingByKey.contains(it.key()))
            newPaths.append(it.value());
    }
    std::sort(newPaths.begin(), newPaths.end(), [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(a, b) < 0;
    });

    QHash<qint64, int> missingSizes;
    QHash<QString, QList<Song>> missingByFingerprint; // "size:sha1" → 缺失记录
    for (const Song &s : libSongs) {
        if (diskByKey.contains(pathKey(s.filePath)))
            continue;
        if (s.fileSize > 0 && !s.contentHash.isEmpty()) {
            missingSizes.insert(s.fileSize, 1);
            missingByFingerprint[QStringLiteral("%1:%2").arg(s.fileSize).arg(s.contentHash)].append(s);
        }
    }

    QSet<QString> usedMissingIds;
    QStringList remainingNew;
    for (const QString &path : newPaths) {
        if (missingSizes.isEmpty()) {
            remainingNew.append(path);
            continue;
        }
        const qint64 sz = QFileInfo(path).size();
        if (!missingSizes.contains(sz)) {
            remainingNew.append(path);
            continue;
        }
        const QString hash = fileSha1Hex(path);
        const auto fpIt = missingByFingerprint.find(QStringLiteral("%1:%2").arg(sz).arg(hash));
        if (hash.isEmpty() || fpIt == missingByFingerprint.end() || fpIt.value().isEmpty()) {
            remainingNew.append(path);
            continue;
        }
        const Song old = fpIt.value().takeFirst();
        movePairedLyrics(old.filePath, path); // 顺手把成对歌词挪到新音频同名位置
        Song ns = old;
        ns.filePath = cleanAbsPath(path);
        ns.fileSize = sz;
        ns.contentHash = hash;
        updates.append(ns);
        usedMissingIds.insert(old.id);
        ++r.renamed;
        r.renamedPaths.append(qMakePair(old.id, cleanAbsPath(path)));
    }

    // 3) 仍未匹配的缺失记录 → 从曲库移除（1A）；外部来源记忽略，避免自动扫描重新导入
    for (const Song &s : libSongs) {
        if (diskByKey.contains(pathKey(s.filePath)) || usedMissingIds.contains(s.id))
            continue;
        const QString src = !s.sourcePath.isEmpty() ? s.sourcePath : s.filePath;
        if (!src.isEmpty() && !isInsideLibrary(src))
            lib->addIgnoredSource(cleanAbsPath(src).toLower());
        removeOrphanLyrics(s.filePath, activeBases);
        lib->removeSong(s.id);
        ++r.removed;
        r.removedIds << s.id;
        r.removedTitles << s.title;
    }

    // 4) 剩余新文件 → 直接入库（用户拖进歌曲文件夹的歌）
    for (const QString &path : remainingNew) {
        Song s;
        QString err;
        if (!buildLibrarySong(path, true, &s, &err)) {
            ++r.failed;
            r.errors << QStringLiteral("%1：%2").arg(QFileInfo(path).fileName(), err);
            continue;
        }
        updates.append(s);
        ++r.added;
        r.addedTitles << s.title;
    }

    if (!updates.isEmpty())
        lib->upsertSongs(updates, r.added > 0 || r.renamed > 0);
    return r;
}

} // namespace MediaImport
