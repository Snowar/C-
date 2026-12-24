#include "DemoMusic.h"
#include "AppPaths.h"
#include "WavFile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace {

constexpr int kRate = 22050;
constexpr double kPi = 3.14159265358979323846;

double midiToFreq(double midi)
{
    return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0);
}

// 普通音符：短促起音 + 指数衰减，可叠加二/三次谐波
void addTone(std::vector<float> &mix, int start, int len, double freq, double amp,
             double attackSec, double decayTau, double h2, double h3)
{
    if (len <= 0 || start >= int(mix.size()))
        return;
    if (start < 0) {
        len += start;
        start = 0;
    }
    len = qMin(len, int(mix.size()) - start);
    const double w = 2.0 * kPi * freq / kRate;
    const int atk = qMax(1, int(attackSec * kRate));
    for (int i = 0; i < len; ++i) {
        const double env = (i < atk) ? double(i) / atk : std::exp(-double(i - atk) / (decayTau * kRate));
        const double s = std::sin(w * i) + h2 * std::sin(2.0 * w * i) + h3 * std::sin(3.0 * w * i);
        mix[start + i] += float(amp * env * s);
    }
}

// 铺底和弦：起落平滑的正弦叠加
void addPad(std::vector<float> &mix, int start, int len, double freq, double amp)
{
    if (len <= 0 || start >= int(mix.size()))
        return;
    len = qMin(len, int(mix.size()) - start);
    const double w = 2.0 * kPi * freq / kRate;
    const int atk = int(0.55 * kRate);
    const int rel = int(0.7 * kRate);
    for (int i = 0; i < len; ++i) {
        double env = 1.0;
        if (i < atk)
            env = double(i) / atk;
        if (len - i < rel)
            env = qMin(env, double(len - i) / rel);
        const double s = std::sin(w * i) + 0.22 * std::sin(2.0 * w * i) + 0.08 * std::sin(3.0 * w * i);
        mix[start + i] += float(amp * env * s);
    }
}

void addKick(std::vector<float> &mix, int start, double amp)
{
    const int len = int(0.16 * kRate);
    if (start >= int(mix.size()))
        return;
    double phase = 0.0;
    for (int i = 0; i < len && start + i < int(mix.size()); ++i) {
        const double t = double(i) / kRate;
        const double f = 46.0 + 95.0 * std::exp(-t / 0.035); // 频率快速下扫
        phase += 2.0 * kPi * f / kRate;
        const double env = std::exp(-t / 0.055);
        mix[start + i] += float(amp * env * std::sin(phase));
    }
}

void addNoise(std::vector<float> &mix, int start, int len, double amp, double tau, std::mt19937 &rng)
{
    if (len <= 0 || start >= int(mix.size()))
        return;
    len = qMin(len, int(mix.size()) - start);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    const int atk = qMax(1, int(0.002 * kRate));
    float prev = 0.0f;
    for (int i = 0; i < len; ++i) {
        const float n = dist(rng);
        const float hp = n - prev * 0.6f; // 简易高通，听起来更像镲片
        prev = n;
        const double env = (i < atk ? double(i) / atk : 1.0) * std::exp(-double(i) / (tau * kRate));
        mix[start + i] += float(amp * env) * hp;
    }
}

struct TrackSpec {
    QString title;
    QString artist;
    QString album;
    int bpm;
    int beats;
    int root;          // 调的主音 MIDI
    bool minorScale;
    std::vector<int> chords; // 每 4 拍一个和弦，值为相对主音的半音数
    std::vector<int> melody; // 每半拍一步，值为音阶度数（7 表示高八度，-1 表示休止）
    bool drums;
};

const std::vector<TrackSpec> &specs()
{
    static const std::vector<TrackSpec> s = {
        {QStringLiteral("初雪"), QStringLiteral("Snowar Studio"), QStringLiteral("Demo Sessions"),
         84, 32, 60, false, {0, 7, 9, 5}, {4, 2, 0, 2, 4, 5, 4, 2, 0, 2, 4, 5, 4, 2, 0, 2}, false},
        {QStringLiteral("霓虹夜行"), QStringLiteral("Snowar Studio"), QStringLiteral("Demo Sessions"),
         108, 48, 57, true, {0, 8, 3, 10},
         {0, 2, 4, 2, 5, 4, 2, 4, 0, 2, 4, 5, 7, 5, 4, 2, 4, 5, 4, 2, 0, 2, 4, 2}, true},
        {QStringLiteral("夏日微风"), QStringLiteral("Snowar Lab"), QStringLiteral("Demo Sessions"),
         96, 32, 62, false, {0, 7, 9, 5}, {2, 4, 5, 4, 2, 0, 1, 2, 4, 2, 0, 1, 2, 4, 5, 4}, true},
        {QStringLiteral("星河入梦"), QStringLiteral("Snowar Studio"), QStringLiteral("Demo Sessions"),
         72, 32, 64, true, {0, 8, 3, 10}, {5, 4, 2, 0, 2, 4, 5, 4, 2, 0, 2, 4, 2, 0, 1, 0}, false},
        {QStringLiteral("旧巷咖啡"), QStringLiteral("Snowar Lab"), QStringLiteral("Demo Sessions"),
         88, 32, 65, false, {0, 9, 5, 7}, {2, 4, 5, 4, 2, 0, 1, 2, 4, 2, 0, 1, 2, 4, 5, 4}, true},
        {QStringLiteral("电子微光"), QStringLiteral("Snowar Lab"), QStringLiteral("Demo Sessions"),
         118, 48, 64, true, {0, 5, 8, 10},
         {4, 2, 0, 2, 4, 5, 4, 2, 0, 2, 4, 5, 7, 5, 4, 2, 0, -1, 2, 4, 2, 0, 4, 2}, true},
    };
    return s;
}

bool synthesize(const TrackSpec &spec, const QString &path, int *durationMs)
{
    const double beatSec = 60.0 / spec.bpm;
    const int beatSamples = int(beatSec * kRate);
    const int bodySamples = beatSamples * spec.beats;
    const int totalSamples = bodySamples + int(0.6 * kRate);
    std::vector<float> mix(size_t(totalSamples), 0.0f);

    static const int majorScale[7] = {0, 2, 4, 5, 7, 9, 11};
    static const int minorScale[7] = {0, 2, 3, 5, 7, 8, 10};
    const int *scale = spec.minorScale ? minorScale : majorScale;
    const int third = spec.minorScale ? 3 : 4;

    std::mt19937 rng(0x5EEDu + unsigned(spec.bpm));

    // 1) 铺底和弦（每和弦 4 拍 = 4*beatSamples）
    const int chordSamples = beatSamples * 4;
    for (int c = 0; c * 4 < spec.beats; ++c) {
        const int chordRoot = spec.root + spec.chords[size_t(c) % spec.chords.size()];
        const int start = c * chordSamples;
        addPad(mix, start, chordSamples + int(0.2 * kRate), midiToFreq(chordRoot), 0.040);
        addPad(mix, start, chordSamples + int(0.2 * kRate), midiToFreq(chordRoot + third), 0.030);
        addPad(mix, start, chordSamples + int(0.2 * kRate), midiToFreq(chordRoot + 7), 0.030);
    }

    // 2) 每拍：低音 + 鼓组
    for (int b = 0; b < spec.beats; ++b) {
        const int start = b * beatSamples;
        const int chordRoot = spec.root + spec.chords[size_t(b / 4) % spec.chords.size()];
        addTone(mix, start, beatSamples, midiToFreq(chordRoot - 12), 0.17, 0.004, 0.30, 0.25, 0.06);

        if (spec.drums) {
            if (b % 4 == 0 || b % 4 == 2)
                addKick(mix, start, b % 4 == 0 ? 0.26 : 0.18);
            if (b % 4 == 2)
                addNoise(mix, start, int(0.09 * kRate), 0.055, 0.03, rng);
            addNoise(mix, start + beatSamples / 2, int(0.03 * kRate), 0.022, 0.012, rng); // 反拍 hi-hat
        } else if (b % 4 == 0) {
            addKick(mix, start, 0.12);
        }
    }

    // 3) 主旋律：半拍一步
    const int stepSamples = beatSamples / 2;
    const int totalSteps = spec.beats * 2;
    for (int i = 0; i < totalSteps; ++i) {
        const int deg = spec.melody[size_t(i) % spec.melody.size()];
        if (deg < 0)
            continue;
        const int octave = deg / 7;
        const int upper = 12 + octave * 12 + scale[deg % 7];
        const int midi = spec.root + upper;
        const int start = i * stepSamples;
        addTone(mix, start, int(stepSamples * 1.9), midiToFreq(midi), 0.185, 0.012, 0.42, 0.30, 0.10);
        addTone(mix, start, int(stepSamples * 1.2), midiToFreq(midi + 12), 0.040, 0.008, 0.22, 0.10, 0.0); // 高八度泛音点缀
    }

    // 4) 归一化 + 首尾淡入淡出
    float peak = 0.0001f;
    for (float v : mix)
        peak = qMax(peak, std::fabs(v));
    const float gain = 0.86f / peak;
    const int fadeIn = int(0.04 * kRate);
    const int fadeOut = int(1.1 * kRate);
    for (int i = 0; i < totalSamples; ++i) {
        float g = gain;
        if (i < fadeIn)
            g *= float(i) / fadeIn;
        if (totalSamples - i < fadeOut)
            g *= float(totalSamples - i) / fadeOut;
        mix[size_t(i)] *= g;
    }

    // 5) 写 16 位 PCM WAV
    const quint32 dataSize = quint32(totalSamples) * 2;
    QByteArray out;
    out.reserve(int(44 + dataSize));
    auto put16 = [&out](quint16 v) {
        out.append(char(v & 0xFF));
        out.append(char((v >> 8) & 0xFF));
    };
    auto put32 = [&out](quint32 v) {
        out.append(char(v & 0xFF));
        out.append(char((v >> 8) & 0xFF));
        out.append(char((v >> 16) & 0xFF));
        out.append(char((v >> 24) & 0xFF));
    };
    put32(0x46464952u); // "RIFF"
    put32(36u + dataSize);
    put32(0x45564157u); // "WAVE"
    put32(0x20746D66u); // "fmt "
    put32(16);
    put16(1);                  // PCM
    put16(1);                  // mono
    put32(quint32(kRate));
    put32(quint32(kRate * 2)); // byte rate
    put16(2);                  // block align
    put16(16);                 // bits
    put32(0x61746164u);        // "data"
    put32(dataSize);
    for (float v : mix) {
        const int s = qBound(-32768, int(std::lround(v * 32767.0)), 32767);
        put16(quint16(qint16(s)));
    }

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    if (f.write(out) != out.size())
        return false;
    f.close();
    if (durationMs)
        *durationMs = int(qint64(totalSamples) * 1000 / kRate);
    return true;
}

} // namespace

namespace {

// 每首演示曲的演示歌词（6 行，按曲长均匀排布）
const char *const *demoLyricLines(int specIndex)
{
    static const char *kLyrics[6][6] = {
        {"初雪落满旧窗台", "风把街灯吹成一排", "把心事折进信纸里", "等一个迟迟不来的春天", "炉火很轻 夜很长", "愿你听见这场雪的声音"},
        {"霓虹在雨里被拉长", "脚步声跟着节拍走", "城市睡去 我还醒着", "把路灯当作星群", "越过人海的边界", "今夜只为自己而唱"},
        {"汽水冒出小小的气泡", "树影在课桌上摇晃", "蝉声把午后拉得很长", "风穿过整条街巷", "把白衬衫吹成帆", "夏天还没有说再见"},
        {"夜色把窗染成深蓝", "银河落进你的眼睛", "数到第三颗星的时候", "梦轻轻推开了门", "把星河折好放进口袋", "晚安 好梦"},
        {"旧巷口那家咖啡店", "奶泡上画着一片云", "靠窗的位置还空着", "黑胶慢慢转过半圈", "把时间泡成一杯拿铁", "午后安静得刚好"},
        {"屏幕亮起蓝色的微光", "节拍在指尖跳跃", "把夜晚切成一小节", "让心跳接管节拍", "光的碎片越飞越远", "我们在黎明前重逢"},
    };
    return kLyrics[qBound(0, specIndex, 5)];
}

// 生成与演示曲同名的 .lrc 歌词文件（已存在则保留，用户可自行替换）
void writeDemoLrc(const QString &lrcPath, const TrackSpec &spec, int specIndex, int durationMs)
{
    if (QFileInfo::exists(lrcPath) || durationMs <= 0)
        return;
    auto stamp = [](int ms) {
        return QStringLiteral("%1:%2.%3")
            .arg(ms / 60000, 2, 10, QLatin1Char('0'))
            .arg((ms / 1000) % 60, 2, 10, QLatin1Char('0'))
            .arg((ms % 1000) / 10, 2, 10, QLatin1Char('0'));
    };

    const char *const *lines = demoLyricLines(specIndex);
    const int n = 6;
    const int first = 900;
    const int last = qMax(first + 600, durationMs - 2200);

    QString content;
    content += QStringLiteral("[ti:%1]\n[ar:%2]\n[al:%3]\n").arg(spec.title, spec.artist, spec.album);
    content += QStringLiteral("[%1]%2 - %3\n").arg(stamp(300)).arg(spec.title, spec.artist);
    for (int i = 0; i < n; ++i) {
        const int t = first + (last - first) * i / (n - 1);
        content += QStringLiteral("[%1]%2\n").arg(stamp(t), QString::fromUtf8(lines[i]));
    }

    QFile f(lrcPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(content.toUtf8());
}

// 生成与演示曲同名的逐字歌词 .yrc（每行按时长均分到每个字，用于逐字高亮效果演示）
void writeDemoYrc(const QString &yrcPath, const TrackSpec &spec, int specIndex, int durationMs)
{
    if (QFileInfo::exists(yrcPath) || durationMs <= 0)
        return;
    const char *const *lines = demoLyricLines(specIndex);
    const int n = 6;
    const int first = 900;
    const int last = qMax(first + 600, durationMs - 2200);

    struct RawLine {
        int start;
        QString text;
    };
    QList<RawLine> raw;
    raw.append(RawLine{300, QStringLiteral("%1 - %2").arg(spec.title, spec.artist)});
    for (int i = 0; i < n; ++i) {
        const int t = first + (last - first) * i / (n - 1);
        raw.append(RawLine{t, QString::fromUtf8(lines[i])});
    }

    QString out;
    for (int li = 0; li < raw.size(); ++li) {
        const int start = raw.at(li).start;
        const int nextStart = (li + 1 < raw.size()) ? raw.at(li + 1).start : qMax(start + 900, durationMs - 300);
        const int lineDur = qMax(400, nextStart - start);
        const QString &text = raw.at(li).text;
        const int len = text.size();
        if (len <= 0)
            continue;
        const int per = qMax(80, lineDur / len);
        out += QStringLiteral("[%1,%2]").arg(start).arg(lineDur);
        for (int k = 0; k < len; ++k) {
            const int wStart = start + k * per;
            const int wDur = (k + 1 < len) ? per : qMax(150, lineDur - k * per);
            out += QStringLiteral("(%1,%2,0)%3").arg(wStart).arg(wDur).arg(text.mid(k, 1));
        }
        out += QLatin1Char('\n');
    }
    QFile f(yrcPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(out.toUtf8());
}

} // namespace

namespace DemoMusic {

QString dataRoot()
{
    return AppPaths::dataRoot();
}

QString musicDir()
{
    const QString p = dataRoot() + QStringLiteral("/music");
    QDir().mkpath(p);
    return p;
}

QString demoDir()
{
    const QString p = musicDir() + QStringLiteral("/demo");
    QDir().mkpath(p);
    return p;
}

QList<Song> tracksByNumber(const QList<Song> &allSongs, const QList<int> &trackNumbers)
{
    QList<Song> out;
    for (int no : trackNumbers) {
        if (no < 1 || no > 6)
            continue;
        const QString id = QStringLiteral("demo:%1").arg(no, 2, 10, QLatin1Char('0'));
        for (const Song &s : allSongs) {
            if (s.id == id) {
                out.append(s);
                break;
            }
        }
    }
    return out;
}

QList<Song> ensureLibrary(const QSet<QString> &skipIds)
{
    QList<Song> list;
    const auto &all = specs();
    const QString dir = demoDir();

    for (size_t i = 0; i < all.size(); ++i) {
        const TrackSpec &spec = all[i];
        const QString songId = QStringLiteral("demo:%1").arg(int(i) + 1, 2, 10, QLatin1Char('0'));
        if (skipIds.contains(songId))
            continue; // 用户已删除的内置演示曲：不重新生成、不返回，启动时也不会入库
        const QString fileName = QStringLiteral("track_%1.wav").arg(int(i) + 1, 2, 10, QLatin1Char('0'));
        const QString path = dir + QLatin1Char('/') + fileName;

        WavInfo info;
        QString err;
        const bool exists = QFileInfo::exists(path) && QFileInfo(path).size() > 44
                            && readWavInfo(path, &info, &err);
        if (!exists) {
            if (!synthesize(spec, path, nullptr))
                continue;
            if (!readWavInfo(path, &info, &err))
                continue;
        }

        Song s;
        s.id = songId;
        s.title = spec.title;
        s.artist = spec.artist;
        s.album = spec.album;
        s.filePath = path;
        s.source = QStringLiteral("demo");
        s.durationMs = wavDurationMs(info);
        // 同步生成同名 .lrc（演示歌词），供歌词页 / 桌面歌词悬浮窗使用
        writeDemoLrc(dir + QLatin1Char('/') + QStringLiteral("track_%1.lrc").arg(int(i) + 1, 2, 10, QLatin1Char('0')),
                     spec, int(i), s.durationMs);
        writeDemoYrc(dir + QLatin1Char('/') + QStringLiteral("track_%1.yrc").arg(int(i) + 1, 2, 10, QLatin1Char('0')),
                     spec, int(i), s.durationMs);
        list << s;
    }
    return list;
}

} // namespace DemoMusic
