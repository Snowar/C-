// 歌词解析自测（控制台程序）
// 用法：Snowar_LyricsSelftest [任意真实 .lrc 文件路径]
#include "Lyrics.h"

#include <QDir>
#include <QFile>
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

int main(int argc, char **argv)
{
    QTextStream out(stdout);
    out.setEncoding(QStringConverter::Utf8);

    // ---------- 1. 经典 LRC：元数据忽略、一行多时间标签、不同小数位、排序 ----------
    {
        const QString text = QStringLiteral(
            "[ti:测试歌曲]\n"
            "[ar:测试歌手]\n"
            "[al:测试专辑]\n"
            "[00:12.5]第三句\n"
            "[00:00.423]第一句\n"
            "[00:05.02]第二句\n"
            "[00:20.000][01:00.50]重复句\n"
            "\n"
            "[00:30]第四句\n");
        const Lyrics ly = Lyrics::fromText(text);
        check(ly.count() == 6, QStringLiteral("经典 LRC 行数（元数据忽略 / 多标签展开 / 空行跳过）"),
              QString::number(ly.count()));
        if (ly.count() == 6) {
            check(ly.line(0).timeMs == 423 && ly.line(0).text == QStringLiteral("第一句"), QStringLiteral("00:00.423 解析"));
            check(ly.line(1).timeMs == 5020 && ly.line(1).text == QStringLiteral("第二句"), QStringLiteral("00:05.02 解析"));
            check(ly.line(2).timeMs == 12500 && ly.line(2).text == QStringLiteral("第三句"), QStringLiteral("00:12.5 解析"));
            check(ly.line(3).timeMs == 20000 && ly.line(4).timeMs == 30000 && ly.line(5).timeMs == 60500
                      && ly.line(5).text == QStringLiteral("重复句"),
                  QStringLiteral("时间排序与一行多标签展开"));
        }
        // indexAt 边界
        check(ly.indexAt(0) == -1, QStringLiteral("indexAt: 首句之前返回 -1"));
        check(ly.indexAt(423) == 0 && ly.indexAt(5019) == 0, QStringLiteral("indexAt: 恰好命中/间隔内"));
        check(ly.indexAt(5020) == 1 && ly.indexAt(9999) == 1 && ly.indexAt(12500) == 2,
              QStringLiteral("indexAt: 第二/三句区间"));
        check(ly.indexAt(60500) == 5 && ly.indexAt(999999) == 5, QStringLiteral("indexAt: 末句与之后"));
    }

    // ---------- 2. offset 标签 ----------
    {
        const QString text = QStringLiteral("[offset:500]\n[00:01.00]推迟半秒\n[00:03.00]再一句\n");
        const Lyrics ly = Lyrics::fromText(text);
        check(ly.count() == 2 && ly.line(0).timeMs == 1500 && ly.line(1).timeMs == 3500,
              QStringLiteral("offset 正向偏移"),
              ly.count() >= 1 ? QString::number(ly.line(0).timeMs) : QStringLiteral("empty"));
    }

    // ---------- 3. 网易云新版逐行 JSON 与经典行混排（真实 .lrc 格式） ----------
    {
        const QString text = QStringLiteral(
            "{\"t\":0,\"c\":[{\"tx\":\"作词: \"},{\"tx\":\"南羽\"}]}\n"
            "{\"t\":105,\"c\":[{\"tx\":\"作曲: \"},{\"tx\":\"依溪禾\"}]}\n"
            "[00:00.423]为你诞生的宇宙 无限可能\n"
            "[00:05.024]冲破牢笼 触摸星空\n"
            "{\"t\":8000,\"c\":[{\"tx\":\"和弦与旋律\"},{\"tx\":\"交织成光\"}]}\n"
            "[00:12.00]第三句\n");
        const Lyrics ly = Lyrics::fromText(text);
        check(ly.count() == 6, QStringLiteral("JSON + 经典混排行数"), QString::number(ly.count()));
        if (ly.count() == 6) {
            check(ly.line(0).timeMs == 0 && ly.line(0).text == QStringLiteral("作词: 南羽"),
                  QStringLiteral("JSON 行首段拼接"), ly.line(0).text);
            check(ly.line(1).timeMs == 105 && ly.line(1).text == QStringLiteral("作曲: 依溪禾"),
                  QStringLiteral("JSON 行次段"), ly.line(1).text);
            check(ly.line(2).timeMs == 423 && ly.line(2).text == QStringLiteral("为你诞生的宇宙 无限可能"),
                  QStringLiteral("混排中的经典行"));
            check(ly.line(4).timeMs == 8000 && ly.line(4).text == QStringLiteral("和弦与旋律交织成光"),
                  QStringLiteral("JSON 多段 tx 拼接"), ly.line(4).text);
            check(ly.indexAt(5000) == 2 && ly.indexAt(9000) == 4, QStringLiteral("混排 indexAt"));
        }
    }

    // ---------- 3b. 逐字歌词：网易云 YRC：[start,dur](s,d,0)字 ... ----------
    {
        const QString text = QStringLiteral(
            "[1910,3140](1910,370,0)为(2280,180,0)你(2460,140,0)诞(2600,210,0)生(2810,410,0)的(3220,120,0)宇(3340,530,0)宙 (3870,290,0)无(4160,420,0)限(4580,210,0)可(4790,260,0)能\n"
            "[5260,2660](5260,380,0)冲(5640,290,0)破(5930,270,0)牢(6200,470,0)笼 (6670,380,0)触(7050,330,0)摸\n");
        const Lyrics ly = Lyrics::fromText(text);
        check(ly.count() == 2, QStringLiteral("YRC 行数"), QString::number(ly.count()));
        check(ly.hasWordTimings() && ly.wordTimedLineCount() == 2, QStringLiteral("YRC 逐字时间轴标记"));
        if (ly.count() == 2) {
            const LyricLine &l0 = ly.line(0);
            // 空格并入前一个字片（"宙 "），所以是 11 个 word
            check(l0.words.size() == 11, QStringLiteral("YRC 逐字片数（空格并入相邻字）"), QString::number(l0.words.size()));
            check(l0.timeMs == 1910 && l0.durationMs == 3140 && l0.text == QStringLiteral("为你诞生的宇宙 无限可能"),
                  QStringLiteral("YRC 行时间与文本拼接"), l0.text);
            check(l0.words.first().timeMs == 1910 && l0.words.first().durationMs == 370
                      && l0.words.first().text == QStringLiteral("为"),
                  QStringLiteral("YRC 首字时间"));
            check(l0.words.at(6).text == QStringLiteral("宙 ") && l0.words.at(7).text == QStringLiteral("无")
                      && l0.words.at(7).timeMs == 3870 && l0.words.at(8).text == QStringLiteral("限")
                      && l0.words.at(8).timeMs == 4160,
                  QStringLiteral("YRC 字片时间与空格归属"), l0.words.at(6).text);
        }
    }

    // ---------- 3c. QRC 明文风格：字(start,dur) 重复 ----------
    {
        const QString text = QStringLiteral("[22350,3200]你(22350,300)好(22650,250) 世界(22900,900)\n");
        const Lyrics ly = Lyrics::fromText(text);
        check(ly.count() == 1 && ly.hasWordTimings(), QStringLiteral("QRC 风格逐字行可解析"));
        if (ly.count() == 1) {
            const LyricLine &l = ly.line(0);
            check(l.timeMs == 22350 && l.durationMs == 3200, QStringLiteral("QRC 行时间"));
            check(l.words.size() == 3 && l.words.at(0).text == QStringLiteral("你") && l.words.at(1).timeMs == 22650
                      && l.words.at(2).text == QStringLiteral(" 世界") && l.words.at(2).timeMs == 22900,
                  QStringLiteral("QRC 字时间片（词可多字）"));
            check(l.text == QStringLiteral("你好 世界"), QStringLiteral("QRC 文本拼接"), l.text);
        }
    }

    // ---------- 3d. 增强 LRC（A2）：[mm:ss.xx]<mm:ss.xxx>字... ----------
    {
        const QString text = QStringLiteral("[00:10.00]<00:10.00>你<00:10.40>好<00:10.90>世界\n");
        const Lyrics ly = Lyrics::fromText(text);
        check(ly.count() == 1 && ly.hasWordTimings(), QStringLiteral("增强 LRC 逐字行"));
        if (ly.count() == 1) {
            const LyricLine &l = ly.line(0);
            check(l.timeMs == 10000 && l.words.size() == 3 && l.words.at(0).timeMs == 10000
                      && l.words.at(1).timeMs == 10400 && l.words.at(2).timeMs == 10900,
                  QStringLiteral("增强 LRC 字时间"));
            check(l.words.at(0).durationMs == 400 && l.words.at(1).durationMs == 500 && l.words.at(2).durationMs == 500,
                  QStringLiteral("增强 LRC 字时长（相邻差/末字兜底）"),
                  QStringLiteral("%1/%2/%3").arg(l.words.at(0).durationMs).arg(l.words.at(1).durationMs).arg(l.words.at(2).durationMs));
            check(l.text == QStringLiteral("你好世界"), QStringLiteral("增强 LRC 文本"));
        }
        // 行级 LRC 不应被误判为逐字
        const Lyrics plain = Lyrics::fromText(QStringLiteral("[00:01.00]普通一行\n"));
        check(!plain.hasWordTimings() && plain.wordTimedLineCount() == 0, QStringLiteral("行级 LRC 无逐字时间轴"));
    }

    // ---------- 4. 空/异常输入 ----------
    {
        check(Lyrics::fromText(QString()).isEmpty(), QStringLiteral("空文本"));
        check(Lyrics::fromText(QStringLiteral("[ti:仅元数据]\n[ar:xx]\n普通文本\n")).isEmpty(),
              QStringLiteral("无时间标签文本为空歌词"));
        check(Lyrics::fromText(QStringLiteral("{\"t\":1}")).isEmpty(), QStringLiteral("不完整 JSON 忽略"));
        check(Lyrics::fromText(QStringLiteral("[00:01.00]\n")).isEmpty(), QStringLiteral("空歌词文本行忽略"));
    }

    // ---------- 5. loadForSong：同目录同名 .lrc（UTF-8 / BOM） ----------
    {
        const QString dir = QDir::tempPath() + QStringLiteral("/snowar_lyrics_test");
        QDir().mkpath(dir);
        const QString audioPath = dir + QStringLiteral("/song name.mp3");
        const QString lrcPath = dir + QStringLiteral("/song name.lrc");
        QFile a(audioPath);
        a.open(QIODevice::WriteOnly);
        a.write("not really audio");
        a.close();

        QFile l(lrcPath);
        l.open(QIODevice::WriteOnly);
        l.write("\xEF\xBB\xBF[00:01.00]第一句\n[00:02.50]第二句\n");
        l.close();

        Song s;
        s.id = QStringLiteral("local:test");
        s.filePath = audioPath;
        const Lyrics ly = Lyrics::loadForSong(s);
        check(ly.count() == 2 && ly.line(0).text == QStringLiteral("第一句"),
              QStringLiteral("loadForSong 读取同名 .lrc（含 BOM）"), QString::number(ly.count()));

        // 同目录再加 .yrc（逐字）→ 应优先使用逐字歌词
        QFile y(dir + QStringLiteral("/song name.yrc"));
        y.open(QIODevice::WriteOnly);
        y.write("[1000,2000](1000,500,0)逐(1500,500,0)字(2000,1000,0)歌(3000,800,0)词\n");
        y.close();
        const Lyrics lyWord = Lyrics::loadForSong(s);
        check(lyWord.count() == 1 && lyWord.hasWordTimings() && lyWord.line(0).text == QStringLiteral("逐字歌词"),
              QStringLiteral("同目录 .yrc 逐字歌词优先于 .lrc"), lyWord.count() ? lyWord.line(0).text : QStringLiteral("empty"));

        Song missing = s;
        missing.filePath = dir + QStringLiteral("/no_lyric.mp3");
        check(Lyrics::loadForSong(missing).isEmpty(), QStringLiteral("无 .lrc 时返回空歌词"));

        Song online;
        online.id = QStringLiteral("itunes:1");
        check(Lyrics::loadForSong(online).isEmpty(), QStringLiteral("在线歌曲无文件返回空歌词"));

        QDir(dir).removeRecursively();
    }

    // ---------- 5b. 歌词与音频不同名：按歌名在同目录匹配（导入歌曲自动带歌词） ----------
    {
        const QString dir = QDir::tempPath() + QStringLiteral("/snowar_lyrics_title_test");
        QDir(dir).removeRecursively();
        QDir().mkpath(dir);

        auto writeFile = [](const QString &path, const QByteArray &data) {
            QFile f(path);
            f.open(QIODevice::WriteOnly);
            f.write(data);
            f.close();
        };

        const QString audioPath = dir + QStringLiteral("/周杰伦 - 晴天.mp3");
        writeFile(audioPath, "not really audio");
        writeFile(dir + QStringLiteral("/晴天.lrc"), "[00:01.00]故事的小黄花\n[00:04.00]从出生那年就飘着\n");

        Song s;
        s.id = QStringLiteral("local:title1");
        s.title = QStringLiteral("晴天");
        s.artist = QStringLiteral("周杰伦");
        s.filePath = audioPath;
        const Lyrics byTitle = Lyrics::loadForSong(s);
        check(byTitle.count() == 2 && byTitle.line(0).text == QStringLiteral("故事的小黄花"),
              QStringLiteral("音频与 .lrc 不同名时按歌名匹配到歌词"), QString::number(byTitle.count()));

        // 同目录出现同名逐字 .yrc → 优先逐字
        writeFile(dir + QStringLiteral("/晴天.yrc"),
                  "[1000,2000](1000,400,0)故(1400,400,0)事(1800,200,0)\n");
        const Lyrics byTitleYrc = Lyrics::loadForSong(s);
        check(byTitleYrc.count() == 1 && byTitleYrc.hasWordTimings()
                  && byTitleYrc.line(0).text == QStringLiteral("故事"),
              QStringLiteral("按歌名匹配时 .yrc 逐字歌词优先于 .lrc"),
              byTitleYrc.count() ? byTitleYrc.line(0).text : QStringLiteral("empty"));

        // 「歌手 - 歌名.lrc」命名也能匹配（音频名完全不同）
        const QString audio2 = dir + QStringLiteral("/01.mp3");
        writeFile(audio2, "not really audio");
        writeFile(dir + QStringLiteral("/周杰伦 - 稻香.lrc"), "[00:01.00]对这个世界如果你有太多的抱怨\n");
        Song s2;
        s2.id = QStringLiteral("local:title2");
        s2.title = QStringLiteral("稻香");
        s2.artist = QStringLiteral("周杰伦");
        s2.filePath = audio2;
        const Lyrics byArtistTitle = Lyrics::loadForSong(s2);
        check(byArtistTitle.count() == 1 && byArtistTitle.line(0).text == QStringLiteral("对这个世界如果你有太多的抱怨"),
              QStringLiteral("按「歌手 - 歌名.lrc」匹配歌词"));

        // 同目录无关歌词文件不会误匹配
        Song s3 = s;
        s3.id = QStringLiteral("local:title3");
        s3.title = QStringLiteral("不存在的歌名");
        s3.filePath = audio2; // 与 s2 共用 01.mp3，避免命中 s 的同名文件
        check(Lyrics::loadForSong(s3).isEmpty(), QStringLiteral("歌名无匹配时返回空歌词，不误用无关 .lrc"));

        QDir(dir).removeRecursively();
    }

    // ---------- 6. 可选：真实 .lrc 文件解析（argv[1]） ----------
    if (argc >= 2) {
        QFile f(QString::fromLocal8Bit(argv[1]));
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray data = f.readAll();
            QString text = QString::fromUtf8(data);
            if (text.contains(QChar(0xFFFD)))
                text = QString::fromLocal8Bit(data);
            const Lyrics ly = Lyrics::fromText(text);
            out << "       真实文件: " << QString::fromLocal8Bit(argv[1]) << " -> " << ly.count() << " 行\n";
            if (ly.count() > 0) {
                bool sorted = true;
                for (int i = 1; i < ly.count(); ++i)
                    if (ly.line(i).timeMs < ly.line(i - 1).timeMs)
                        sorted = false;
                check(sorted, QStringLiteral("真实 .lrc 解析出行且按时间升序"));
                out << "       首行 t=" << ly.line(0).timeMs << " 末行 t=" << ly.line(ly.count() - 1).timeMs << "ms\n";
            } else {
                check(false, QStringLiteral("真实 .lrc 解析出行"));
            }
        } else {
            out << "[SKIP] 无法打开真实 lrc 文件\n";
        }
    }

    out << "\n==== 结果：通过 " << g_pass << " 项，失败 " << g_fail << " 项 ====\n";
    return g_fail == 0 ? 0 : 1;
}
