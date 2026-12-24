#ifndef SNOWAR_MEDIAIMPORT_H
#define SNOWAR_MEDIAIMPORT_H

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

class Library;

// 本地音频导入：把音频 / 网易云 NCM 文件（连同同目录 .lrc / .yrc 歌词）导入曲库。
// 导入时会把音频与歌词复制到应用自己的「歌曲文件夹」（AppData/.../library），
// 曲库引用归档副本：原始下载文件移动/删除不影响播放，删除歌曲时也只删归档副本。
// 供「导入本地音乐」、「扫描音乐目录」、启动自动扫描、拖拽窗口导入共用同一套逻辑。
namespace MediaImport {

struct Result {
    int imported = 0;   // 新增或更新的歌曲数
    int skipped = 0;    // 曲库已有、自动扫描时跳过的文件数
    int failed = 0;     // 无法识别 / 探测失败 / 归档失败的文件数
    QStringList errors; // 失败明细："文件名：原因"
};

// 歌曲文件夹（library/）与曲库的同步结果（把文件夹当曲库本体：1A 删文件即移除记录 + 4B 内容指纹保改名）
struct SyncResult {
    int added = 0;     // 文件夹里新出现、入库的歌曲数
    int renamed = 0;   // 内容指纹匹配到的改名/移动（保留原 id 与收藏/历史）数量
    int removed = 0;   // 文件夹里消失（删除/移出）→ 从曲库移除的记录数
    int failed = 0;    // 无法识别的新文件数
    bool deferred = false; // 仅 syncLibraryAdditions：存在缺失记录（可能正在改名/移出），等待完整同步
    QStringList addedTitles;                  // 新增歌曲标题（Toast 用）
    QStringList removedIds;                   // 被移除的歌曲 id（供播放队列清理）
    QStringList removedTitles;                // 被移除的歌曲标题
    QList<QPair<QString, QString>> renamedPaths; // (歌曲 id, 新文件路径)（供播放队列更新路径）
    QStringList errors;                       // 失败明细："文件名：原因"
};

// 系统「音乐」目录（QStandardPaths::MusicLocation；本机被重定向到网易云下载目录）
QString musicDirectory();

// 歌曲文件夹：导入的歌曲（音频 + 同名归档歌词）统一存放在这里
// 位置：%APPDATA%/Snowar/Snowar Music/library（随应用数据目录）
QString libraryDirectory();

// 在资源管理器中打开歌曲文件夹 / 定位到某个归档文件
void openLibraryFolder();
void revealInFolder(const QString &filePath);

// 展开路径：音频文件原样保留，文件夹递归收集受支持的音频（跳过隐藏项），自动去重
QStringList collectAudioFiles(const QStringList &paths);

// 歌名 / 歌手推断：优先内嵌标签（NCM 元数据），其次文件名「歌手 - 歌名」约定，最后用文件名
void resolveTitleArtist(const QString &filePath, const QString &metaTitle,
                        const QString &metaArtist, QString *title, QString *artist);

// 导入音频文件到曲库（复制音频与歌词到歌曲文件夹）；skipExisting=true 时跳过来源路径已有记录的文件
Result importFiles(Library *lib, const QStringList &files, bool skipExisting = false);

// 扫描音乐目录并导入新增音频（已导入的不会重复）
Result scanMusicLocation(Library *lib);

// 迁移旧版本导入的歌曲（此前直接引用外部路径）到歌曲文件夹；保留歌曲 id（收藏/历史不丢）
// 原始文件已不存在时保持原记录不动。返回迁移数量。
int adoptLegacyImports(Library *lib, bool notify = false);

// 从曲库删除本地歌曲/内置演示曲；仅删除歌曲文件夹或演示曲目录内的生成副本，
// 绝不动用户的原始下载文件。返回是否删除成功。
bool removeLocalSong(Library *lib, const QString &songId);

// 完整同步歌曲文件夹（启动 / 切回窗口 / 手动扫描时调用）：
//  - 新增：library 内受支持音频直接入库（sourcePath 为空，元数据/歌词规则同导入）；
//  - 改名/移动（4B）：缺失记录与新增文件按 [大小 + 内容 SHA1] 匹配，迁移记录保留 id 与收藏/历史，
//    并顺带把成对的 .lrc/.yrc 歌词文件挪到新音频同名位置；
//  - 移除（1A）：文件夹里消失的记录从曲库移除（同时记忽略来源，避免自动扫描重新导入，并清理孤儿歌词）。
SyncResult syncLibraryFolder(Library *lib);

// 仅做新增（QFileSystemWatcher 实时监听用，3C）：把新拖入的文件秒级入库；
// 若发现已有记录的音频缺失（改名/移出进行中）则返回 deferred=true，不做任何更改，
// 等切回窗口 / 启动 / 手动扫描时再由完整同步处理，避免把“改名”误当“新增一首”。
SyncResult syncLibraryAdditions(Library *lib);

} // namespace MediaImport

#endif // SNOWAR_MEDIAIMPORT_H
