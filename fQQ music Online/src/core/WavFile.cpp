#include "WavFile.h"

#include <QFile>
#include <QtEndian>

namespace {

bool fail(QString *error, const QString &msg)
{
    if (error)
        *error = msg;
    return false;
}

quint32 le32(const QByteArray &b, int off)
{
    return qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(b.constData() + off));
}

quint16 le16(const QByteArray &b, int off)
{
    return qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(b.constData() + off));
}

} // namespace

bool readWavInfo(const QString &path, WavInfo *out, QString *error)
{
    if (!out)
        return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(error, QStringLiteral("无法打开文件：%1").arg(path));

    const quint32 fileSize = quint32(f.size());
    if (fileSize < 44)
        return fail(error, QStringLiteral("文件过小，不是有效的 WAV 音频"));

    const QByteArray head = f.read(12);
    if (head.size() < 12 || head.left(4) != "RIFF" || head.mid(8, 4) != "WAVE")
        return fail(error, QStringLiteral("不是标准的 RIFF/WAVE 文件"));

    WavInfo info;
    info.fileSize = fileSize;
    bool gotFmt = false;
    bool gotData = false;

    while (!f.atEnd()) {
        const QByteArray ch = f.read(8);
        if (ch.size() < 8)
            break;
        const QByteArray id = ch.left(4);
        const quint32 size = le32(ch, 4);

        if (id == "fmt ") {
            const QByteArray fmt = f.read(qMin<quint32>(size, 40));
            if (fmt.size() < 16)
                return fail(error, QStringLiteral("fmt 块损坏"));
            const quint16 audioFormat = le16(fmt, 0);
            info.channels = le16(fmt, 2);
            info.sampleRate = int(le32(fmt, 4));
            info.bitsPerSample = le16(fmt, 14);
            if (audioFormat != 1)
                return fail(error, QStringLiteral("仅支持 PCM 编码的 WAV（当前为压缩/浮点格式）"));
            if (info.bitsPerSample != 16)
                return fail(error, QStringLiteral("仅支持 16 位 PCM WAV（当前为 %1 位）").arg(info.bitsPerSample));
            if (info.channels < 1 || info.channels > 2)
                return fail(error, QStringLiteral("仅支持单声道/立体声 WAV"));
            if (info.sampleRate < 8000 || info.sampleRate > 192000)
                return fail(error, QStringLiteral("不支持的采样率：%1 Hz").arg(info.sampleRate));
            gotFmt = true;
            if (size % 2)
                f.seek(f.pos() + 1);
        } else if (id == "data") {
            info.dataOffset = quint32(f.pos());
            const quint32 remain = fileSize > info.dataOffset ? fileSize - info.dataOffset : 0;
            info.dataSize = qMin(size, remain);
            gotData = true;
            break;
        } else {
            f.seek(f.pos() + size + (size % 2));
        }
    }

    if (!gotFmt)
        return fail(error, QStringLiteral("WAV 缺少 fmt 块"));
    if (!gotData || info.dataSize == 0)
        return fail(error, QStringLiteral("WAV 缺少音频数据"));

    const quint32 frameBytes = quint32(info.channels) * 2u;
    info.dataSize -= info.dataSize % frameBytes; // 对齐到整数帧
    if (info.dataSize == 0)
        return fail(error, QStringLiteral("WAV 音频数据为空"));

    *out = info;
    return true;
}

int wavDurationMs(const WavInfo &info)
{
    if (info.sampleRate <= 0 || info.channels <= 0)
        return 0;
    const double frames = double(info.dataSize) / double(info.channels * 2);
    return int(frames * 1000.0 / double(info.sampleRate));
}
