#ifndef SNOWAR_NCMDECODER_H
#define SNOWAR_NCMDECODER_H

#include <QByteArray>
#include <QString>

// 网易云音乐 NCM 容器解密（经典版本）：还原内层音频（MP3 / FLAC 等）与歌曲元数据。
// 不依赖第三方库：AES-128-ECB 使用 Windows BCrypt，Base64 使用 Qt，其余算法自实现。
struct NcmMeta {
    QString title;
    QString artist;
    QString album;
    QString declaredFormat; // 元数据 JSON 中的 format 字段（仅参考，实际以解密后音频头为准）
    QString musicId;
    int durationMs = 0;
    int bitrate = 0;
};

namespace NcmDecoder {

// 仅按文件头魔数判断是否 NCM
bool isNcmFile(const QString &path);

// 轻量检查（导入校验用）：解析容器头/元数据，仅解密开头少量音频探测内层格式
bool inspectFile(const QString &path, QString *innerExt, NcmMeta *meta, QString *error = nullptr);

// 完整解密：audio 输出内层音频明文，innerExt 输出扩展名（mp3 / flac / m4a / wav / aac）
bool decodeFile(const QString &path, QByteArray *audio, QString *innerExt, NcmMeta *meta,
                QString *error = nullptr);

} // namespace NcmDecoder

#endif // SNOWAR_NCMDECODER_H
