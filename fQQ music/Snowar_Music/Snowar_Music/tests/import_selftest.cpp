// 本地音频导入模块自测（MediaImport）
// 覆盖：歌名/歌手推断、文件夹收集、归档到歌曲文件夹、歌词归档、自动扫描跳过、
//       旧版记录迁移、删除（只删归档副本、不动原始文件）
// 用法：Snowar_ImportSelftest [<任意 mp3 路径> [<任意 ncm 路径>]]
#include "AppPaths.h"
#include "Library.h"
#include "MediaImport.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const QString &name, const QString &detail = QString())
{
    QTextStream out(stdout);
    if (cond) {
        ++g_pass;
        out << "[PASS] " << name << "\n";
    } else {
        ++g_fail;
        out << "[FAIL] " << name << (detail.isEmpty() ? QString() : QStringLiteral("  -- ") + detail) << "\n";
    }
}

static void putU32(QByteArray &b, quint32 v)
{
    for (int i = 0; i < 4; ++i)
        b.append(char((v >> (8 * i)) & 0xFF));
}

static void putU16(QByteArray &b, quint16 v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
}

// 生成 16 位 PCM 单声道静音 WAV，用于导入链路验证
static QByteArray makeWav(int sampleRate = 8000, int ms = 300)
{
    const quint32 frames = quint32(sampleRate) * quint32(ms) / 1000;
    const quint32 dataBytes = frames * 2;
    QByteArray b;
    b.append("RIFF");
    putU32(b, 36 + dataBytes);
    b.append("WAVE");
    b.append("fmt ");
    putU32(b, 16);
    putU16(b, 1); // PCM
    putU16(b, 1); // 单声道
    putU32(b, quint32(sampleRate));
    putU32(b, quint32(sampleRate) * 2);
    putU16(b, 2); // blockAlign
    putU16(b, 16);
    b.append("data");
    putU32(b, dataBytes);
    b.append(QByteArray(int(dataBytes), '\0'));
    return b;
}

static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(data);
}

static QString copyFile(const QString &src, const QString &dst)
{
    QFile::remove(dst);
    if (!QFile::copy(src, dst))
        return QString();
    return dst;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    // 自测使用独立的数据根（SNOWAR_DATA_DIR）：不碰正式软件文件夹、也不写 AppData
    app.setOrganizationName(QStringLiteral("SnowarSelfTest"));
    app.setApplicationName(QStringLiteral("SnowarImportSelftest"));
    const QString sandboxData = QDir::tempPath() + QStringLiteral("/snowar_import_selftest_data");
    QDir(sandboxData).removeRecursively();
    qputenv("SNOWAR_DATA_DIR", sandboxData.toUtf8());
    check(MediaImport::libraryDirectory() == QDir::cleanPath(sandboxData + QStringLiteral("/library")),
          QStringLiteral("SNOWAR_DATA_DIR 可指定数据根，歌曲文件夹随之定位"),
          MediaImport::libraryDirectory());

    QTextStream out(stdout);
    out.setEncoding(QStringConverter::Utf8);

    // ---------- 1. 歌名 / 歌手推断 ----------
    {
        QString t, a;
        MediaImport::resolveTitleArtist(QStringLiteral("C:/music/周杰伦 - 晴天.mp3"),
                                        QString(), QString(), &t, &a);
        check(t == QStringLiteral("晴天") && a == QStringLiteral("周杰伦"),
              QStringLiteral("文件名「歌手 - 歌名」拆分"), t + QStringLiteral(" / ") + a);

        MediaImport::resolveTitleArtist(QStringLiteral("E:/x/Maggie_麦吉 - 为你诞生的宇宙.ncm"),
                                        QStringLiteral("为你诞生的宇宙"), QStringLiteral("Maggie_麦吉"), &t, &a);
        check(t == QStringLiteral("为你诞生的宇宙") && a == QStringLiteral("Maggie_麦吉"),
              QStringLiteral("内嵌标签优先于文件名"));

        MediaImport::resolveTitleArtist(QStringLiteral("C:/music/plain.wav"),
                                        QString(), QString(), &t, &a);
        check(t == QStringLiteral("plain") && a == QStringLiteral("本地导入"),
              QStringLiteral("无分隔符时用文件名与占位歌手"), t + QStringLiteral(" / ") + a);

        MediaImport::resolveTitleArtist(QStringLiteral("C:/music/A - B - C.flac"),
                                        QStringLiteral("真实标题"), QString(), &t, &a);
        check(t == QStringLiteral("真实标题") && a == QStringLiteral("A"),
              QStringLiteral("有标签标题、缺歌手时歌手取文件名前缀"), t + QStringLiteral(" / ") + a);
    }

    const QString root = QDir::tempPath() + QStringLiteral("/snowar_import_test");
    QDir(root).removeRecursively();
    QDir().mkpath(root);
    const QString libDir = MediaImport::libraryDirectory();

    // ---------- 2. collectAudioFiles：文件夹递归、过滤非音频、去重排序 ----------
    {
        const QString wav1 = root + QStringLiteral("/scan/a.wav");
        const QString mp3 = root + QStringLiteral("/scan/sub/周杰伦 - 晴天.mp3");
        const QString txt = root + QStringLiteral("/scan/readme.txt");
        const QString lrc = root + QStringLiteral("/scan/sub/晴天.lrc");
        writeFile(wav1, "x");
        writeFile(mp3, "x");
        writeFile(txt, "x");
        writeFile(lrc, "x");

        const QStringList files = MediaImport::collectAudioFiles(
            QStringList{root + QStringLiteral("/scan"), root + QStringLiteral("/scan/a.wav")});
        check(files.size() == 2, QStringLiteral("文件夹递归收集音频并去重（忽略 .txt/.lrc）"),
              QString::number(files.size()));
        if (files.size() == 2) {
            check(files.at(0).endsWith(QStringLiteral("/scan/a.wav"))
                      && files.at(1).endsWith(QStringLiteral("/sub/周杰伦 - 晴天.mp3")),
                  QStringLiteral("收集结果按名称排序"), files.join(QStringLiteral(" | ")));
        }
    }

    // ---------- 3. importFiles：归档到歌曲文件夹 + 歌词随行 + 失败明细 ----------
    Library lib;
    const QString dbPath = root + QStringLiteral("/import_test.db");
    QString dbErr;
    check(lib.open(dbPath, &dbErr), QStringLiteral("打开临时曲库数据库"), dbErr);

    const QString songWav = root + QStringLiteral("/music/歌手甲 - 测试歌曲.wav");
    writeFile(songWav, makeWav(8000, 300));
    const QString badMp3 = root + QStringLiteral("/music/损坏.mp3");
    writeFile(badMp3, QByteArray("this is not an mp3 file at all", 30));
    // 与音频不同名的歌词：按歌名匹配后应一并归档为「归档音频同名 .lrc」
    const QString srcLrc = root + QStringLiteral("/music/测试歌曲.lrc");
    writeFile(srcLrc, "[00:01.00]第一句\n");
    const QString archivedWav = QDir::cleanPath(libDir + QStringLiteral("/歌手甲 - 测试歌曲.wav"));
    const QString archivedLrc = QDir::cleanPath(libDir + QStringLiteral("/歌手甲 - 测试歌曲.lrc"));

    {
        const MediaImport::Result r = MediaImport::importFiles(&lib, QStringList{songWav, badMp3}, false);
        check(r.imported == 1 && r.failed == 1 && r.errors.size() == 1,
              QStringLiteral("导入 1 个 WAV 成功、1 个损坏 MP3 记入失败"),
              QStringLiteral("imported=%1 failed=%2").arg(r.imported).arg(r.failed));
        if (!r.errors.isEmpty())
            check(r.errors.first().contains(QStringLiteral("损坏.mp3")),
                  QStringLiteral("失败明细包含文件名"), r.errors.first());

        const QList<Song> locals = lib.localSongs();
        check(locals.size() == 1, QStringLiteral("曲库里只有 1 首本地歌曲"), QString::number(locals.size()));
        if (!locals.isEmpty()) {
            const Song &s = locals.first();
            check(s.title == QStringLiteral("测试歌曲") && s.artist == QStringLiteral("歌手甲"),
                  QStringLiteral("导入歌曲按文件名解析歌名/歌手"),
                  s.title + QStringLiteral(" / ") + s.artist);
            check(s.durationMs >= 280 && s.durationMs <= 320,
                  QStringLiteral("导入探测到正确时长（300ms 左右）"), QString::number(s.durationMs));
            check(s.source == QStringLiteral("local") && s.album == QStringLiteral("本地音乐")
                      && s.id.startsWith(QStringLiteral("local:")),
                  QStringLiteral("来源/专辑/ID 约定"));
            check(s.filePath == archivedWav && QFileInfo::exists(archivedWav),
                  QStringLiteral("音频复制归档到歌曲文件夹并指向归档副本"), s.filePath);
            check(s.sourcePath == QDir::cleanPath(songWav),
                  QStringLiteral("记录导入来源路径 sourcePath"), s.sourcePath);
            check(QFileInfo::exists(archivedLrc),
                  QStringLiteral("不同名歌词按歌名匹配后归档为「归档音频同名 .lrc」"), archivedLrc);
            check(QFileInfo::exists(songWav) && QFileInfo::exists(srcLrc),
                  QStringLiteral("导入只复制，不移动/不删除原始文件与原始歌词"));
            check(!s.contentHash.isEmpty() && s.fileSize == QFileInfo(archivedWav).size(),
                  QStringLiteral("导入写入内容指纹 SHA1 与文件大小（供改名匹配）"),
                  QStringLiteral("size=%1 hashLen=%2").arg(s.fileSize).arg(s.contentHash.size()));
        }
    }

    // ---------- 4. skipExisting 与重复导入不产生重复歌曲 ----------
    {
        const QString newWav = root + QStringLiteral("/music/新歌.wav");
        writeFile(newWav, makeWav(8000, 200));
        const MediaImport::Result r = MediaImport::importFiles(&lib, QStringList{songWav, newWav}, true);
        check(r.imported == 1 && r.skipped == 1 && r.failed == 0,
              QStringLiteral("skipExisting=true 时按来源路径跳过已有、只导入新文件"),
              QStringLiteral("imported=%1 skipped=%2").arg(r.imported).arg(r.skipped));
        check(lib.localSongs().size() == 2, QStringLiteral("曲库本地歌曲数量变为 2"),
              QString::number(lib.localSongs().size()));

        const MediaImport::Result r2 = MediaImport::importFiles(&lib, QStringList{songWav, newWav}, true);
        check(r2.imported == 0 && r2.skipped == 2, QStringLiteral("重复扫描不会重复导入"),
              QStringLiteral("imported=%1 skipped=%2").arg(r2.imported).arg(r2.skipped));

        // 手动重复导入同一来源（skipExisting=false）：复用归档副本与原 id，不新增行
        const MediaImport::Result r3 = MediaImport::importFiles(&lib, QStringList{songWav}, false);
        check(r3.imported == 1 && lib.localSongs().size() == 2,
              QStringLiteral("重复导入同一来源不产生重复歌曲（复用归档副本与原 id）"),
              QStringLiteral("imported=%1 total=%2").arg(r3.imported).arg(lib.localSongs().size()));
    }

    // ---------- 5. 旧版记录迁移（外部路径 → 歌曲文件夹） ----------
    const QString extWav = root + QStringLiteral("/external/旧版导入歌曲.wav");
    {
        writeFile(extWav, makeWav(8000, 250));
        Song legacy;
        legacy.id = QStringLiteral("local:legacy0001");
        legacy.title = QStringLiteral("旧版导入歌曲");
        legacy.artist = QStringLiteral("旧歌手");
        legacy.album = QStringLiteral("本地音乐");
        legacy.filePath = QDir::cleanPath(extWav);
        legacy.source = QStringLiteral("local");
        legacy.durationMs = 250;
        lib.upsertSongs(QList<Song>{legacy}, false);
        check(lib.localSongs().size() == 3, QStringLiteral("插入旧版记录后本地歌曲为 3"),
              QString::number(lib.localSongs().size()));

        const int adopted = MediaImport::adoptLegacyImports(&lib, false);
        check(adopted == 1, QStringLiteral("adoptLegacyImports 迁移 1 首旧版记录"), QString::number(adopted));
        const Song migrated = lib.song(QStringLiteral("local:legacy0001"));
        check(migrated.id == QStringLiteral("local:legacy0001")
                  && migrated.filePath == QDir::cleanPath(libDir + QStringLiteral("/旧版导入歌曲.wav"))
                  && QFileInfo::exists(migrated.filePath)
                  && migrated.sourcePath == QDir::cleanPath(extWav),
              QStringLiteral("迁移后保留原 id（收藏/历史不丢）、指向归档副本并记录来源"),
              migrated.filePath + QStringLiteral(" | ") + migrated.sourcePath);
        check(QFileInfo::exists(extWav), QStringLiteral("迁移只复制，原始文件保留"));
        check(MediaImport::adoptLegacyImports(&lib, false) == 0,
              QStringLiteral("迁移具备幂等性（再次启动不重复迁移）"));

        // 非 local 来源（演示曲 / 在线歌曲）即使指向外部路径也不应被迁移复制
        Song demo;
        demo.id = QStringLiteral("demo:sample");
        demo.title = QStringLiteral("演示曲样本");
        demo.filePath = QDir::cleanPath(extWav);
        demo.source = QStringLiteral("demo");
        lib.upsertSongs(QList<Song>{demo}, false);
        const int adopted2 = MediaImport::adoptLegacyImports(&lib, false);
        check(adopted2 == 0 && lib.song(demo.id).filePath == QDir::cleanPath(extWav),
              QStringLiteral("非 local 来源（演示曲等）不会被迁移进歌曲文件夹"),
              QStringLiteral("adopted=%1 filePath=%2").arg(adopted2).arg(lib.song(demo.id).filePath));
        lib.removeSong(demo.id);
    }

    // ---------- 6. 删除：只删归档副本与同名歌词，绝不动原始文件 ----------
    {
        QString testSongId;
        for (const Song &s : lib.localSongs()) {
            if (s.title == QStringLiteral("测试歌曲"))
                testSongId = s.id;
        }
        check(!testSongId.isEmpty(), QStringLiteral("找到待删除的测试歌曲"));
        const bool removed = MediaImport::removeLocalSong(&lib, testSongId);
        check(removed && lib.song(testSongId).id.isEmpty(),
              QStringLiteral("removeLocalSong 从曲库删除歌曲记录"));
        check(!QFileInfo::exists(archivedWav) && !QFileInfo::exists(archivedLrc),
              QStringLiteral("归档音频与归档歌词一并删除"));
        check(QFileInfo::exists(songWav) && QFileInfo::exists(srcLrc),
              QStringLiteral("删除不触碰原始文件与原始歌词"));

        // 删除后记住来源路径：自动扫描不会把原始文件重新导入
        const QString srcKey = QDir::cleanPath(songWav).toLower();
        check(lib.ignoredSourcePaths().contains(srcKey),
              QStringLiteral("删除后来源路径记入忽略表"));
        const MediaImport::Result rIgnored = MediaImport::importFiles(&lib, QStringList{songWav}, true);
        check(rIgnored.imported == 0 && rIgnored.skipped == 1,
              QStringLiteral("自动扫描忽略已删除歌曲的来源文件"),
              QStringLiteral("imported=%1 skipped=%2").arg(rIgnored.imported).arg(rIgnored.skipped));
        // 手动导入（对话框/拖拽）解除忽略并重新归档
        const MediaImport::Result rManual = MediaImport::importFiles(&lib, QStringList{songWav}, false);
        check(rManual.imported == 1 && !lib.ignoredSourcePaths().contains(srcKey)
                  && QFileInfo::exists(archivedWav) && QFileInfo::exists(archivedLrc),
              QStringLiteral("手动重新导入解除忽略并恢复归档音频与歌词"),
              QStringLiteral("imported=%1 ignored=%2").arg(rManual.imported).arg(lib.ignoredSourcePaths().size()));

        // 删除仍指向外部路径的旧记录：只删记录，绝不删除外部文件
        Song legacyExternal;
        legacyExternal.id = QStringLiteral("local:extern0001");
        legacyExternal.title = QStringLiteral("外部路径歌曲");
        legacyExternal.filePath = QDir::cleanPath(extWav);
        legacyExternal.source = QStringLiteral("local");
        lib.upsertSongs(QList<Song>{legacyExternal}, false);
        check(MediaImport::removeLocalSong(&lib, legacyExternal.id),
              QStringLiteral("删除指向外部路径的旧记录"));
        check(QFileInfo::exists(extWav), QStringLiteral("外部路径的原文件绝不被删除"));
    }

    // ---------- 6b. 内置演示曲也可删除：删生成文件 + 记住已删除 id（下次启动不重建） ----------
    {
        const QString demoDir = AppPaths::demoDir();
        const QString demoWav = demoDir + QStringLiteral("/track_01.wav");
        const QString demoLrc = demoDir + QStringLiteral("/track_01.lrc");
        const QString demoYrc = demoDir + QStringLiteral("/track_01.yrc");
        writeFile(demoWav, makeWav(8000, 200));
        writeFile(demoLrc, "[00:01.00]演示歌词\n");
        writeFile(demoYrc, "[1000,1000](1000,1000,0)演示(2000,0,0)\n");

        Song demo;
        demo.id = QStringLiteral("demo:01");
        demo.title = QStringLiteral("初雪");
        demo.artist = QStringLiteral("Snowar");
        demo.filePath = QDir::cleanPath(demoWav);
        demo.source = QStringLiteral("demo");
        lib.upsertSongs(QList<Song>{demo}, false);

        check(MediaImport::removeLocalSong(&lib, demo.id) && lib.song(demo.id).id.isEmpty(),
              QStringLiteral("removeLocalSong 可删除内置演示曲记录"));
        check(!QFileInfo::exists(demoWav) && !QFileInfo::exists(demoLrc) && !QFileInfo::exists(demoYrc),
              QStringLiteral("演示曲的生成音频与 .lrc/.yrc 一并删除"));
        check(lib.removedBuiltinIds().contains(QStringLiteral("demo:01"))
                  && lib.removedBuiltinIds().size() == 1,
              QStringLiteral("已删除演示曲 id 仅记入 removed_builtin（启动时 ensureLibrary 跳过）"));
        check(!lib.ignoredSourcePaths().contains(QDir::cleanPath(demoWav).toLower()),
              QStringLiteral("演示曲删除不会写入 ignored_sources"));
    }

    // ---------- 6c. 歌曲文件夹同步：拖入即入库、内容指纹改名保 id/收藏、移出删除（1A/4B/3C） ----------
    {
        const QString libDir = MediaImport::libraryDirectory();

        // 基线：曲库记录与文件夹一致；迁移来的旧记录也已回填内容指纹
        const MediaImport::SyncResult base = MediaImport::syncLibraryFolder(&lib);
        check(base.added == 0 && base.renamed == 0 && base.removed == 0 && base.failed == 0,
              QStringLiteral("文件夹同步基线：无新增/改名/移除"),
              QStringLiteral("add=%1 ren=%2 rm=%3 fail=%4")
                  .arg(base.added).arg(base.renamed).arg(base.removed).arg(base.failed));
        QString migratedHash;
        for (const Song &s : lib.localSongs()) {
            if (s.title == QStringLiteral("旧版导入歌曲"))
                migratedHash = s.contentHash;
        }
        check(!migratedHash.isEmpty(), QStringLiteral("迁移的旧记录回填了内容指纹（后续改名可匹配）"));

        // 直接拖进歌曲文件夹的新音频 → 自动入库
        const QString droppedPath = libDir + QStringLiteral("/歌手乙 - 直接拖入.wav");
        writeFile(droppedPath, makeWav(8000, 260));
        MediaImport::SyncResult r = MediaImport::syncLibraryFolder(&lib);
        check(r.added == 1 && r.renamed == 0 && r.removed == 0
                  && r.addedTitles.contains(QStringLiteral("直接拖入")),
              QStringLiteral("直接放进歌曲文件夹的音频自动入库（歌名/歌手按文件名解析）"),
              QStringLiteral("add=%1 titles=%2").arg(r.added).arg(r.addedTitles.join('/')));
        Song dropped;
        for (const Song &s : lib.localSongs()) {
            if (s.filePath == QDir::cleanPath(droppedPath))
                dropped = s;
        }
        check(dropped.id.startsWith(QStringLiteral("local:")) && dropped.title == QStringLiteral("直接拖入")
                  && dropped.artist == QStringLiteral("歌手乙") && dropped.sourcePath.isEmpty()
                  && dropped.fileSize == QFileInfo(droppedPath).size() && !dropped.contentHash.isEmpty(),
              QStringLiteral("入库字段：标题/歌手/空来源/文件大小/内容指纹"),
              dropped.title + QStringLiteral(" / ") + dropped.artist);
        check(MediaImport::syncLibraryFolder(&lib).added == 0,
              QStringLiteral("再次同步不重复入库"));
        const QString droppedHash = dropped.contentHash;
        const QString droppedId = dropped.id;
        lib.toggleFavorite(droppedId); // 收藏，验证改名后不断链

        // 文件夹内改名 + 移入子文件夹（同时留下旧位置的同名歌词）→ 内容指纹匹配为“移动”
        writeFile(libDir + QStringLiteral("/歌手乙 - 直接拖入.lrc"), "[00:01.00]整理歌词\n");
        const QString movedDir = libDir + QStringLiteral("/怀旧分类");
        QDir().mkpath(movedDir);
        const QString movedPath = movedDir + QStringLiteral("/歌手乙 - 新名字.wav");
        QFile::rename(droppedPath, movedPath);
        r = MediaImport::syncLibraryFolder(&lib);
        check(r.renamed == 1 && r.added == 0 && r.removed == 0
                  && r.renamedPaths.size() == 1 && r.renamedPaths.first().first == droppedId
                  && r.renamedPaths.first().second == QDir::cleanPath(movedPath),
              QStringLiteral("改名/移入子文件夹按内容指纹匹配为移动（不是新增）"),
              QStringLiteral("ren=%1 add=%2 rm=%3").arg(r.renamed).arg(r.added).arg(r.removed));
        const Song moved = lib.song(droppedId);
        check(moved.filePath == QDir::cleanPath(movedPath) && moved.contentHash == droppedHash
                  && moved.title == QStringLiteral("直接拖入") && lib.isFavorite(droppedId),
              QStringLiteral("改名后 id / 收藏 / 标题保留，仅路径与指纹更新"), moved.filePath);
        check(QFileInfo::exists(movedDir + QStringLiteral("/歌手乙 - 新名字.lrc"))
                  && !QFileInfo::exists(libDir + QStringLiteral("/歌手乙 - 直接拖入.lrc")),
              QStringLiteral("改名时成对歌词 .lrc 随之挪到新音频同名位置"));

        // 资源管理器里删除音频（歌词先留着）→ 1A 移除记录 + 清理孤儿歌词 + 清理收藏
        QFile::remove(movedPath);
        r = MediaImport::syncLibraryFolder(&lib);
        check(r.removed == 1 && r.removedIds.contains(droppedId) && r.added == 0 && r.renamed == 0,
              QStringLiteral("文件夹里删掉音频 → 自动移除曲库记录（1A）"),
              QStringLiteral("rm=%1 add=%2 ren=%3").arg(r.removed).arg(r.added).arg(r.renamed));
        check(lib.song(droppedId).id.isEmpty() && !lib.isFavorite(droppedId),
              QStringLiteral("移除后记录与收藏一并清除"));
        check(!QFileInfo::exists(movedDir + QStringLiteral("/歌手乙 - 新名字.lrc")),
              QStringLiteral("移除后同名遗留歌词一并清理"));

        // 3C 实时新增通道：只做新增；有缺失记录时 deferred
        const QString livePath = libDir + QStringLiteral("/监听新增.wav");
        writeFile(livePath, makeWav(8000, 240));
        r = MediaImport::syncLibraryAdditions(&lib);
        check(r.added == 1 && !r.deferred && r.addedTitles.contains(QStringLiteral("监听新增")),
              QStringLiteral("syncLibraryAdditions 实时入库新增文件"),
              QStringLiteral("add=%1 deferred=%2").arg(r.added).arg(r.deferred));
        check(MediaImport::syncLibraryAdditions(&lib).added == 0,
              QStringLiteral("实时新增不重复入库"));

        // 模拟：已有歌曲被移出/改名（记录暂缺失）+ 同时放入新歌 → 实时通道 deferred，不误当新增
        const QString outDir = root + QStringLiteral("/outside");
        QDir().mkpath(outDir);
        QString movedOutId;
        QString movedOutSrc;
        for (const Song &s : lib.localSongs()) {
            if (s.title == QStringLiteral("新歌")) {
                movedOutId = s.id;
                movedOutSrc = s.sourcePath;
            }
        }
        const QString movedOutDst = outDir + QStringLiteral("/新歌.wav");
        QFile::rename(libDir + QStringLiteral("/新歌.wav"), movedOutDst);
        const QString anotherPath = libDir + QStringLiteral("/另一首新歌.wav");
        writeFile(anotherPath, makeWav(8000, 210));
        r = MediaImport::syncLibraryAdditions(&lib);
        check(r.deferred && r.added == 0 && !movedOutId.isEmpty() && lib.song(movedOutId).id == movedOutId,
              QStringLiteral("实时通道发现缺失记录时 deferred（不把改名/移出误判为新增）"),
              QStringLiteral("deferred=%1 add=%2").arg(r.deferred).arg(r.added));
        r = MediaImport::syncLibraryFolder(&lib);
        check(r.removed == 1 && r.added == 1 && r.renamed == 0
                  && r.removedIds.contains(movedOutId) && r.addedTitles.contains(QStringLiteral("另一首新歌")),
              QStringLiteral("完整同步：移出的移除、同时放入的新歌正常入库"),
              QStringLiteral("rm=%1 add=%2 ren=%3").arg(r.removed).arg(r.added).arg(r.renamed));
        check(!movedOutSrc.isEmpty()
                  && lib.ignoredSourcePaths().contains(QDir::cleanPath(movedOutSrc).toLower()),
              QStringLiteral("移出的歌曲来源记入忽略表（防自动扫描再导入）"));
        check(QFileInfo::exists(movedOutDst), QStringLiteral("移出到文件夹外的文件本身不被删除"));
    }

    // ---------- 6d. 多分类收藏：多对多 / 未分类即未收藏 / 右键归类 / 删除分类联动 ----------
    {
        // 找两首不同的测试歌曲（避免依赖特定曲目）
        QString favId, favId2;
        for (const Song &s : lib.allSongs()) {
            if (favId.isEmpty())
                favId = s.id;
            else if (favId2.isEmpty() && s.id != favId)
                favId2 = s.id;
        }
        check(!favId.isEmpty() && !favId2.isEmpty(), QStringLiteral("找到两首用于多分类测试的歌曲"));
        if (!favId.isEmpty() && !favId2.isEmpty()) {
            // 确保起点两首均未收藏
            if (lib.isFavorite(favId))
                lib.toggleFavorite(favId);
            if (lib.isFavorite(favId2))
                lib.toggleFavorite(favId2);
            check(!lib.isFavorite(favId) && !lib.isFavorite(favId2),
                  QStringLiteral("初始未收藏：不属于任何分类即为未收藏"));

            QString err;
            const int c1 = lib.addFavoriteCategory(QStringLiteral("学习"), &err);
            const int c2 = lib.addFavoriteCategory(QStringLiteral(" 深夜 "), &err);
            check(c1 > 0 && c2 > 0 && c2 != c1, QStringLiteral("创建自定义分类（自动 trim）"));
            err.clear();
            const int cStudy = lib.addFavoriteCategory(QStringLiteral("Study"), &err);
            check(cStudy > 0
                      && lib.addFavoriteCategory(QStringLiteral("学习"), &err) == 0
                      && lib.addFavoriteCategory(QStringLiteral("study"), &err) == 0
                      && lib.addFavoriteCategory(QStringLiteral("   "), &err) == 0,
                  QStringLiteral("重名/大小写重名/空白分类名均被拒绝"));
            lib.deleteFavoriteCategory(cStudy);

            // 未收藏的歌直接选择目标分类 → 自动完成收藏并归入该分类（无需先点爱心）
            bool already = false;
            check(lib.assignFavoriteCategory(favId, c1, &already) && !already
                      && lib.isFavorite(favId)
                      && lib.favoriteCategoriesOf(favId) == QSet<int>{c1}
                      && lib.favoriteSongs(c1).size() == 1,
                  QStringLiteral("未收藏歌直接选分类即完成收藏与归类"));

            // 重复归类幂等
            check(lib.assignFavoriteCategory(favId, c1, &already) && already
                      && lib.favoriteCategoriesOf(favId).size() == 1
                      && lib.favoriteSongs(c1).size() == 1
                      && lib.favoriteSongs(-1).size() == 1,
                  QStringLiteral("重复归类幂等：不产生重复记录、数量不膨胀"));

            // 多分类并存：一首歌同时加入第二个分类
            check(lib.assignFavoriteCategory(favId, c2, &already) && !already
                      && lib.favoriteCategoriesOf(favId) == (QSet<int>{c1, c2})
                      && lib.favoriteSongs(c1).size() == 1
                      && lib.favoriteSongs(c2).size() == 1
                      && lib.favoriteSongs(-1).size() == 1,
                  QStringLiteral("一首歌可同时属于多个分类，两个筛选中都能找到"));

            // 多选归属接口 & 空集合取消收藏
            check(lib.setFavoriteCategories(favId2, {c1}) && lib.isFavorite(favId2)
                      && lib.favoriteCategoriesOf(favId2) == QSet<int>{c1},
                  QStringLiteral("第二首歌归入 c1（多选接口）"));
            check(lib.setFavoriteCategories(favId2, {c1, c2}) && lib.favoriteCategoriesOf(favId2) == (QSet<int>{c1, c2}),
                  QStringLiteral("多选接口一次提交多个分类"));
            check(lib.setFavoriteCategories(favId2, {}) && !lib.isFavorite(favId2)
                      && lib.favoriteSongs(-1).size() == 1,
                  QStringLiteral("多选清空所有分类 → 自动取消收藏并从全部收藏移除"));

            // 删除分类核心规则：favId 同时属 c1,c2；favId2 仅属 c1
            lib.setFavoriteCategories(favId2, {c1});
            check(lib.favoriteIds().size() == 2, QStringLiteral("删分类前有两首收藏歌"));
            check(lib.deleteFavoriteCategory(c1), QStringLiteral("执行删除分类 c1"));
            check(lib.favoriteCategoryName(c1).isEmpty()
                      && lib.isFavorite(favId)
                      && lib.favoriteCategoriesOf(favId) == QSet<int>{c2}
                      && lib.favoriteSongs(c2).size() == 1
                      && !lib.isFavorite(favId2)
                      && lib.favoriteSongs(-1).size() == 1,
                  QStringLiteral("删除分类：仍属 c2 的歌保留收藏；仅属 c1 的歌自动取消收藏"));

            // 空分类处理 + 分类计数准确
            const int emptyC = lib.addFavoriteCategory(QStringLiteral("空抽屉"), &err);
            bool emptyCountOk = false;
            for (const FavoriteCategory &c : lib.favoriteCategories())
                if (c.id == emptyC)
                    emptyCountOk = (c.count == 0);
            check(emptyC > 0 && emptyCountOk && lib.favoriteSongs(emptyC).isEmpty()
                      && lib.favoriteIds().size() == 1,
                  QStringLiteral("空分类：计数为 0、筛选为空、不影响其他歌收藏"));

            // 普通爱心 toggleFavorite 兼容性（与现有收藏交互一致）：
            // 取消收藏 → 清空全部分类；再点爱心 → 进入「未分类」（category_id=0）
            check(lib.toggleFavorite(favId) == false && lib.favoriteCategoriesOf(favId).isEmpty(),
                  QStringLiteral("点爱心取消收藏：清空所有分类归属"));
            check(lib.toggleFavorite(favId) == true
                      && lib.isFavorite(favId)
                      && lib.favoriteCategoriesOf(favId) == QSet<int>{0}
                      && lib.unassignedFavoriteCount() == 1
                      && lib.favoriteSongs(0).size() == 1,
                  QStringLiteral("点爱心收藏：默认进未分类，可在未分类筛选中找到"));

            // 仅属于未分类的歌点分类移入 → 顺带移出未分类
            lib.assignFavoriteCategory(favId, c2);
            check(lib.favoriteCategoriesOf(favId) == QSet<int>{c2} && lib.unassignedFavoriteCount() == 0,
                  QStringLiteral("从未分类移入自定义分类：自动移出未分类分组"));

            // 移除单个分类：未移空时保留收藏，移空时取消收藏
            bool removedLast = false;
            lib.assignFavoriteCategory(favId, emptyC);
            lib.removeFavoriteCategoryMember(favId, c2, &removedLast);
            check(!removedLast && lib.isFavorite(favId)
                      && lib.favoriteCategoriesOf(favId) == QSet<int>{emptyC},
                  QStringLiteral("移除其中一个分类：仍属其他分类，保留收藏"));
            lib.removeFavoriteCategoryMember(favId, emptyC, &removedLast);
            check(removedLast && !lib.isFavorite(favId) && lib.favoriteSongs(-1).isEmpty(),
                  QStringLiteral("移除最后一个分类：不再属于任何分类，自动取消收藏"));

            // 重命名分类保留归属
            lib.assignFavoriteCategory(favId2, emptyC);
            lib.renameFavoriteCategory(emptyC, QStringLiteral("晨跑"), &err);
            check(lib.favoriteCategoryName(emptyC) == QStringLiteral("晨跑")
                      && lib.favoriteCategoriesOf(favId2).contains(emptyC),
                  QStringLiteral("重命名分类：id 与歌曲归属不变"));

            // 清理测试数据，不污染后续用例
            lib.deleteFavoriteCategory(emptyC);
            check(lib.favoriteIds().isEmpty(), QStringLiteral("测试结束清理后收藏列表干净"));
        }
    }

    // ---------- 7. 可选：真实 MP3 / NCM 导入 ----------
    if (argc >= 2) {
        const QString srcMp3 = QString::fromLocal8Bit(argv[1]);
        if (QFileInfo::exists(srcMp3)) {
            const QString mp3Path = copyFile(srcMp3, root + QStringLiteral("/music/周杰伦 - 晴天.mp3"));
            const MediaImport::Result r = MediaImport::importFiles(&lib, QStringList{mp3Path}, false);
            check(r.imported == 1 && r.failed == 0, QStringLiteral("导入真实 MP3 成功"),
                  r.errors.join(QStringLiteral(" | ")));
            Song imported;
            for (const Song &s : lib.localSongs()) {
                if (s.sourcePath == QDir::cleanPath(mp3Path))
                    imported = s;
            }
            check(imported.title == QStringLiteral("晴天") && imported.artist == QStringLiteral("周杰伦")
                      && imported.durationMs > 0
                      && QFileInfo::exists(imported.filePath)
                      && QFileInfo(imported.filePath).absolutePath() == libDir,
                  QStringLiteral("MP3 按「歌手 - 歌名」命名、探测时长并归档到歌曲文件夹"),
                  QStringLiteral("%1 / %2 / %3ms / %4")
                      .arg(imported.title, imported.artist).arg(imported.durationMs).arg(imported.filePath));
        } else {
            out << "[SKIP] 无法打开提供的 mp3 样本\n";
        }
    }
    if (argc >= 3) {
        const QString srcNcm = QString::fromLocal8Bit(argv[2]);
        if (QFileInfo::exists(srcNcm)) {
            const QString ncmPath = copyFile(srcNcm, root + QStringLiteral("/music/Maggie_麦吉 - 为你诞生的宇宙.ncm"));
            const MediaImport::Result r = MediaImport::importFiles(&lib, QStringList{ncmPath}, false);
            check(r.imported == 1 && r.failed == 0, QStringLiteral("导入真实 NCM 成功"),
                  r.errors.join(QStringLiteral(" | ")));
            Song imported;
            for (const Song &s : lib.localSongs()) {
                if (s.sourcePath == QDir::cleanPath(ncmPath))
                    imported = s;
            }
            check(imported.title == QStringLiteral("为你诞生的宇宙")
                      && imported.artist == QStringLiteral("Maggie_麦吉")
                      && imported.album == QStringLiteral("星之彼端")
                      && !imported.neteaseId.isEmpty() && imported.durationMs > 180000
                      && QFileInfo::exists(imported.filePath)
                      && QFileInfo(imported.filePath).absolutePath() == libDir,
                  QStringLiteral("NCM 元数据写入歌曲并归档到歌曲文件夹"),
                  QStringLiteral("%1 / %2 / %3 / id=%4 / %5ms / %6")
                      .arg(imported.title, imported.artist, imported.album, imported.neteaseId)
                      .arg(imported.durationMs)
                      .arg(imported.filePath));
        } else {
            out << "[SKIP] 无法打开提供的 ncm 样本\n";
        }
    }

    QDir(root).removeRecursively();
    // 清理自测专用数据根（library / music / lyrics / db），不影响正式软件文件夹
    QDir(sandboxData).removeRecursively();
    // 清理旧版自测可能留在 AppData 的 SnowarSelfTest 数据（若存在）
    const QString testAppData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (testAppData.contains(QStringLiteral("SnowarSelfTest")) && QDir(testAppData).exists()) {
        QDir(testAppData).removeRecursively();
        QDir().rmdir(QFileInfo(testAppData).absolutePath());
    }

    out << "\n==== 结果：通过 " << g_pass << " 项，失败 " << g_fail << " 项 ====\n";
    return g_fail == 0 ? 0 : 1;
}
