#ifndef SNOWAR_LYRICS_H
#define SNOWAR_LYRICS_H

#include <QList>
#include <QString>
#include "Song.h"

// 逐字时间片：一段文本（通常 1 个字，含空格/标点）及其绝对起止时间
struct LyricWord {
    int timeMs = 0;
    int durationMs = 0;
    QString text;
};

struct LyricLine {
    int timeMs = 0;
    int durationMs = 0;     // 行时长（YRC 显式给出；经典 LRC 为 0）
    QString text;           // 行文本（逐字行 = 所有 word.text 拼接）
    QList<LyricWord> words; // 逐字时间轴；为空表示只有行级时间
};

// 歌词：支持以下同目录同名歌词文件格式（按 .yrc 优先、其次 .lrc）
//  1) 经典 LRC：[mm:ss.xx]歌词（可一行多标签、[offset:ms]）
//  2) 网易云新版逐行 JSON：{"t":ms,"c":[{"tx":"..."}]}
//  3) 网易云逐字 YRC：[行起点,行时长](字起点,字时长,0)字 ...
//  4) QQ 音乐/QRC 明文风格：[行起点,行时长]字(字起点,字时长) ...
//  5) 增强 LRC（A2）：[mm:ss.xx]<mm:ss.xxx>字<mm:ss.xxx>字 ...
class Lyrics
{
public:
    static Lyrics fromText(const QString &text);
    static Lyrics loadForSong(const Song &song);

    // 本地候选歌词文件（按优先级）：[同目录同名 .yrc, 同名 .lrc, 按歌名匹配的 .yrc, 按歌名匹配的 .lrc]
    // 按歌名匹配规则：完全等于歌名 > 「歌手 - 歌名」> 「歌名 - 歌手」
    static QStringList localLyricFiles(const Song &song);

    bool isEmpty() const { return m_lines.isEmpty(); }
    int count() const { return m_lines.size(); }
    const LyricLine &line(int index) const { return m_lines.at(index); }
    const QList<LyricLine> &lines() const { return m_lines; }

    bool hasWordTimings() const;  // 是否含逐字时间轴
    int wordTimedLineCount() const;

    // 返回 ms 时刻应高亮的行号；在第一行之前返回 -1
    int indexAt(qint64 ms) const;

private:
    QList<LyricLine> m_lines;
};

#endif // SNOWAR_LYRICS_H
