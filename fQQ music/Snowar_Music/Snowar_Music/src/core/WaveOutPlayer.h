#ifndef SNOWAR_WAVEOUTPLAYER_H
#define SNOWAR_WAVEOUTPLAYER_H

#include <QByteArray>
#include <QObject>
#include <QString>

class QTimer;

// 基于 Windows waveOut API 的 PCM 播放器：
// - 支持 pause/resume/seek/音量（软件缩放，不污染系统音量）
// - 只接收 16 位 PCM（各格式由 MediaDecoder 统一解码后传入）
class WaveOutPlayer : public QObject
{
    Q_OBJECT
public:
    explicit WaveOutPlayer(QObject *parent = nullptr);
    ~WaveOutPlayer() override;

    // 载入 16 位小端交错 PCM
    bool loadPcm(const QByteArray &pcm16, int sampleRate, int channels, QString *error = nullptr);
    void unload();
    bool isLoaded() const;

    void play();
    void pause();
    void resume();
    void stop();
    void seek(qint64 ms);
    void setVolume(int percent);

    bool isPlaying() const;
    bool isPaused() const;
    int volume() const;
    qint64 position() const;
    qint64 duration() const;

signals:
    void positionChanged(qint64 ms);
    void finished();
    void errorOccurred(const QString &message);

private slots:
    void onTick();
    void applyVolumeNow();

private:
    struct Impl;
    Impl *d = nullptr;
    QTimer *m_timer = nullptr;     // 进度轮询
    QTimer *m_volTimer = nullptr;  // 音量防抖后应用

    void openDevice(QString *error);
    void closeDevice();
    void writeSlice(int startFrame);
    void releaseSlice();

    int playedFrames() const;      // 自本轮 writeSlice 起设备已播的帧数
    int currentFrame() const;
    qint64 msForFrame(int frame) const;
    int frameForMs(qint64 ms) const;
};

#endif // SNOWAR_WAVEOUTPLAYER_H
