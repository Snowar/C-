#ifndef SNOWAR_DEMOMUSIC_H
#define SNOWAR_DEMOMUSIC_H

#include <QList>
#include <QSet>
#include <QString>
#include "Song.h"

// 内置演示曲库：首次运行时用代码合成 6 首 WAV 旋律（无任何外部音频素材），
// 让播放/进度/音量/收藏/历史等完整链路开箱即用
namespace DemoMusic {

QString dataRoot();  // 应用数据目录（db、音乐缓存）
QString musicDir();  // 音乐文件目录
QString demoDir();   // 演示曲目录

QList<Song> ensureLibrary(const QSet<QString> &skipIds = QSet<QString>());

// 按 1-based 曲目编号（1..6 对应 demo:01..06）从曲库取存在的演示曲；
// 用户删过某些内置演示曲也不会发生下标错位（不存在的编号自动跳过）
QList<Song> tracksByNumber(const QList<Song> &allSongs, const QList<int> &trackNumbers);
// 缺失则合成并返回演示歌曲；skipIds 中的歌曲（用户已删除的内置演示曲）既不生成也不返回

} // namespace DemoMusic

#endif // SNOWAR_DEMOMUSIC_H
