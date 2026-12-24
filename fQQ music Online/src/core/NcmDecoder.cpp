#include "NcmDecoder.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QVector>
#include <utility>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <bcrypt.h>
#endif

namespace {

constexpr qint64 kMaxSectionSize = 64ll * 1024 * 1024; // 单个数据区的保护上限

// 两份固定 AES 密钥（ASCII 字节）
const char kCoreKey[16] = {'h', 'z', 'H', 'R', 'A', 'm', 's', 'o', '5', 'k', 'I', 'n', 'b', 'a', 'x', 'W'};
const char kMetaKey[16] = {'#', '1', '4', 'l', 'j', 'k', '_', '!', '\\', ']', '&', '0', 'U', '<', '\'', '('};

const QByteArray kKeyPrefix("neteasecloudmusic");
const QByteArray kMetaPrefix("163 key(Don't modify):");

struct ParsedHeader {
    QByteArray boxKey; // 派生音频密钥流用的密钥
    NcmMeta meta;
    qint64 audioOffset = 0;
    qint64 audioBytes = 0;
};

bool pkcs7Unpad(QByteArray *data)
{
    if (!data || data->isEmpty())
        return false;
    const int pad = quint8(data->at(data->size() - 1));
    if (pad < 1 || pad > 16 || pad > data->size())
        return false;
    for (int i = data->size() - pad; i < data->size(); ++i) {
        if (quint8(data->at(i)) != quint8(pad))
            return false;
    }
    data->truncate(data->size() - pad);
    return true;
}

// AES-128-ECB 解密（无填充，PKCS#7 由调用方去除）
bool aesEcbDecrypt(const QByteArray &key, const QByteArray &in, QByteArray *out)
{
#ifdef Q_OS_WIN
    if (key.size() != 16 || in.isEmpty() || in.size() % 16 != 0)
        return false;

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    bool ok = false;

    do {
        if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0)
            break;
        if (BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE,
                              reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_ECB)),
                              sizeof(BCRYPT_CHAIN_MODE_ECB), 0) != 0)
            break;

        DWORD objLen = 0, cb = 0;
        if (BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen),
                              sizeof(objLen), &cb, 0) != 0)
            break;
        QVector<UCHAR> keyObj(objLen > 0 ? int(objLen) : 1);
        if (BCryptGenerateSymmetricKey(hAlg, &hKey, keyObj.data(), ULONG(keyObj.size()),
                                       reinterpret_cast<PUCHAR>(const_cast<char *>(key.constData())),
                                       ULONG(key.size()), 0) != 0)
            break;

        out->resize(in.size());
        ULONG outLen = 0;
        const NTSTATUS st = BCryptDecrypt(hKey, reinterpret_cast<PUCHAR>(const_cast<char *>(in.constData())),
                                          ULONG(in.size()), nullptr, nullptr, 0,
                                          reinterpret_cast<PUCHAR>(out->data()), ULONG(out->size()), &outLen, 0);
        if (st != 0)
            break;
        out->resize(int(outLen));
        ok = true;
    } while (false);

    if (hKey)
        BCryptDestroyKey(hKey);
    if (hAlg)
        BCryptCloseAlgorithmProvider(hAlg, 0);
    return ok;
#else
    Q_UNUSED(key);
    Q_UNUSED(in);
    Q_UNUSED(out);
    return false;
#endif
}

// NCM 音频流：标准 RC4 KSA 建盒，但取流公式是固定 S 盒的 256 字节周期变体
struct AudioStreamCipher {
    quint8 ks[256]{};

    bool init(const QByteArray &key)
    {
        if (key.isEmpty())
            return false;
        quint8 s[256];
        for (int i = 0; i < 256; ++i)
            s[i] = quint8(i);
        int j = 0;
        const int n = key.size();
        for (int i = 0; i < 256; ++i) {
            j = (j + s[i] + quint8(key.at(i % n))) & 0xFF;
            std::swap(s[i], s[j]);
        }
        for (int p = 0; p < 256; ++p) {
            const int idx = (p + 1) & 0xFF;
            const int a = s[idx];
            const int b = (a + idx) & 0xFF;
            ks[p] = s[(a + s[b]) & 0xFF];
        }
        return true;
    }

    void apply(char *data, qint64 len, int phase = 0) const
    {
        for (qint64 i = 0; i < len; ++i)
            data[i] ^= char(ks[(phase + i) & 0xFF]);
    }
};

bool readU32(QFile &f, quint32 *v)
{
    uchar b[4];
    if (f.read(reinterpret_cast<char *>(b), 4) != 4)
        return false;
    *v = quint32(b[0]) | (quint32(b[1]) << 8) | (quint32(b[2]) << 16) | (quint32(b[3]) << 24);
    return true;
}

QString sniffAudioExt(const QByteArray &head)
{
    if (head.size() < 4)
        return QString();
    if (head.startsWith("fLaC"))
        return QStringLiteral("flac");
    if (head.size() >= 12 && head.mid(4, 4) == "ftyp")
        return QStringLiteral("m4a");
    if (head.size() >= 12 && head.startsWith("RIFF") && head.mid(8, 4) == "WAVE")
        return QStringLiteral("wav");
    if (head.startsWith("OggS"))
        return QStringLiteral("ogg");
    if (head.startsWith("ID3"))
        return QStringLiteral("mp3");
    if (quint8(head.at(0)) == 0xFF && (quint8(head.at(1)) & 0xE0) == 0xE0)
        return QStringLiteral("mp3"); // MPEG 帧同步字
    return QString();
}

void parseMetaJson(const QByteArray &json, NcmMeta *meta)
{
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject())
        return;
    const QJsonObject o = doc.object();
    meta->title = o.value(QStringLiteral("musicName")).toString();
    meta->album = o.value(QStringLiteral("album")).toString();
    meta->declaredFormat = o.value(QStringLiteral("format")).toString();
    const QJsonValue mid = o.value(QStringLiteral("musicId"));
    meta->musicId = mid.isString() ? mid.toString() : QString::number(qint64(mid.toDouble()));
    meta->durationMs = o.value(QStringLiteral("duration")).toInt();
    meta->bitrate = o.value(QStringLiteral("bitrate")).toInt();

    // artist 可能是 ["名字"]，也可能是 [["名字", id], ...]
    auto collect = [&](const QJsonValue &artistsVal) {
        QStringList names;
        for (const QJsonValue &v : artistsVal.toArray()) {
            if (v.isString())
                names << v.toString();
            else if (v.isArray() && !v.toArray().isEmpty())
                names << v.toArray().first().toString();
        }
        return names.join(QStringLiteral(" / "));
    };
    meta->artist = collect(o.value(QStringLiteral("artist")));
    if (meta->artist.isEmpty())
        meta->artist = collect(o.value(QStringLiteral("artists")));
}

// 元数据区：XOR 0x63 → 去 163 key 前缀 → Base64 → AES-128-ECB(metaKey) → 去填充 → 去 music: 前缀 → JSON
bool parseMeta(const QByteArray &blob, NcmMeta *meta)
{
    if (blob.isEmpty())
        return true;
    QByteArray b = blob;
    for (char &c : b)
        c ^= 0x63;
    if (!b.startsWith(kMetaPrefix))
        return false;
    const QByteArray b64 = QByteArray::fromBase64(b.mid(kMetaPrefix.size()));
    if (b64.isEmpty() || b64.size() % 16 != 0)
        return false;
    QByteArray plain;
    if (!aesEcbDecrypt(QByteArray(kMetaKey, 16), b64, &plain))
        return false;
    if (!pkcs7Unpad(&plain))
        return false;
    if (plain.startsWith("music:"))
        plain = plain.mid(6);
    else if (plain.startsWith("dj:"))
        plain = plain.mid(3);
    else
        return false;
    parseMetaJson(plain, meta);
    return true;
}

bool parseHeader(QFile &f, ParsedHeader *h, QString *error)
{
    auto fail = [&](const QString &m) {
        if (error)
            *error = m;
        return false;
    };

    if (!f.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("无法打开文件"));
    const qint64 fileSize = f.size();
    if (fileSize < 64)
        return fail(QStringLiteral("文件过小，不是有效的 NCM 文件"));

    if (f.read(8) != QByteArray("CTENFDAM"))
        return fail(QStringLiteral("不是 NCM 文件（缺少 CTENFDAM 标识）"));
    if (!f.seek(f.pos() + 2))
        return fail(QStringLiteral("NCM 头部不完整"));

    quint32 keyLen = 0;
    if (!readU32(f, &keyLen))
        return fail(QStringLiteral("NCM 头部不完整（缺少密钥区长度）"));
    if (keyLen == 0 || keyLen % 16 != 0 || keyLen > 1024 * 1024 || f.pos() + keyLen > fileSize)
        return fail(QStringLiteral("NCM 密钥区长度异常，文件可能已损坏"));
    const QByteArray keyBlob = f.read(keyLen);
    if (keyBlob.size() != int(keyLen))
        return fail(QStringLiteral("NCM 密钥区读取不完整"));

    quint32 metaLen = 0;
    if (!readU32(f, &metaLen))
        return fail(QStringLiteral("NCM 头部不完整（缺少元数据区长度）"));
    if (metaLen > 16 * 1024 * 1024 || f.pos() + metaLen > fileSize)
        return fail(QStringLiteral("NCM 元数据区长度异常，文件可能已损坏"));
    const QByteArray metaBlob = f.read(metaLen);
    if (metaBlob.size() != int(metaLen))
        return fail(QStringLiteral("NCM 元数据区读取不完整"));

    // 密钥区：XOR 0x64 → AES-128-ECB(coreKey) → 去 PKCS#7 → 去前缀 neteasecloudmusic
    QByteArray kb = keyBlob;
    for (char &c : kb)
        c ^= 0x64;
    QByteArray keyPlain;
    if (!aesEcbDecrypt(QByteArray(kCoreKey, 16), kb, &keyPlain))
        return fail(QStringLiteral("NCM 密钥区 AES 解密失败"));
    if (!pkcs7Unpad(&keyPlain))
        return fail(QStringLiteral("NCM 密钥区填充无效（可能不是标准 NCM）"));
    if (!keyPlain.startsWith(kKeyPrefix))
        return fail(QStringLiteral("NCM 密钥区前缀校验失败（可能是不受支持的新变体）"));
    h->boxKey = keyPlain.mid(kKeyPrefix.size());
    if (h->boxKey.isEmpty())
        return fail(QStringLiteral("NCM 音频流密钥为空"));

    // 元数据区损坏不致命：当作没有元数据继续解音频
    if (parseMeta(metaBlob, &h->meta)) {
        // 已填充 meta
    }

    // 封面区头部：CRC32(4) + 封面版本(1) + 封面帧总长(4) + 实际图片长度(4)
    if (f.pos() + 13 + 4 > fileSize)
        return fail(QStringLiteral("NCM 封面区头部不完整"));
    if (!f.seek(f.pos() + 4 + 1))
        return fail(QStringLiteral("NCM 封面区定位失败"));
    quint32 coverFrameLen = 0, imageLen = 0;
    if (!readU32(f, &coverFrameLen) || !readU32(f, &imageLen))
        return fail(QStringLiteral("NCM 封面区长度字段缺失"));
    if (imageLen > coverFrameLen || coverFrameLen > kMaxSectionSize)
        return fail(QStringLiteral("NCM 封面区长度异常（文件可能损坏或是新变体）"));

    // 音频起点 = image_len 字段末尾 + 整个封面帧长度
    // （旧文件 image_len == cover_frame_len；新文件 image_len 常为 0，帧内有预留填充需一并跳过）
    h->audioOffset = f.pos() + qint64(coverFrameLen);
    if (h->audioOffset >= fileSize)
        return fail(QStringLiteral("NCM 中没有音频数据"));
    h->audioBytes = fileSize - h->audioOffset;
    return true;
}

} // namespace

namespace NcmDecoder {

bool isNcmFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    return f.read(8) == QByteArray("CTENFDAM");
}

bool inspectFile(const QString &path, QString *innerExt, NcmMeta *meta, QString *error)
{
    QFile f(path);
    ParsedHeader h;
    if (!parseHeader(f, &h, error))
        return false;
    if (meta)
        *meta = h.meta;

    AudioStreamCipher cipher;
    if (!cipher.init(h.boxKey)) {
        if (error)
            *error = QStringLiteral("NCM 音频流密钥初始化失败");
        return false;
    }
    if (!f.seek(h.audioOffset)) {
        if (error)
            *error = QStringLiteral("无法定位 NCM 音频数据");
        return false;
    }
    QByteArray head = f.read(16);
    if (head.isEmpty()) {
        if (error)
            *error = QStringLiteral("NCM 中没有音频数据");
        return false;
    }
    cipher.apply(head.data(), head.size());

    const QString ext = sniffAudioExt(head);
    if (ext.isEmpty()) {
        if (error)
            *error = QStringLiteral("解密后的音频头无法识别（文件损坏或不受支持的 NCM 变体）");
        return false;
    }
    if (innerExt)
        *innerExt = ext;
    return true;
}

bool decodeFile(const QString &path, QByteArray *audio, QString *innerExt, NcmMeta *meta, QString *error)
{
    QFile f(path);
    ParsedHeader h;
    if (!parseHeader(f, &h, error))
        return false;
    if (meta)
        *meta = h.meta;

    if (h.audioBytes > kMaxSectionSize) {
        if (error)
            *error = QStringLiteral("NCM 音频数据过大，已超出支持范围");
        return false;
    }
    AudioStreamCipher cipher;
    if (!cipher.init(h.boxKey)) {
        if (error)
            *error = QStringLiteral("NCM 音频流密钥初始化失败");
        return false;
    }
    if (!f.seek(h.audioOffset)) {
        if (error)
            *error = QStringLiteral("无法定位 NCM 音频数据");
        return false;
    }
    QByteArray data = f.read(h.audioBytes);
    if (data.size() != int(h.audioBytes)) {
        if (error)
            *error = QStringLiteral("NCM 音频数据读取不完整");
        return false;
    }
    cipher.apply(data.data(), data.size());

    const QString ext = sniffAudioExt(data.left(16));
    if (ext.isEmpty()) {
        if (error)
            *error = QStringLiteral("解密后的音频头无法识别（文件损坏或不受支持的 NCM 变体）");
        return false;
    }
    if (audio)
        *audio = data;
    if (innerExt)
        *innerExt = ext;
    return true;
}

} // namespace NcmDecoder
