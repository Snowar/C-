#ifndef SNOWAR_CARDS_H
#define SNOWAR_CARDS_H

#include <QAbstractButton>
#include <QWidget>

class QLabel;
class QPushButton;

// 渐变封面（按 seed 生成）
class CoverWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CoverWidget(int size = 56, QWidget *parent = nullptr);
    void setSeed(const QString &seed);
    void setCoverUrl(const QString &url);
    QSize sizeHint() const override { return QSize(m_size, m_size); }
    QSize minimumSizeHint() const override { return QSize(m_size, m_size); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_seed;
    QString m_coverUrl;
    int m_size = 56;
};

// 推荐页歌单卡片：大封面 + 标题 + 描述，hover 出现播放圆钮
class PlaylistCard : public QAbstractButton
{
    Q_OBJECT
public:
    PlaylistCard(const QString &title, const QString &subtitle, const QString &seed,
                 QWidget *parent = nullptr);
    void setTitle(const QString &text);
    void setSubtitle(const QString &text);
    void setCoverUrl(const QString &url);
    QSize sizeHint() const override { return QSize(216, 240); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_title;
    QString m_subtitle;
    QString m_seed;
    QString m_coverUrl;
    bool m_hover = false;
};

// 电台卡片：横向大卡片，可高亮“正在播放”
class RadioCard : public QAbstractButton
{
    Q_OBJECT
public:
    RadioCard(const QString &title, const QString &desc, const QString &seed, int songCount,
              QWidget *parent = nullptr);
    void setNowPlaying(bool on, bool playing);
    void setSongCount(int count);
    QSize sizeHint() const override { return QSize(640, 96); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_title;
    QString m_desc;
    QString m_seed;
    int m_songCount = 0;
    bool m_now = false;
    bool m_playing = false;
    bool m_hover = false;
};

// 推荐页顶部 Banner
class BannerWidget : public QWidget
{
    Q_OBJECT
public:
    explicit BannerWidget(QWidget *parent = nullptr);
    void setTitle(const QString &text);
    void setSubtitle(const QString &text);
    void setPlayEnabled(bool enabled);

signals:
    void playAllClicked();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QLabel *m_tag = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_sub = nullptr;
    QPushButton *m_playBtn = nullptr;
};

#endif // SNOWAR_CARDS_H
