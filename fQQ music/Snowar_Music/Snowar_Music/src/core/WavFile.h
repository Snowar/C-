#ifndef SNOWAR_WAVFILE_H
#define SNOWAR_WAVFILE_H

#include <QString>
#include <QtGlobal>

struct WavInfo {
    int sampleRate = 0;
    int channels = 0;
    int bitsPerSample = 0;
    quint32 dataOffset = 0;  // data 块负载在文件中的偏移
    quint32 dataSize = 0;
    quint32 fileSize = 0;
};

// 解析 WAV 头，仅接受 16 位 PCM（当前播放引擎的支持范围）
bool readWavInfo(const QString &path, WavInfo *out, QString *error = nullptr);

// 由 WAV 信息计算时长（毫秒）
int wavDurationMs(const WavInfo &info);

#endif // SNOWAR_WAVFILE_H
