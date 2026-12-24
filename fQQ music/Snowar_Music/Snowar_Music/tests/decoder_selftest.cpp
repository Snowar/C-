// Snowar Music 解码器自测（控制台程序，不依赖 Qt Widgets）
// 覆盖：WAV 合成→探测/解码；NCM 构造（内嵌 MP3）→ 往返解密；MediaDecoder 解码 MP3 / NCM；
//       损坏文件与不支持格式的报错。
// 用法：Snowar_DecoderSelftest <mp3样本路径>
//   构建：cmake -S . -B build-tests -G Ninja -DSNOWAR_BUILD_TESTS=ON && cmake --build build-tests
//   运行：build-tests/Snowar_DecoderSelftest.exe "D:\samples\horse.mp3"

#include "MediaDecoder.h"
#include "NcmDecoder.h"
#include "WavFile.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <cmath>
#include <cstdint>

#ifdef WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <bcrypt.h>
#endif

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

// ---------------------------------------------------------------- 测试用 AES 加密（BCrypt）
static QByteArray aesEcbEncrypt(const QByteArray &key16, const QByteArray &in)
{
    QByteArray out = in;
#ifdef WIN32
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    DWORD objLen = 0, cb = 0;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0)
        return QByteArray();
    BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE,
                      reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_ECB)),
                      sizeof(BCRYPT_CHAIN_MODE_ECB), 0);
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen), sizeof(objLen), &cb, 0);
    QByteArray keyObj(int(objLen), '\0');
    BCryptGenerateSymmetricKey(hAlg, &hKey, reinterpret_cast<PUCHAR>(keyObj.data()), objLen,
                               reinterpret_cast<PUCHAR>(const_cast<char *>(key16.constData())), ULONG(key16.size()), 0);
    ULONG outLen = 0;
    BCryptEncrypt(hKey, reinterpret_cast<PUCHAR>(const_cast<char *>(in.constData())), ULONG(in.size()),
                  nullptr, nullptr, 0, reinterpret_cast<PUCHAR>(out.data()), ULONG(out.size()), &outLen, 0);
    out.resize(int(outLen));
    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAlg, 0);
#else
    Q_UNUSED(key16);
#endif
    return out;
}

static QByteArray pkcs7Pad(const QByteArray &in)
{
    const int pad = 16 - (in.size() % 16);
    QByteArray out = in;
    for (int i = 0; i < pad; ++i)
        out.append(char(pad));
    return out;
}

static void appendLe32(QByteArray &b, quint32 v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
    b.append(char((v >> 16) & 0xFF));
    b.append(char((v >> 24) & 0xFF));
}

// 测试侧独立实现的 NCM 加密（与解析规范一致，用于往返测试）
static QByteArray buildNcm(const QByteArray &audio, const QByteArray &boxKey, bool modernCoverFrame)
{
    static const char kCoreKey[16] = {'h', 'z', 'H', 'R', 'A', 'm', 's', 'o', '5', 'k', 'I', 'n', 'b', 'a', 'x', 'W'};
    static const char kMetaKey[16] = {'#', '1', '4', 'l', 'j', 'k', '_', '!', '\\', ']', '&', '0', 'U', '<', '\'', '('};

    // 1) 密钥区
    QByteArray keyBlob = aesEcbEncrypt(QByteArray(kCoreKey, 16), pkcs7Pad(QByteArray("neteasecloudmusic") + boxKey));
    for (char &c : keyBlob)
        c ^= 0x64;

    // 2) 元数据区
    const QByteArray json = QByteArrayLiteral(
        "{\"musicName\":\"测试歌曲 NCM\",\"artist\":[[\"测试歌手\",1],[\"第二歌手\",2]],"
        "\"album\":\"测试专辑\",\"duration\":12345,\"format\":\"mp3\",\"musicId\":\"987654\",\"bitrate\":320000}");
    QByteArray metaPlain = QByteArray("music:") + json;
    const QByteArray cipher = aesEcbEncrypt(QByteArray(kMetaKey, 16), pkcs7Pad(metaPlain));
    QByteArray metaBlob = QByteArray("163 key(Don't modify):") + cipher.toBase64();
    for (char &c : metaBlob)
        c ^= 0x63;

    // 3) 音频流：KSA 建盒 + 256 字节周期密钥流
    quint8 s[256];
    for (int i = 0; i < 256; ++i)
        s[i] = quint8(i);
    int j = 0;
    for (int i = 0; i < 256; ++i) {
        j = (j + s[i] + quint8(boxKey.at(i % boxKey.size()))) & 0xFF;
        quint8 t = s[i];
        s[i] = s[j];
        s[j] = t;
    }
    QByteArray ks(256, '\0');
    for (int p = 0; p < 256; ++p) {
        const int idx = (p + 1) & 0xFF;
        const int a = s[idx];
        const int b = (a + idx) & 0xFF;
        ks[p] = char(s[(a + s[b]) & 0xFF]);
    }
    QByteArray enc = audio;
    for (int i = 0; i < enc.size(); ++i)
        enc[i] = char(enc.at(i) ^ ks.at(i & 0xFF));

    // 4) 容器
    QByteArray cover = QByteArray("\xFF\xD8\xFF\xE0", 4) + QByteArray(60, 'C'); // 伪 JPEG
    const quint32 coverFrameLen = modernCoverFrame ? 8192 : quint32(cover.size());
    const quint32 imageLen = modernCoverFrame ? 0 : quint32(cover.size());

    QByteArray out;
    out += QByteArray("CTENFDAM");
    out += QByteArray("\x01\x70", 2);
    appendLe32(out, quint32(keyBlob.size()));
    out += keyBlob;
    appendLe32(out, quint32(metaBlob.size()));
    out += metaBlob;
    appendLe32(out, 0u);        // CRC32（不校验）
    out.append(char(1));        // 封面版本
    appendLe32(out, coverFrameLen);
    appendLe32(out, imageLen);
    if (!modernCoverFrame)
        out += cover;           // 旧式：image_len == cover_frame_len，无填充
    else
        out += QByteArray(int(coverFrameLen), '\0'); // 新式：image_len=0，整帧预留
    out += enc;
    return out;
}

// 生成一小段 16 位单声道 WAV 数据（440Hz，0.2 秒）
static QByteArray buildWav(int rate, int ms)
{
    const int frames = rate * ms / 1000;
    QByteArray data(frames * 2, '\0');
    qint16 *p = reinterpret_cast<qint16 *>(data.data());
    for (int i = 0; i < frames; ++i)
        p[i] = qint16(8000 * std::sin(2.0 * 3.14159265358979323846 * 440.0 * i / rate));
    QByteArray out;
    out += QByteArray("RIFF");
    appendLe32(out, quint32(36 + data.size()));
    out += QByteArray("WAVE");
    out += QByteArray("fmt ");
    appendLe32(out, 16);
    out.append(char(1)).append(char(0)); // PCM
    out.append(char(1)).append(char(0)); // mono
    appendLe32(out, quint32(rate));
    appendLe32(out, quint32(rate * 2));
    out.append(char(2)).append(char(0));
    out.append(char(16)).append(char(0));
    out += QByteArray("data");
    appendLe32(out, quint32(data.size()));
    out += data;
    return out;
}

static bool writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(data) == data.size();
}

int main(int argc, char **argv)
{
    QTextStream out(stdout);
    out.setEncoding(QStringConverter::Utf8);
    const QString tmpDir = QDir::tempPath() + QStringLiteral("/snowar_selftest");
    QDir().mkpath(tmpDir);

    // ============ 1. WAV 合成 → inspect / decode ============
    const QString wavPath = tmpDir + QStringLiteral("/tone.wav");
    check(writeFile(wavPath, buildWav(22050, 200)), QStringLiteral("写出测试 WAV"));

    MediaDecoder::MediaInfo wavInfo;
    QString err;
    check(MediaDecoder::inspect(wavPath, &wavInfo, &err), QStringLiteral("inspect(WAV)"), err);
    check(wavInfo.format == QLatin1String("wav") && qAbs(wavInfo.durationMs - 200) <= 2,
          QStringLiteral("WAV 格式与时长"), QStringLiteral("format=%1 dur=%2").arg(wavInfo.format).arg(wavInfo.durationMs));

    MediaDecoder::DecodedAudio wavAudio;
    check(MediaDecoder::decode(wavPath, &wavAudio, &err), QStringLiteral("decode(WAV)"), err);
    check(wavAudio.sampleRate == 22050 && wavAudio.channels == 1 && wavAudio.pcm.size() == 22050 * 200 / 1000 * 2,
          QStringLiteral("WAV PCM 参数"), QStringLiteral("rate=%1 ch=%2 bytes=%3").arg(wavAudio.sampleRate).arg(wavAudio.channels).arg(wavAudio.pcm.size()));

    // ============ 2. 不支持格式 & 损坏文件 ============
    const QString txtPath = tmpDir + QStringLiteral("/not_audio.txt");
    writeFile(txtPath, QByteArray("hello snowar"));
    MediaDecoder::MediaInfo badInfo;
    QString badErr;
    check(!MediaDecoder::inspect(txtPath, &badInfo, &badErr) && !badErr.isEmpty(),
          QStringLiteral("不支持格式应报错"), badErr);
    check(!MediaDecoder::decode(txtPath, &wavAudio, &badErr), QStringLiteral("decode 不支持格式应失败"));

    const QString fakeNcm = tmpDir + QStringLiteral("/fake.ncm");
    writeFile(fakeNcm, QByteArray("NOTNCMDATA") + QByteArray(200, 'x'));
    check(!NcmDecoder::isNcmFile(fakeNcm), QStringLiteral("伪 NCM 魔数识别为否"));
    QString inner;
    NcmMeta meta;
    check(!NcmDecoder::decodeFile(fakeNcm, nullptr, &inner, &meta, &badErr) && !badErr.isEmpty(),
          QStringLiteral("伪 NCM 解密报错"), badErr);

    // ============ 3. 真实 MP3（若提供样本） → MP3 解码 + NCM 往返 ============
    if (argc >= 2) {
        QFile mf(QString::fromLocal8Bit(argv[1]));
        QByteArray mp3;
        if (mf.open(QIODevice::ReadOnly))
            mp3 = mf.readAll();
        check(!mp3.isEmpty(), QStringLiteral("读取 MP3 样本"), QString::fromLocal8Bit(argv[1]));

        if (!mp3.isEmpty()) {
            MediaDecoder::MediaInfo mp3Info;
            err.clear();
            check(MediaDecoder::inspect(QString::fromLocal8Bit(argv[1]), &mp3Info, &err),
                  QStringLiteral("inspect(MP3)"), err);
            out << "       mp3: format=" << mp3Info.format << " duration=" << mp3Info.durationMs << " ms\n";

            MediaDecoder::DecodedAudio mp3Audio;
            err.clear();
            const bool mp3ok = MediaDecoder::decode(QString::fromLocal8Bit(argv[1]), &mp3Audio, &err);
            check(mp3ok, QStringLiteral("decode(MP3)"), err);
            if (mp3ok) {
                out << "       pcm: rate=" << mp3Audio.sampleRate << " ch=" << mp3Audio.channels
                    << " bytes=" << mp3Audio.pcm.size() << " dur=" << mp3Audio.durationMs << " ms\n";
                check(mp3Audio.sampleRate >= 8000 && (mp3Audio.channels == 1 || mp3Audio.channels == 2)
                          && !mp3Audio.pcm.isEmpty() && mp3Audio.durationMs > 500,
                      QStringLiteral("MP3 解码 PCM 有效"));
            }

            // 两种封面布局的 NCM 往返
            for (int variant = 0; variant < 2; ++variant) {
                const bool modern = (variant == 1);
                const QByteArray boxKey = QByteArray("SnowarBoxKey_2026!"); // 18 字节任意密钥
                const QByteArray ncm = buildNcm(mp3, boxKey, modern);
                const QString ncmPath = tmpDir + (modern ? QStringLiteral("/modern.ncm") : QStringLiteral("/classic.ncm"));
                // 可选：argv[2] 指定输出路径时，把“新封面布局”的 NCM 样本保留到该路径（用于界面手工/自动化导入测试）
                if (modern && argc >= 3)
                    writeFile(QString::fromLocal8Bit(argv[2]), ncm);
                check(writeFile(ncmPath, ncm), QStringLiteral("写出 NCM 样本 (%1)").arg(modern ? QStringLiteral("新封面帧布局") : QStringLiteral("旧封面布局")));

                // 头部/元数据检查
                QString ncmInner;
                NcmMeta ncmMeta;
                err.clear();
                check(NcmDecoder::inspectFile(ncmPath, &ncmInner, &ncmMeta, &err),
                      QStringLiteral("NcmDecoder::inspectFile"), err);
                check(ncmInner == QLatin1String("mp3"), QStringLiteral("识别内层格式为 mp3"), ncmInner);
                check(ncmMeta.title == QStringLiteral("测试歌曲 NCM") && ncmMeta.artist == QStringLiteral("测试歌手 / 第二歌手")
                          && ncmMeta.album == QStringLiteral("测试专辑") && ncmMeta.durationMs == 12345
                          && ncmMeta.musicId == QLatin1String("987654"),
                      QStringLiteral("NCM 元数据解析"),
                      QStringLiteral("title=%1 artist=%2 album=%3 dur=%4 id=%5")
                          .arg(ncmMeta.title, ncmMeta.artist, ncmMeta.album)
                          .arg(ncmMeta.durationMs)
                          .arg(ncmMeta.musicId));

                // 完整解密：与原始 MP3 字节一致
                QByteArray plain;
                QString ext;
                err.clear();
                const bool decOk = NcmDecoder::decodeFile(ncmPath, &plain, &ext, &ncmMeta, &err);
                check(decOk, QStringLiteral("NcmDecoder::decodeFile"), err);
                check(ext == QLatin1String("mp3") && plain == mp3,
                      QStringLiteral("NCM 解密音频与原 MP3 逐字节一致"),
                      QStringLiteral("ext=%1 plain=%2 mp3=%3").arg(ext).arg(plain.size()).arg(mp3.size()));

                // 经 MediaDecoder 端到端
                MediaDecoder::DecodedAudio ncmAudio;
                err.clear();
                const bool ncmDecodeOk = MediaDecoder::decode(ncmPath, &ncmAudio, &err);
                check(ncmDecodeOk, QStringLiteral("MediaDecoder::decode(NCM)"), err);
                check(mp3ok && ncmDecodeOk && ncmAudio.sampleRate == mp3Audio.sampleRate
                          && ncmAudio.channels == mp3Audio.channels && ncmAudio.pcm == mp3Audio.pcm,
                      QStringLiteral("NCM 解码 PCM 与 MP3 直接解码一致"));

                MediaDecoder::MediaInfo ncmInfo;
                err.clear();
                check(MediaDecoder::inspect(ncmPath, &ncmInfo, &err), QStringLiteral("MediaDecoder::inspect(NCM)"), err);
                check(ncmInfo.format == QLatin1String("ncm(mp3)") && ncmInfo.durationMs == 12345
                          && ncmInfo.title == QStringLiteral("测试歌曲 NCM"),
                      QStringLiteral("NCM inspect 元数据/时长"), QStringLiteral("fmt=%1 dur=%2").arg(ncmInfo.format).arg(ncmInfo.durationMs));
            }

            // 截断的 NCM 应失败
            {
                const QByteArray full = buildNcm(mp3, QByteArray("SnowarBoxKey_2026!"), true);
                const QString truncPath = tmpDir + QStringLiteral("/trunc.ncm");
                writeFile(truncPath, full.left(full.size() / 2)); // 截断音频尾部
                QByteArray plain;
                err.clear();
                const bool ok = NcmDecoder::decodeFile(truncPath, &plain, nullptr, nullptr, &err);
                // 截断音频本身不会被容器层发现（没有完整性校验），这里验证至少不崩溃且拿到数据
                // 真正要保证失败的是“结构区被截断”的情况：
                writeFile(truncPath, full.left(60));
                err.clear();
                check(!NcmDecoder::inspectFile(truncPath, nullptr, nullptr, &err) && !err.isEmpty(),
                      QStringLiteral("结构截断的 NCM 应报错"), err);
                Q_UNUSED(ok);
            }
        }
    } else {
        out << "[SKIP] 未提供 MP3 样本路径，跳过 MP3 / NCM 相关用例\n";
    }

    // ============ 4. 可选：真实 NCM 样本（argv[3]）端到端验证 ============
    if (argc >= 4) {
        const QString realNcm = QString::fromLocal8Bit(argv[3]);
        out << "\n---- 真实 NCM 样本：" << realNcm << "\n";
        QString inner;
        NcmMeta rm;
        QString e;
        check(NcmDecoder::inspectFile(realNcm, &inner, &rm, &e), QStringLiteral("真实 NCM: inspectFile"), e);
        out << "       inner=" << inner << " title=" << rm.title << " artist=" << rm.artist
            << " album=" << rm.album << " dur=" << rm.durationMs << " fmt=" << rm.declaredFormat << "\n";

        QByteArray plain;
        QString ext;
        e.clear();
        const bool okDec = NcmDecoder::decodeFile(realNcm, &plain, &ext, nullptr, &e);
        check(okDec, QStringLiteral("真实 NCM: decodeFile"), e);
        if (okDec) {
            out << "       decrypted bytes=" << plain.size() << " ext=" << ext
                << " head=" << plain.left(4).toHex() << "\n";
            check(ext == QLatin1String("mp3") || ext == QLatin1String("flac"),
                  QStringLiteral("真实 NCM 内层格式为 mp3/flac"), ext);
        }

        MediaDecoder::DecodedAudio a;
        e.clear();
        const bool okPlay = MediaDecoder::decode(realNcm, &a, &e);
        check(okPlay, QStringLiteral("真实 NCM: MediaDecoder::decode"), e);
        if (okPlay)
            out << "       pcm: rate=" << a.sampleRate << " ch=" << a.channels
                << " bytes=" << a.pcm.size() << " dur=" << a.durationMs << " ms\n";

        MediaDecoder::MediaInfo mi;
        e.clear();
        check(MediaDecoder::inspect(realNcm, &mi, &e), QStringLiteral("真实 NCM: MediaDecoder::inspect"), e);
        out << "       info: format=" << mi.format << " dur=" << mi.durationMs
            << " title=" << mi.title << " album=" << mi.album << "\n";
    }

    QDir(tmpDir).removeRecursively();
    out << "\n==== 结果：通过 " << g_pass << " 项，失败 " << g_fail << " 项 ====\n";
    return g_fail == 0 ? 0 : 1;
}
