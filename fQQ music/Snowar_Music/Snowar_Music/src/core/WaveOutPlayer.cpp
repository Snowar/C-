#include "WaveOutPlayer.h"
#include "WavFile.h"

#include <QFile>
#include <QTimer>
#include <cstring>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <mmsystem.h>
#endif

struct WaveOutPlayer::Impl {
    enum class State { Stopped, Playing, Paused };

    HWAVEOUT h = nullptr;
    WAVEHDR hdr{};
    bool hdrPrepared = false;
    QByteArray pcm;   // 16-bit 交错 PCM
    QByteArray slice; // 当前写入设备的、按音量缩放后的片段
    WavInfo info;
    int totalFrames = 0;
    int sliceStart = 0;
    int sliceFrames = 0;
    int cursorFrame = 0; // Stopped 状态下的位置（帧）
    int volume = 80;
    bool loaded = false;
    State state = State::Stopped;
    qint64 lastReportedMs = -1;
};

WaveOutPlayer::WaveOutPlayer(QObject *parent)
    : QObject(parent)
    , d(new Impl)
    , m_timer(new QTimer(this))
    , m_volTimer(new QTimer(this))
{
    m_timer->setInterval(40);
    connect(m_timer, &QTimer::timeout, this, &WaveOutPlayer::onTick);

    m_volTimer->setSingleShot(true);
    m_volTimer->setInterval(90);
    connect(m_volTimer, &QTimer::timeout, this, &WaveOutPlayer::applyVolumeNow);
}

WaveOutPlayer::~WaveOutPlayer()
{
    m_timer->stop();
    m_volTimer->stop();
    closeDevice();
    delete d;
    d = nullptr;
}

void WaveOutPlayer::openDevice(QString *error)
{
    closeDevice();
#ifdef Q_OS_WIN
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = WORD(d->info.channels);
    fmt.nSamplesPerSec = DWORD(d->info.sampleRate);
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = WORD(d->info.channels * 2);
    fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;

    const MMRESULT r = waveOutOpen(&d->h, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL);
    if (r != MMSYSERR_NOERROR) {
        d->h = nullptr;
        if (error)
            *error = QStringLiteral("无法打开音频输出设备（waveOut 错误码 %1）").arg(int(r));
        return;
    }
#else
    if (error)
        *error = QStringLiteral("当前平台未实现音频输出");
#endif
}

void WaveOutPlayer::closeDevice()
{
#ifdef Q_OS_WIN
    if (d->h) {
        waveOutReset(d->h);
        releaseSlice();
        waveOutClose(d->h);
        d->h = nullptr;
    }
#endif
}

void WaveOutPlayer::releaseSlice()
{
#ifdef Q_OS_WIN
    if (d->h && d->hdrPrepared) {
        waveOutUnprepareHeader(d->h, &d->hdr, sizeof(WAVEHDR));
        d->hdrPrepared = false;
    }
#endif
    std::memset(&d->hdr, 0, sizeof(d->hdr));
    d->slice.clear();
    d->sliceFrames = 0;
}

bool WaveOutPlayer::loadPcm(const QByteArray &pcm16, int sampleRate, int channels, QString *error)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (sampleRate < 8000 || sampleRate > 192000)
        return fail(QStringLiteral("采样率不受支持：%1 Hz").arg(sampleRate));
    if (channels != 1 && channels != 2)
        return fail(QStringLiteral("仅支持单声道 / 立体声音频"));
    const int frameBytes = channels * 2;
    if (pcm16.isEmpty() || pcm16.size() % frameBytes != 0)
        return fail(QStringLiteral("PCM 数据为空或长度未对齐"));

    stop();
    d->loaded = false;
    d->pcm.clear();
    d->totalFrames = 0;
    d->cursorFrame = 0;
    d->sliceStart = 0;

    d->info = WavInfo{};
    d->info.sampleRate = sampleRate;
    d->info.channels = channels;
    d->info.bitsPerSample = 16;
    d->info.dataSize = quint32(pcm16.size());
    d->pcm = pcm16;
    d->totalFrames = int(pcm16.size() / frameBytes);

    openDevice(error);
    if (!d->h) {
        d->pcm.clear();
        d->totalFrames = 0;
        return false;
    }

    d->loaded = true;
    d->state = Impl::State::Stopped;
    d->lastReportedMs = -1;
    return true;
}

void WaveOutPlayer::unload()
{
    stop();
    closeDevice();
    d->loaded = false;
    d->pcm.clear();
    d->totalFrames = 0;
}

bool WaveOutPlayer::isLoaded() const
{
    return d->loaded;
}

bool WaveOutPlayer::isPlaying() const
{
    return d->state == Impl::State::Playing;
}

bool WaveOutPlayer::isPaused() const
{
    return d->state == Impl::State::Paused;
}

int WaveOutPlayer::volume() const
{
    return d->volume;
}

qint64 WaveOutPlayer::msForFrame(int frame) const
{
    if (d->info.sampleRate <= 0)
        return 0;
    return qint64(qMax(0, frame)) * 1000 / d->info.sampleRate;
}

int WaveOutPlayer::frameForMs(qint64 ms) const
{
    if (d->info.sampleRate <= 0)
        return 0;
    return int(qBound<qint64>(qint64(0), ms * d->info.sampleRate / 1000, qint64(d->totalFrames)));
}

int WaveOutPlayer::playedFrames() const
{
#ifdef Q_OS_WIN
    if (!d->h)
        return 0;
    MMTIME t{};
    t.wType = TIME_SAMPLES;
    if (waveOutGetPosition(d->h, &t, sizeof(t)) != MMSYSERR_NOERROR)
        return 0;
    if (t.wType == TIME_SAMPLES)
        return int(t.u.sample);
#endif
    return 0;
}

int WaveOutPlayer::currentFrame() const
{
    if (d->state == Impl::State::Stopped)
        return d->cursorFrame;
    return d->sliceStart + qBound(0, playedFrames(), d->sliceFrames);
}

void WaveOutPlayer::writeSlice(int startFrame)
{
#ifdef Q_OS_WIN
    if (!d->h)
        return;
    waveOutReset(d->h);
    releaseSlice();

    const int ch = d->info.channels;
    startFrame = qBound(0, startFrame, d->totalFrames);
    const int n = d->totalFrames - startFrame;
    d->sliceStart = startFrame;
    d->sliceFrames = n;
    if (n <= 0)
        return;

    d->slice.resize(n * ch * 2);
    const qint16 *src = reinterpret_cast<const qint16 *>(d->pcm.constData()) + qint64(startFrame) * ch;
    qint16 *dst = reinterpret_cast<qint16 *>(d->slice.data());
    const int total = n * ch;
    const int vol = d->volume;
    if (vol == 100) {
        std::memcpy(dst, src, size_t(total) * sizeof(qint16));
    } else {
        for (int i = 0; i < total; ++i) {
            const int v = int(src[i]) * vol / 100;
            dst[i] = qint16(qBound(-32768, v, 32767));
        }
    }

    std::memset(&d->hdr, 0, sizeof(WAVEHDR));
    d->hdr.lpData = d->slice.data();
    d->hdr.dwBufferLength = DWORD(d->slice.size());
    d->hdr.dwFlags = 0;
    if (waveOutPrepareHeader(d->h, &d->hdr, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
        d->hdrPrepared = true;
        waveOutWrite(d->h, &d->hdr, sizeof(WAVEHDR));
    }
#endif
}

void WaveOutPlayer::play()
{
    if (!d->loaded || !d->h)
        return;
    if (d->state == Impl::State::Playing)
        return;
    if (d->state == Impl::State::Paused) {
        resume();
        return;
    }
    m_volTimer->stop();
    int start = d->cursorFrame;
    if (start >= d->totalFrames)
        start = 0;
    writeSlice(start);
    d->state = Impl::State::Playing;
    d->lastReportedMs = -1;
    m_timer->start();
    emit positionChanged(msForFrame(start));
}

void WaveOutPlayer::pause()
{
#ifdef Q_OS_WIN
    if (d->state == Impl::State::Playing && d->h) {
        waveOutPause(d->h);
        d->state = Impl::State::Paused;
    }
#endif
}

void WaveOutPlayer::resume()
{
#ifdef Q_OS_WIN
    if (d->state == Impl::State::Paused && d->h) {
        waveOutRestart(d->h);
        d->state = Impl::State::Playing;
    }
#endif
}

void WaveOutPlayer::stop()
{
    m_timer->stop();
    m_volTimer->stop();
#ifdef Q_OS_WIN
    if (d->h)
        waveOutReset(d->h);
#endif
    releaseSlice();
    d->state = Impl::State::Stopped;
    d->cursorFrame = 0;
    d->sliceStart = 0;
    d->lastReportedMs = -1;
}

void WaveOutPlayer::seek(qint64 ms)
{
    if (!d->loaded)
        return;
    const int target = qBound(0, frameForMs(ms), qMax(0, d->totalFrames - 1));
    if (d->state == Impl::State::Stopped) {
        d->cursorFrame = target;
        emit positionChanged(msForFrame(target));
        return;
    }
    m_volTimer->stop();
    const bool wasPaused = d->state == Impl::State::Paused;
    writeSlice(target);
#ifdef Q_OS_WIN
    if (wasPaused && d->h)
        waveOutPause(d->h);
#endif
    d->lastReportedMs = -1;
    emit positionChanged(msForFrame(target));
}

void WaveOutPlayer::setVolume(int percent)
{
    percent = qBound(0, percent, 100);
    if (d->volume == percent)
        return;
    d->volume = percent;
    if (d->state == Impl::State::Stopped || !d->h)
        return;
    m_volTimer->start(); // 防抖：拖动音量条结束后再重写缓冲
}

void WaveOutPlayer::applyVolumeNow()
{
    if (d->state == Impl::State::Stopped || !d->h || !d->loaded)
        return;
    const int cur = currentFrame();
    const bool wasPaused = d->state == Impl::State::Paused;
    writeSlice(cur);
#ifdef Q_OS_WIN
    if (wasPaused && d->h)
        waveOutPause(d->h);
#endif
    d->lastReportedMs = -1;
}

qint64 WaveOutPlayer::position() const
{
    if (!d->loaded)
        return 0;
    if (d->state == Impl::State::Stopped)
        return msForFrame(d->cursorFrame);
    return msForFrame(currentFrame());
}

qint64 WaveOutPlayer::duration() const
{
    if (!d->loaded)
        return 0;
    return msForFrame(d->totalFrames);
}

void WaveOutPlayer::onTick()
{
    if (!d->h || d->state == Impl::State::Stopped)
        return;

    const int played = playedFrames();
    const int cur = d->sliceStart + qBound(0, played, d->sliceFrames);
    const qint64 ms = msForFrame(cur);
    if (ms != d->lastReportedMs) {
        d->lastReportedMs = ms;
        emit positionChanged(ms);
    }

    const bool done = (d->sliceFrames == 0) || (played >= d->sliceFrames);
    if (done && d->state == Impl::State::Playing) {
        m_timer->stop();
        d->state = Impl::State::Stopped;
        d->cursorFrame = d->totalFrames;
        emit positionChanged(duration());
        emit finished();
    }
}
