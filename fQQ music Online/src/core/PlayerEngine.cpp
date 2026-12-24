#include "PlayerEngine.h"

#include "MediaDecoder.h"
#include "OnlineMusic.h"

#include <QFileInfo>
#include <QRandomGenerator>
#include <QSettings>
#include <QTimer>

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
        if (!s.hasLocalFile() && !s.isOnline())
            continue;
        if (i == startIndex)
            newStart = valid.size();
        valid.append(s);
    }
    if (startIndex < 0)
        newStart = 0;
    if (valid.isEmpty()) {
        emit errorOccurred(QStringLiteral("这个列表里没有可播放的歌曲"));
        return false;
    }

    m_queue = valid;
    m_label = label;
    m_current = -1;
    m_shuffleHistory.clear();
    m_skipBudget = qMin(8, m_queue.size());
    m_wantPlay = true;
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
    const Song s = m_queue.at(index); // 值拷贝，防止回调里队列变化

    // 本地歌曲：直接解码播放
    if (s.hasLocalFile()) {
        ++m_loadToken; // 使未完成的在线加载失效
        m_loading = false;
        emit loadingChanged(false);
        m_device->stop();

        if (!QFileInfo::exists(s.filePath)) {
            emit errorOccurred(QStringLiteral("找不到音频文件：%1").arg(QFileInfo(s.filePath).fileName()));
            return false;
        }
        QString err;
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
        m_wantPlay = true;
        m_skipBudget = qMin(8, m_queue.size());

        emit currentChanged(s);
        emit playingChanged(true);
        emit positionChanged(0, m_device->duration());
        prefetchNextAudio();
        return true;
    }

    // 在线歌曲（网易云或 QQ 音乐）：下载/复用磁盘缓存 → MediaDecoder 解码 → waveOut 播放
    if (!s.isOnline() || (s.neteaseId.isEmpty() && s.qqMid.isEmpty())) {
        emit errorOccurred(QStringLiteral("「%1」没有可播放的来源").arg(s.title));
        return false;
    }

    const int token = ++m_loadToken;
    m_wantPlay = true;
    m_device->stop();
    m_current = index;
    m_loading = true;
    m_queue[index].durationMs = s.durationMs;

    emit currentChanged(s);
    emit playingChanged(false);
    emit positionChanged(0, s.durationMs);
    emit loadingChanged(true);
    emit queueChanged();

    const bool platformVip = s.platformVip;
    OnlineMusic::inst().ensureSongAudioCached(s, this,
        [this, token, index, platformVip](const QString &localPath, const QString &dlErr) {
            if (token != m_loadToken)
                return; // 用户已切歌，旧回调直接丢弃

            if (!dlErr.isEmpty()) {
                m_loading = false;
                emit loadingChanged(false);
                emit playingChanged(false);
                const QString title = (index >= 0 && index < m_queue.size())
                                          ? m_queue.at(index).title : QString();
                emit errorOccurred(QStringLiteral("「%1」无法在线播放：%2").arg(title, dlErr));
                // VIP 标注曲被会员墙拦截时原地停下提示，不自动跳下一首串版本；
                // 非 VIP 曲偶发失效才按预算自动跳到下一首，避免死循环。
                if (!platformVip && m_skipBudget > 0 && m_queue.size() > 1) {
                    --m_skipBudget;
                    QTimer::singleShot(150, this, [this, token]() {
                        if (token == m_loadToken && hasCurrent())
                            startCurrent((m_current + 1) % m_queue.size());
                    });
                }
                return;
            }

            QString err;
            MediaDecoder::DecodedAudio audio;
            if (!MediaDecoder::decode(localPath, &audio, &err)) {
                m_loading = false;
                emit loadingChanged(false);
                emit errorOccurred(QStringLiteral("在线音频解码失败：%1").arg(err));
                return;
            }
            if (!m_device->loadPcm(audio.pcm, audio.sampleRate, audio.channels, &err)) {
                m_loading = false;
                emit loadingChanged(false);
                emit errorOccurred(QStringLiteral("音频设备打开失败：%1").arg(err));
                return;
            }
            m_device->setVolume(m_volume);
            m_loading = false;
            m_skipBudget = qMin(8, m_queue.size());
            emit loadingChanged(false);

            if (m_wantPlay) {
                m_device->play();
                emit playingChanged(true);
            } else {
                emit playingChanged(false);
            }
            emit positionChanged(0, m_device->duration());
            prefetchNextAudio();
        });
    return true;
}

void PlayerEngine::prefetchNextAudio()
{
    if (m_queue.isEmpty() || m_mode == PlayMode::SingleLoop)
        return;
    int nextIdx = (m_current + 1) % m_queue.size();
    if (m_mode == PlayMode::Shuffle && m_queue.size() > 1)
        nextIdx = randomOther(m_current);
    const Song &ns = m_queue.at(nextIdx);
    if (ns.isOnline())
        OnlineMusic::inst().prefetchSongAudio(ns);
}

int PlayerEngine::appendQueue(const QList<Song> &songs)
{
    QSet<QString> existing;
    for (const Song &s : m_queue)
        existing.insert(s.id);
    QList<Song> added;
    for (const Song &s : songs) {
        if (s.id.isEmpty() || existing.contains(s.id))
            continue;
        if (!s.hasLocalFile() && !s.isOnline())
            continue;
        existing.insert(s.id);
        m_queue.append(s);
        added.append(s);
    }
    if (!added.isEmpty())
        emit queueChanged();
    return added.size();
}

void PlayerEngine::togglePlayPause()
{
    if (!hasCurrent()) {
        if (!m_queue.isEmpty())
            startCurrent(0);
        return;
    }
    if (m_loading) {
        m_wantPlay = !m_wantPlay;
        emit playingChanged(m_wantPlay);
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
    m_skipBudget = qMin(8, m_queue.size());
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
    m_skipBudget = qMin(8, m_queue.size());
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
    return m_loading ? m_wantPlay : m_device->isPlaying();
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
    if (m_loading && hasCurrent() && m_device->duration() <= 0)
        return m_queue.at(m_current).durationMs;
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
    m_skipBudget = qMin(8, m_queue.size());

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
