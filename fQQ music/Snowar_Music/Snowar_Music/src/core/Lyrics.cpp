#include "Lyrics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>
#include <algorithm>

namespace {

int fractionToMs(const QString &frac)
{
    if (frac.isEmpty())
        return 0;
    if (frac.size() == 1)
        return frac.toInt() * 100;
    if (frac.size() == 2)
        return frac.toInt() * 10;
    return frac.left(3).toInt();
}

// 网易云新版歌词：逐行 JSON，如 {"t":10250,"c":[{"tx":"歌词文本"}]}
bool parseJsonLine(const QString &s, LyricLine *out)
{
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const QJsonObject o = doc.object();
    if (!o.contains(QStringLiteral("t")) || !o.contains(QStringLiteral("c")))
        return false;
    QString text;
    const QJsonArray arr = o.value(QStringLiteral("c")).toArray();
    for (const QJsonValue &v : arr)
        text += v.toObject().value(QStringLiteral("tx")).toString();
    text = text.trimmed();
    if (text.isEmpty())
        return false;
    out->timeMs = int(o.value(QStringLiteral("t")).toDouble());
    out->text = text;
    return true;
}

// 逐字行：[行起点,行时长] + 逐字片段；兼容 YRC（元组在前）与 QRC 明文风格（文本在前）
bool parseWordLine(const QString &line, LyricLine *out)
{
    static const QRegularExpression headRe(QStringLiteral("^\\[(\\d+),(\\d+)\\](.*)$"));
    const auto hm = headRe.match(line);
    if (!hm.hasMatch())
        return false;

    const int lineStart = hm.captured(1).toInt();
    const int lineDuration = hm.captured(2).toInt();
    const QString rest = hm.captured(3);
    const int n = rest.size();
    if (n == 0)
        return false;

    QList<LyricWord> words;
    int pos = 0;
    if (rest.at(0) == QLatin1Char('(')) {
        // YRC：(start,dur,flag)字 重复
        static const QRegularExpression tupleRe(QStringLiteral("^\\((\\d+),(\\d+)(?:,-?\\d+)?\\)"));
        while (pos < n) {
            const auto tm = tupleRe.match(rest.mid(pos));
            if (!tm.hasMatch())
                break;
            const int st = tm.captured(1).toInt();
            const int du = tm.captured(2).toInt();
            pos += int(tm.capturedLength(0));
            const int next = rest.indexOf(QLatin1Char('('), pos);
            const int end = (next < 0) ? n : next;
            const QString text = rest.mid(pos, end - pos);
            pos = end;
            if (!text.isEmpty())
                words.append(LyricWord{st, du, text});
        }
    } else {
        // QRC 明文风格：字(start,dur[,flag]) 重复
        static const QRegularExpression pairRe(QStringLiteral("^([^\\(]*)\\((\\d+),(\\d+)(?:,-?\\d+)?\\)"));
        while (pos < n) {
            const auto pm = pairRe.match(rest.mid(pos));
            if (!pm.hasMatch())
                break;
            const QString text = pm.captured(1);
            const int st = pm.captured(2).toInt();
            const int du = pm.captured(3).toInt();
            pos += int(pm.capturedLength(0));
            if (!text.isEmpty())
                words.append(LyricWord{st, du, text});
        }
    }

    if (words.isEmpty())
        return false;
    QString text;
    for (const LyricWord &w : words)
        text += w.text;
    if (text.trimmed().isEmpty())
        return false;

    out->timeMs = lineStart;
    out->durationMs = lineDuration;
    out->text = text;
    out->words = words;
    return true;
}

// 增强 LRC（A2）：<mm:ss.xx>字<mm:ss.xx>字 ...；无显式行时长，末字用相近字长兜底
QList<LyricWord> parseEnhancedWords(const QString &content)
{
    static const QRegularExpression tagRe(QStringLiteral("<(\\d{1,4}):(\\d{1,2})(?:[.:](\\d{1,3}))?>"));
    struct Tag {
        int start;
        int end;
        int ms;
    };
    QVector<Tag> tags;
    auto it = tagRe.globalMatch(content);
    while (it.hasNext()) {
        const auto m = it.next();
        tags.append(Tag{int(m.capturedStart()), int(m.capturedEnd()),
                        m.captured(1).toInt() * 60000 + m.captured(2).toInt() * 1000 + fractionToMs(m.captured(3))});
    }
    QList<LyricWord> words;
    if (tags.isEmpty())
        return words;
    int lastDur = 0;
    for (int k = 0; k < tags.size(); ++k) {
        const int textStart = tags.at(k).end;
        const int textEnd = (k + 1 < tags.size()) ? tags.at(k + 1).start : content.size();
        const QString t = content.mid(textStart, textEnd - textStart);
        if (t.isEmpty())
            continue;
        const int dur = (k + 1 < tags.size()) ? qMax(50, tags.at(k + 1).ms - tags.at(k).ms)
                                              : (lastDur > 0 ? lastDur : 800);
        lastDur = dur;
        words.append(LyricWord{tags.at(k).ms, dur, t});
    }
    return words;
}

Lyrics loadLyricsFile(const QString &path)
{
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly))
        return Lyrics();
    const QByteArray data = f.readAll();
    if (data.isEmpty())
        return Lyrics();
    // 以 UTF-8 读取；出现替换字符说明可能是 GBK/ANSI 旧歌词，回退本地编码
    QString text = QString::fromUtf8(data);
    if (text.contains(QChar(0xFFFD)))
        text = QString::fromLocal8Bit(data);
    return Lyrics::fromText(text);
}

} // namespace

Lyrics Lyrics::fromText(const QString &rawText)
{
    Lyrics out;
    if (rawText.isEmpty())
        return out;

    QString text = rawText;
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);

    // 经典 LRC 时间标签：[mm:ss] / [mm:ss.xx] / [mm:ss.xxx] / [mm:ss:xx]
    static const QRegularExpression tagRe(QStringLiteral("\\[(\\d{1,4}):(\\d{1,2})(?:[.:](\\d{1,3}))?\\]"));
    static const QRegularExpression offsetRe(QStringLiteral("\\[offset:\\s*([+-]?\\d+)\\]"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression enhancedTagRe(QStringLiteral("<\\d{1,4}:\\d{1,2}"));

    int offsetMs = 0;

    const QStringList lines = text.split(QRegularExpression(QStringLiteral("\\r\\n|\\n|\\r")));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;

        // 1) 网易云 JSON 行（行级）
        if (line.startsWith(QLatin1Char('{')) && line.endsWith(QLatin1Char('}'))) {
            LyricLine ll;
            if (parseJsonLine(line, &ll)) {
                ll.timeMs = qMax(0, ll.timeMs + offsetMs);
                out.m_lines.append(ll);
            }
            continue;
        }

        // 2) [offset:xxx] 标签
        const QRegularExpressionMatch om = offsetRe.match(line);
        if (om.hasMatch()) {
            offsetMs = om.captured(1).toInt();
            continue;
        }

        // 3) 逐字行：[行起点,行时长]...（YRC / QRC 明文）
        if (line.startsWith(QLatin1Char('[')) && line.contains(QLatin1Char(','))) {
            LyricLine wl;
            if (parseWordLine(line, &wl)) {
                wl.timeMs = qMax(0, wl.timeMs + offsetMs);
                out.m_lines.append(wl);
                continue;
            }
        }

        // 4) 经典时间标签行（支持一行多个时间标签）
        QList<int> times;
        auto it = tagRe.globalMatch(line);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const int ms = m.captured(1).toInt() * 60000 + m.captured(2).toInt() * 1000
                           + fractionToMs(m.captured(3));
            times.append(ms);
        }
        if (times.isEmpty())
            continue; // [ti:..] [ar:..] 等元数据或纯文本，忽略

        QString lyric = line;
        lyric.remove(tagRe);
        lyric = lyric.trimmed();
        if (lyric.isEmpty())
            continue;

        // 4a) 增强 LRC（A2）：行内含 <mm:ss.xx> 逐字标签
        if (lyric.contains(enhancedTagRe)) {
            const QList<LyricWord> words = parseEnhancedWords(lyric);
            if (!words.isEmpty()) {
                QString full;
                for (const LyricWord &w : words)
                    full += w.text;
                for (int ms : times) {
                    LyricLine ll;
                    ll.timeMs = qMax(0, ms + offsetMs);
                    ll.text = full;
                    ll.words = words;
                    out.m_lines.append(ll);
                }
                continue;
            }
        }

        // 4b) 普通行级歌词
        for (int ms : times)
            out.m_lines.append(LyricLine{qMax(0, ms + offsetMs), 0, lyric, {}});
    }

    std::stable_sort(out.m_lines.begin(), out.m_lines.end(),
                     [](const LyricLine &a, const LyricLine &b) { return a.timeMs < b.timeMs; });
    return out;
}

QStringList Lyrics::localLyricFiles(const Song &song)
{
    QStringList out;
    if (!song.hasLocalFile())
        return out;
    const QFileInfo fi(song.filePath);
    const QString dirPath = fi.absolutePath();
    const QString base = dirPath + QLatin1Char('/') + fi.completeBaseName();

    // 1) 同目录同名：.yrc 优先，其次 .lrc
    for (const QString &ext : {QStringLiteral(".yrc"), QStringLiteral(".lrc")}) {
        const QString path = base + ext;
        if (QFileInfo::exists(path) && !out.contains(path))
            out << path;
    }

    // 2) 歌词文件与音频不同名（如「歌名.lrc」「歌手 - 歌名.lrc」）时按歌名匹配
    const QString title = song.title.trimmed();
    if (title.size() < 2)
        return out;

    const QDir dir(dirPath);
    for (const QString &ext : {QStringLiteral(".yrc"), QStringLiteral(".lrc")}) {
        const QFileInfoList entries = dir.entryInfoList(
            QStringList{QStringLiteral("*") + ext}, QDir::Files, QDir::Name);
        QString best;
        int bestScore = 0;
        for (const QFileInfo &e : entries) {
            const QString b = e.completeBaseName().trimmed();
            int score = 0;
            if (b.compare(title, Qt::CaseInsensitive) == 0)
                score = 3;
            else if (b.endsWith(QStringLiteral(" - ") + title, Qt::CaseInsensitive))
                score = 2;
            else if (b.startsWith(title + QStringLiteral(" - "), Qt::CaseInsensitive))
                score = 1;
            if (score > bestScore) {
                bestScore = score;
                best = e.absoluteFilePath();
            }
        }
        if (!best.isEmpty() && !out.contains(best))
            out << best;
    }
    return out;
}

Lyrics Lyrics::loadForSong(const Song &song)
{
    const QStringList files = localLyricFiles(song);
    Lyrics plainYrc; // 仅有行级时间的 .yrc 暂存：同目录若有 .lrc 优先用 .lrc
    for (const QString &f : files) {
        const Lyrics ly = loadLyricsFile(f);
        if (ly.isEmpty())
            continue;
        if (ly.hasWordTimings())
            return ly; // 逐字歌词最高优先级（同名或按歌名匹配均可）
        if (f.endsWith(QStringLiteral(".yrc"), Qt::CaseInsensitive)) {
            if (plainYrc.isEmpty())
                plainYrc = ly;
            continue;
        }
        return ly;
    }
    return plainYrc;
}

bool Lyrics::hasWordTimings() const
{
    for (const LyricLine &l : m_lines) {
        if (!l.words.isEmpty())
            return true;
    }
    return false;
}

int Lyrics::wordTimedLineCount() const
{
    int n = 0;
    for (const LyricLine &l : m_lines) {
        if (!l.words.isEmpty())
            ++n;
    }
    return n;
}

int Lyrics::indexAt(qint64 ms) const
{
    if (m_lines.isEmpty())
        return -1;
    if (ms < m_lines.first().timeMs)
        return -1;
    int lo = 0, hi = m_lines.size() - 1, ans = 0;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (m_lines.at(mid).timeMs <= ms) {
            ans = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return ans;
}
