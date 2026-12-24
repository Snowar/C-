#ifndef SNOWAR_APPPATHS_H
#define SNOWAR_APPPATHS_H

#include <QString>

// 应用数据路径：全部放在「软件文件夹」里，方便直接查看/备份/管理。
//   · 开发布局（可执行文件位于 build/，上级目录有 CMakeLists.txt）→ 数据放工程文件夹；
//   · 部署布局（独立 exe）→ 数据直接放 exe 所在文件夹（便携式）；
//   · 该目录不可写时回退到系统 AppData（%APPDATA%/Snowar/Snowar Music）。
//   · 环境变量 SNOWAR_DATA_DIR 可强制指定数据目录（自测 / 多曲库用）。
// 目录结构：
//   <dataRoot>/snowar.db         SQLite 曲库
//   <dataRoot>/library/          歌曲文件夹：导入歌曲归档（音频 + 同名 .lrc/.yrc）
//   <dataRoot>/music/demo/       内置演示曲生成（track_XX.wav/.lrc/.yrc）
//   <dataRoot>/lyrics/           联网取回的歌词缓存
namespace AppPaths {

QString dataRoot();
QString legacyDataRoot(); // 旧版固定的 AppData 目录（迁移来源/不可写时回退）

QString dbPath();
QString libraryDir();
QString demoDir();
QString lyricsDir();

// 首次以便携目录启动时：若新目录还没有 snowar.db 而旧版 AppData 有数据，
// 复制旧数据（db + library + music + lyrics）到新目录，并把数据库中的绝对路径从旧根改写到新根。
// 旧 AppData 保留作为备份，不删除。返回是否执行了迁移。
bool migrateLegacyDataIfNeeded();

} // namespace AppPaths

#endif // SNOWAR_APPPATHS_H
