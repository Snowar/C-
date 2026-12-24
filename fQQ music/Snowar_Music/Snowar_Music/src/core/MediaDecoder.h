#ifndef SNOWAR_MEDIADECODER_H
#define SNOWAR_MEDIADECODER_H

#include <QByteArray>
#include <QString>
#include <QStringList>

// 统一解码层：把各种本地音频（WAV / MP3 / FLAC / M4A / AAC / 网易云 NCM）
// 解码为 16 位 PCM，供 WaveOutPlayer 播放。
// - WAV：内置解析器（16 位 PCM 直读，其他位深回退 Media Foundation）
// - NCM：先由 NcmDecoder 解密得到内层音频，再按内层格式解码
// - 其余：Windows Media Foundation SourceReader（系统自带解码器）
namespace MediaDecoder {

struct MediaInfo {
    QString format;    // wav / mp3 / flac / m4a / aac / ncm(mp3) ...
    int durationMs = 0;
    QString title;     // 仅 NCM 等带内嵌标签的格式才有
    QString artist;
    QString album;
    QString neteaseId; // NCM 元数据里的网易云歌曲 ID（用于联网获取逐字歌词）
};

struct DecodedAudio {
    QByteArray pcm;    // 16 位有符号小端交错 PCM
    int sampleRate = 0;
    int channels = 0;
    int durationMs = 0;
};

QStringList supportedExtensions(); // wav / mp3 / flac / m4a / aac / ncm
QString fileDialogFilter();

// 导入校验 / 时长探测（不整段解码；NCM 读取容器元数据与内层格式）
bool inspect(const QString &path, MediaInfo *info, QString *error = nullptr);

// 完整解码为 16 位 PCM
bool decode(const QString &path, DecodedAudio *out, QString *error = nullptr);

} // namespace MediaDecoder

#endif // SNOWAR_MEDIADECODER_H
