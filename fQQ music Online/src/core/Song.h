#ifndef SNOWAR_SONG_H
#define SNOWAR_SONG_H

#include <QMetaType>
#include <QString>

// 歌曲实体：内置演示曲(demo) / 本地导入(local) / 联网搜索元数据(online)
struct Song {
    QString id;          // 全局唯一：demo:xx / local:xx / itunes:xx
    QString title;
    QString artist;
    QString album;
    QString filePath;    // 可播放的本地音频路径（导入后指向歌曲文件夹内的归档副本）；在线元数据为空
    QString sourcePath;  // 导入来源路径（归档前的原始文件；用于扫描去重）
    QString contentHash; // 音频内容 SHA1（歌曲文件夹内改名/移动时做内容指纹匹配）
    qint64 fileSize = 0; // 音频文件字节数（内容指纹匹配前的大小筛选）
    QString source;      // demo | local | online
    QString coverUrl;    // 在线封面地址（预留）
    QString neteaseId;   // 网易云歌曲 ID（NCM 元数据自带；在线网易曲用于播放与逐字歌词）
    QString qqMid;       // QQ 音乐 songmid：在线歌曲非空表示该条结果来自 QQ 音乐（播放与缓存以此为准）
    QString qqMediaMid;  // QQ 音乐 strMediaMid（拼接 M500<qqMediaMid>.mp3 文件名用于换取 vkey）
    bool platformVip = false; // 平台侧标记为会员曲目（如 QQ pay.playplay != 0）：列表显示 VIP 角标，取流失败不自动跳下一首
    int durationMs = 0;

    bool hasLocalFile() const { return !filePath.isEmpty(); }
    bool isOnline() const { return source == QLatin1String("online"); }
    bool isQqOnline() const { return isOnline() && !qqMid.isEmpty(); }

    bool operator==(const Song &o) const { return id == o.id; }
    bool operator!=(const Song &o) const { return id != o.id; }
};

Q_DECLARE_METATYPE(Song)

#endif // SNOWAR_SONG_H
