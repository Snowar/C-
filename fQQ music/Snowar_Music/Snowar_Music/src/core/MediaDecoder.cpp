#include "MediaDecoder.h"

#include "NcmDecoder.h"
#include "WavFile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <mfapi.h>
#  include <mfidl.h>
#  include <mfreadwrite.h>
#  include <mferror.h>
#endif

namespace {

QString hexHr(HRESULT hr)
{
    return QStringLiteral("0x%1").arg(quint32(hr), 8, 16, QLatin1Char('0'));
}

#ifdef Q_OS_WIN
// COM + Media Foundation 生命周期守护（每次调用自洽，避免全局状态）
struct MfSession {
    bool coInited = false;
    bool mfStarted = false;
    bool valid = false;

    MfSession()
    {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr))
            coInited = true;
        else if (hr != RPC_E_CHANGED_MODE) // 线程已用其它模型初始化过：沿用现有套间即可
            return;
        if (FAILED(MFStartup(MF_VERSION)))
            return;
        mfStarted = true;
        valid = true;
    }

    ~MfSession()
    {
        if (mfStarted)
            MFShutdown();
        if (coInited)
            CoUninitialize();
    }
};

// 用系统媒体解码器把文件解成 16 位 PCM
bool decodeWithMf(const QString &path, MediaDecoder::DecodedAudio *out, QString *error)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return false;
    };

    MfSession session;
    if (!session.valid)
        return fail(QStringLiteral("Media Foundation 初始化失败"));

    const QString nativePath = QDir::toNativeSeparators(path);
    IMFSourceReader *reader = nullptr;
    HRESULT hr = MFCreateSourceReaderFromURL(reinterpret_cast<LPCWSTR>(nativePath.utf16()), nullptr, &reader);
    if (FAILED(hr) || !reader)
        return fail(QStringLiteral("无法识别的音频文件或格式不受支持（Media Foundation %1）").arg(hexHr(hr)));

    bool ok = false;
    do {
        // 请求 16 位 PCM 输出
        IMFMediaType *want = nullptr;
        MFCreateMediaType(&want);
        want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        want->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        hr = reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, want);
        want->Release();
        want = nullptr;

        if (FAILED(hr)) {
            // 个别解码器不接受指定位深：退回仅指定“PCM”
            MFCreateMediaType(&want);
            want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            hr = reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, want);
            want->Release();
            want = nullptr;
            if (FAILED(hr)) {
                fail(QStringLiteral("该音频无法解码为 PCM，可能编码不受系统支持（%1）").arg(hexHr(hr)));
                break;
            }
        }

        IMFMediaType *cur = nullptr;
        if (FAILED(reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), &cur)) || !cur) {
            fail(QStringLiteral("无法获取解码输出格式"));
            break;
        }
        UINT32 ch = 0, rate = 0, bits = 0;
        GUID sub{};
        cur->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &ch);
        cur->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
        cur->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
        cur->GetGUID(MF_MT_SUBTYPE, &sub);
        cur->Release();

        const bool isPcm = (sub == MFAudioFormat_PCM);
        if (!isPcm || bits != 16 || ch < 1 || ch > 2 || rate < 8000 || rate > 192000) {
            fail(QStringLiteral("解码输出格式不受支持（PCM=%1, %2 位, %3 声道, %4 Hz）")
                     .arg(isPcm ? 1 : 0)
                     .arg(bits)
                     .arg(ch)
                     .arg(rate));
            break;
        }

        const qint64 kMaxPcmBytes = 700ll * 1024 * 1024; // 约 1 小时 CD 音质，防异常膨胀
        QByteArray pcm;
        bool readError = false;
        while (true) {
            DWORD flags = 0;
            LONGLONG ts = 0;
            IMFSample *sample = nullptr;
            hr = reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, &ts, &sample);
            if (FAILED(hr)) {
                fail(QStringLiteral("解码过程中出错（Media Foundation %1）").arg(hexHr(hr)));
                readError = true;
                break;
            }
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                if (sample)
                    sample->Release();
                break;
            }
            if (sample) {
                IMFMediaBuffer *buf = nullptr;
                if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf) {
                    BYTE *data = nullptr;
                    DWORD len = 0;
                    if (SUCCEEDED(buf->Lock(&data, nullptr, &len)) && data && len > 0) {
                        pcm.append(reinterpret_cast<const char *>(data), int(len));
                        buf->Unlock();
                    }
                    buf->Release();
                }
                sample->Release();
            }
            if (pcm.size() > kMaxPcmBytes) {
                fail(QStringLiteral("音频过长，超出当前解码支持范围"));
                readError = true;
                break;
            }
        }
        if (readError)
            break;
        if (pcm.isEmpty()) {
            fail(QStringLiteral("解码结果为空，文件可能已损坏"));
            break;
        }

        const int frameBytes = int(ch) * 2;
        pcm.truncate(pcm.size() - pcm.size() % frameBytes);
        out->pcm = pcm;
        out->sampleRate = int(rate);
        out->channels = int(ch);
        out->durationMs = int(qint64(pcm.size() / frameBytes) * 1000 / qint64(rate));
        ok = true;
    } while (false);

    reader->Release();
    return ok;
}

// 只探测时长（不整段解码）
bool probeWithMf(const QString &path, int *durationMs, QString *error)
{
    MfSession session;
    if (!session.valid) {
        if (error)
            *error = QStringLiteral("Media Foundation 初始化失败");
        return false;
    }
    const QString nativePath = QDir::toNativeSeparators(path);
    IMFSourceReader *reader = nullptr;
    const HRESULT hr = MFCreateSourceReaderFromURL(reinterpret_cast<LPCWSTR>(nativePath.utf16()), nullptr, &reader);
    if (FAILED(hr) || !reader) {
        if (error)
            *error = QStringLiteral("无法识别的音频文件或格式不受支持");
        return false;
    }
    PROPVARIANT var;
    PropVariantInit(&var);
    bool ok = false;
    if (SUCCEEDED(reader->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &var))) {
        if (var.vt == VT_UI8)
            *durationMs = int(var.uhVal.QuadPart / 10000);
        else if (var.vt == VT_I8)
            *durationMs = int(var.hVal.QuadPart / 10000);
        ok = *durationMs >= 0;
    }
    PropVariantClear(&var);
    reader->Release();
    if (!ok && error)
        *error = QStringLiteral("无法读取音频时长（文件损坏或格式不受支持）");
    return ok;
}
#endif // Q_OS_WIN

bool decodeWav(const QString &path, MediaDecoder::DecodedAudio *out, QString *error)
{
    WavInfo info;
    QString err;
    if (!readWavInfo(path, &info, &err)) {
        if (error)
            *error = err;
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || !f.seek(qint64(info.dataOffset))) {
        if (error)
            *error = QStringLiteral("无法读取 WAV 音频数据");
        return false;
    }
    const QByteArray data = f.read(qint64(info.dataSize));
    if (data.size() != int(info.dataSize) || data.isEmpty()) {
        if (error)
            *error = QStringLiteral("WAV 音频数据读取不完整");
        return false;
    }
    out->pcm = data;
    out->sampleRate = info.sampleRate;
    out->channels = info.channels;
    out->durationMs = wavDurationMs(info);
    return true;
}

// NCM 解密后的内层格式是否可继续解码
bool innerDecodable(const QString &innerExt)
{
    return innerExt == QLatin1String("mp3") || innerExt == QLatin1String("flac")
           || innerExt == QLatin1String("m4a") || innerExt == QLatin1String("aac")
           || innerExt == QLatin1String("wav");
}

} // namespace

namespace MediaDecoder {

QStringList supportedExtensions()
{
    return {QStringLiteral("wav"), QStringLiteral("mp3"), QStringLiteral("flac"),
            QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("ncm")};
}

QString fileDialogFilter()
{
    return QStringLiteral(
        "音频文件 (*.wav *.mp3 *.flac *.m4a *.aac *.ncm);;"
        "WAV 音频 (*.wav);;MP3 音频 (*.mp3);;FLAC 音频 (*.flac);;"
        "M4A 音频 (*.m4a);;网易云加密音频 (*.ncm);;所有文件 (*.*)");
}

bool inspect(const QString &path, MediaInfo *info, QString *error)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (!info)
        return false;
    *info = MediaInfo{};

    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile())
        return fail(QStringLiteral("文件不存在"));
    const QString ext = fi.suffix().toLower();

    if (ext == QLatin1String("wav")) {
        WavInfo wi;
        QString err;
        if (!readWavInfo(path, &wi, &err))
            return fail(err);
        info->format = QStringLiteral("wav");
        info->durationMs = wavDurationMs(wi);
        return true;
    }

    if (ext == QLatin1String("ncm") || NcmDecoder::isNcmFile(path)) {
        QString inner;
        NcmMeta meta;
        QString err;
        if (!NcmDecoder::inspectFile(path, &inner, &meta, &err))
            return fail(err);
        if (!innerDecodable(inner))
            return fail(QStringLiteral("NCM 内层音频格式不受支持：%1").arg(inner));
        info->format = QStringLiteral("ncm(%1)").arg(inner);
        info->title = meta.title;
        info->artist = meta.artist;
        info->album = meta.album;
        info->neteaseId = meta.musicId;
        info->durationMs = meta.durationMs;
        if (info->durationMs <= 0) {
            // 元数据里没有时长：完整解码一次取实际时长
            DecodedAudio decoded;
            QString err2;
            if (decode(path, &decoded, &err2))
                info->durationMs = decoded.durationMs;
        }
        return true;
    }

    if (!supportedExtensions().contains(ext) && !NcmDecoder::isNcmFile(path))
        return fail(QStringLiteral("不支持的音频格式（.%1）").arg(ext));

#ifdef Q_OS_WIN
    int dur = 0;
    QString err;
    if (!probeWithMf(path, &dur, &err))
        return fail(err);
    info->format = ext;
    info->durationMs = dur;
    return true;
#else
    return fail(QStringLiteral("当前平台不支持该格式的解码"));
#endif
}

bool decode(const QString &path, DecodedAudio *out, QString *error)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (!out)
        return false;
    *out = DecodedAudio{};

    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile())
        return fail(QStringLiteral("音频文件不存在"));
    const QString ext = fi.suffix().toLower();

    if (ext == QLatin1String("wav")) {
        QString err;
        if (decodeWav(path, out, &err))
            return true;
#ifdef Q_OS_WIN
        // 非 16 位 PCM 的 WAV 交给系统解码器再试一次
        DecodedAudio tmp;
        QString err2;
        if (decodeWithMf(path, &tmp, &err2)) {
            *out = tmp;
            return true;
        }
#endif
        return fail(err);
    }

    if (ext == QLatin1String("ncm") || NcmDecoder::isNcmFile(path)) {
        QByteArray audio;
        QString inner;
        NcmMeta meta;
        QString err;
        if (!NcmDecoder::decodeFile(path, &audio, &inner, &meta, &err))
            return fail(err);
        if (!innerDecodable(inner))
            return fail(QStringLiteral("NCM 内层音频格式不受支持：%1").arg(inner));

        // 解密后的内层音频写入临时文件，再复用统一解码流程
        const QString tmpPath = QDir::tempPath() + QStringLiteral("/snowar_ncm_%1.%2")
                                                        .arg(QUuid::createUuid().toString(QUuid::Id128), inner);
        {
            QFile tmp(tmpPath);
            if (!tmp.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return fail(QStringLiteral("无法创建解码临时文件"));
            if (tmp.write(audio) != audio.size()) {
                tmp.close();
                QFile::remove(tmpPath);
                return fail(QStringLiteral("写入解码临时文件失败"));
            }
        }
        DecodedAudio decoded;
        QString err2;
        const bool ok = decode(tmpPath, &decoded, &err2);
        QFile::remove(tmpPath);
        if (!ok)
            return fail(err2);
        *out = decoded;
        return true;
    }

    if (!supportedExtensions().contains(ext))
        return fail(QStringLiteral("不支持的音频格式（.%1），当前支持 WAV / MP3 / FLAC / M4A / AAC / NCM").arg(ext));

#ifdef Q_OS_WIN
    return decodeWithMf(path, out, error);
#else
    return fail(QStringLiteral("当前平台不支持该格式的解码"));
#endif
}

} // namespace MediaDecoder
