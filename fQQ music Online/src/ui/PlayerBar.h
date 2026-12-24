#ifndef SNOWAR_PLAYERBAR_H
#define SNOWAR_PLAYERBAR_H

#include <QWidget>
#include "PlayerEngine.h"

class CoverWidget;
class IconButton;
class Library;
class QLabel;
class QueuePopup;
class SeekSlider;

// 底部播放控制区：封面/歌名/收藏 + 模式/上一首/播放/下一首 + 进度/时间 + 音量/播放列表
class PlayerBar : public QWidget
{
    Q_OBJECT
public:
    PlayerBar(PlayerEngine *engine, Library *lib, QWidget *parent = nullptr);

    void refreshTheme();       // 主题切换后刷新按钮着色
    void syncFavoriteState();  // 收藏变化后刷新爱心按钮

signals:
    void lyricsRequested(); // 点击封面 / 歌名 / 歌词按钮：进入歌词页

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onPlayClicked();
    void onPrevClicked();
    void onNextClicked();
    void onModeClicked();
    void onListClicked();
    void onVolumeClicked();
    void onSeekRequested(int ms);

    void onCurrentChanged(const Song &song);
    void onPlayingChanged(bool playing);
    void onPositionChanged(qint64 pos, qint64 dur);
    void onVolumeChanged(int volume);
    void onModeChanged(PlayerEngine::PlayMode mode);

private:
    void updateVolumeIcon();
    void updateModeButton();
    void showQueuePopup();

    PlayerEngine *m_engine = nullptr;
    Library *m_lib = nullptr;

    CoverWidget *m_cover = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_artist = nullptr;
    IconButton *m_lyricsBtn = nullptr;
    IconButton *m_favBtn = nullptr;

    IconButton *m_modeBtn = nullptr;
    IconButton *m_prevBtn = nullptr;
    IconButton *m_playBtn = nullptr;
    IconButton *m_nextBtn = nullptr;
    IconButton *m_listBtn = nullptr;
    IconButton *m_volumeBtn = nullptr;

    SeekSlider *m_seek = nullptr;
    SeekSlider *m_volumeSlider = nullptr;
    QLabel *m_curTime = nullptr;
    QLabel *m_totalTime = nullptr;

    QueuePopup *m_queuePopup = nullptr;
    int m_lastDuration = -1;
    int m_volumeBeforeMute = 80;
};

#endif // SNOWAR_PLAYERBAR_H
