#include "PlayerEngine.h"

#include "MediaDecoder.h"

#include <QFileInfo>
#include <QRandomGenerator>
#include <QSettings>

PlayerEngine::PlayerEngine(QObject *parent)
    : QObject(parent)
    , m_device(new WaveOutPlayer(this))
{
    QSettings st;
    m_volume = qBound(0, st.value(QStringLiteral("player/volume"), 80).toInt(), 100);
    const int mode = st.value(QStringLiteral("player/mode"), 0).toInt();
    if (mode >= 0 && mode <= 2)
        m_mode = PlayMode(mode);

    m_device->setVolume(m_volume);

    connect(m_device, &WaveOutPlayer::finished, this, &PlayerEngine::onDeviceFinished);
    connect(m_device, &WaveOutPlayer::positionChanged, this, &PlayerEngine::onDevicePosition);
    connect(m_device, &WaveOutPlayer::errorOccurred, this, &PlayerEngine::onDeviceError);
}

void PlayerEngine::saveSetting(const QString &key, const QVariant &value)
{
    QSettings st;
    st.setValue(key, value);
}

bool PlayerEngine::playQueue(const QList<Song> &songs, int startIndex, const QString &label)
{
    QList<Song> valid;
    int newStart = 0;
    for (int i = 0; i < songs.size(); ++i) {
        const Song &s = songs.at(i);
        if (!s.hasLocalFile())
            continue;
        if (i == startIndex)
            newStart = valid.size();
        valid.append(s);
    }
    if (startIndex < 0)
        newStart = 0;
    if (valid.isEmpty()) {
        emit errorOccurred(QStringLiteral("这个列表里没有可播放的本地音频"));
        return false;
    }

    m_queue = valid;
    m_label = label;
    m_current = -1;
    m_shuffleHistory.clear();
    emit queueChanged();
    return startCurrent(newStart);
}

bool PlayerEngine::playAt(int index)
{
    if (index < 0 || index >= m_queue.size())
        return false;
    return startCurrent(index);
}

bool PlayerEngine::startCurrent(int index)
{
    if (index < 0 || index >= m_queue.size())
        return false;
    const Song &s = m_queue.at(index);
    if (!QFileInfo::exists(s.filePath)) {
        emit errorOccurred(QStringLiteral("找不到音频文件：%1").arg(QFileInfo(s.filePath).fileName()));
        return false;
    }

    QString err;
    // 统一解码为 16 位 PCM（WAV / MP3 / FLAC / M4A / AAC；NCM 先解密再解码内层）
    MediaDecoder::DecodedAudio audio;
    if (!MediaDecoder::decode(s.filePath, &audio, &err)) {
        emit errorOccurred(QStringLiteral("无法播放「%1」：%2").arg(s.title, err));
        return false;
    }
    if (!m_device->loadPcm(audio.pcm, audio.sampleRate, audio.channels, &err)) {
        emit errorOccurred(QStringLiteral("无法播放「%1」：%2").arg(s.title, err));
        return false;
    }
    m_device->setVolume(m_volume);
    m_current = index;
    m_device->play();

    emit currentChanged(s);
    emit playingChanged(true);
    emit positionChanged(0, m_device->duration());
    return true;
}

void PlayerEngine::togglePlayPause()
{
    if (!hasCurrent()) {
        if (!m_queue.isEmpty())
            startCurrent(0);
        return;
    }
    if (m_device->isPlaying()) {
        m_device->pause();
        emit playingChanged(false);
    } else if (m_device->isPaused()) {
        m_device->resume();
        emit playingChanged(true);
    } else {
        startCurrent(m_current);
    }
}

void PlayerEngine::next()
{
    if (m_queue.isEmpty())
        return;
    if (!hasCurrent()) {
        startCurrent(0);
        return;
    }
    if (m_mode == PlayMode::Shuffle) {
        m_shuffleHistory.append(m_current);
        startCurrent(randomOther(m_current));
        return;
    }
    startCurrent((m_current + 1) % m_queue.size());
}

void PlayerEngine::previous()
{
    if (m_queue.isEmpty())
        return;
    if (!hasCurrent()) {
        startCurrent(0);
        return;
    }
    if (m_mode == PlayMode::Shuffle && !m_shuffleHistory.isEmpty()) {
        startCurrent(m_shuffleHistory.takeLast());
        return;
    }
    startCurrent((m_current - 1 + m_queue.size()) % m_queue.size());
}

void PlayerEngine::removeFromQueue(const QString &songId)
{
    if (songId.isEmpty() || m_queue.isEmpty())
        return;
    bool removed = false;
    bool wasCurrent = false;
    for (int i = m_queue.size() - 1; i >= 0; --i) {
        if (m_queue.at(i).id != songId)
            continue;
        removed = true;
        if (i == m_current)
            wasCurrent = true;
        else if (i < m_current)
            --m_current;
        m_queue.removeAt(i);
    }
    if (!removed)
        return;

    m_shuffleHistory.clear(); // 队列下标已变化，清空随机回退栈避免错位
    if (wasCurrent) {
        // 正在播放的歌被删除：停止输出并清空当前项（之后再按播放从队列开头开始）
        m_device->stop();
        m_current = -1;
        emit playingChanged(false);
        emit currentChanged(Song());
        emit positionChanged(0, 0);
    }
    emit queueChanged();
}

void PlayerEngine::updateQueuePath(const QString &songId, const QString &newPath)
{
    if (songId.isEmpty() || newPath.isEmpty())
        return;
    bool changed = false;
    for (Song &s : m_queue) {
        if (s.id == songId && s.filePath != newPath) {
            s.filePath = newPath;
            changed = true;
        }
    }
    if (changed)
        emit queueChanged();
}

void PlayerEngine::seek(qint64 ms)
{
    if (!hasCurrent())
        return;
    m_device->seek(ms);
}

void PlayerEngine::setVolume(int volume)
{
    volume = qBound(0, volume, 100);
    if (m_volume == volume)
        return;
    m_volume = volume;
    m_device->setVolume(volume);
    saveSetting(QStringLiteral("player/volume"), volume);
    emit volumeChanged(volume);
}

void PlayerEngine::setMode(PlayMode mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    saveSetting(QStringLiteral("player/mode"), int(mode));
    emit modeChanged(mode);
}

PlayerEngine::PlayMode PlayerEngine::cycleMode()
{
    const PlayMode nextMode = PlayMode((int(m_mode) + 1) % 3);
    setMode(nextMode);
    return nextMode;
}

Song PlayerEngine::currentSong() const
{
    if (hasCurrent())
        return m_queue.at(m_current);
    return Song();
}

bool PlayerEngine::isPlaying() const
{
    return m_device->isPlaying();
}

bool PlayerEngine::isPaused() const
{
    return m_device->isPaused();
}

qint64 PlayerEngine::position() const
{
    return m_device->position();
}

qint64 PlayerEngine::duration() const
{
    return m_device->duration();
}

int PlayerEngine::randomOther(int exclude) const
{
    const int n = m_queue.size();
    if (n <= 1)
        return 0;
    int idx = exclude;
    for (int guard = 0; guard < 24 && idx == exclude; ++guard)
        idx = QRandomGenerator::global()->bounded(n);
    if (idx == exclude)
        idx = (exclude + 1) % n;
    return idx;
}

void PlayerEngine::onDeviceFinished()
{
    if (m_queue.isEmpty() || !hasCurrent())
        return;

    if (m_mode == PlayMode::SingleLoop) {
        m_device->seek(0);
        m_device->play();
        emit playingChanged(true);
        emit positionChanged(0, m_device->duration());
        return;
    }
    if (m_mode == PlayMode::ListLoop) {
        startCurrent((m_current + 1) % m_queue.size());
        return;
    }
    // Shuffle
    m_shuffleHistory.append(m_current);
    startCurrent(randomOther(m_current));
}

void PlayerEngine::onDevicePosition(qint64 ms)
{
    emit positionChanged(ms, m_device->duration());
}

void PlayerEngine::onDeviceError(const QString &message)
{
    emit errorOccurred(message);
}
