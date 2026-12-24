#include "MediaDecoder.h"
#include "OnlineMusic.h"

#include <QGuiApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QElapsedTimer>
#include <QTextStream>
#include <functional>

namespace {
int g_pass = 0, g_fail = 0;
void check(bool ok, const QString &name, const QString &detail = QString())
{
    QTextStream out(stdout);
    if (ok) { ++g_pass; out << "[PASS] " << name << "\n"; }
    else { ++g_fail; out << "[FAIL] " << name << (detail.isEmpty() ? QString() : "  -- " + detail) << "\n"; }
    out.flush();
}

// 用事件循环同步等待异步回调（带超时保护，返回 false 表示超时）
bool await(std::function<void(std::function<void()> done)> starter, int timeoutMs = 25000)
{
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    bool finished = false;
    starter([&]() {
        finished = true;
        loop.quit();
    });
    timer.start(timeoutMs);
    loop.exec();
    return finished;
}
} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen"); // QPixmap 需要 QGuiApplication；离屏平台无需显示窗口
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("SnowarSelfTest"));
    app.setApplicationName(QStringLiteral("SnowarOnlineSelftest"));

    const QString sandbox = QDir::tempPath() + QStringLiteral("/snowar_online_selftest_data");
    QDir(sandbox).removeRecursively();
    QDir().mkpath(sandbox);
    qputenv("SNOWAR_DATA_DIR", sandbox.toUtf8());

    OnlineMusic &om = OnlineMusic::inst();

    // 1. 榜单元数据
    OnlineMusic::PlaylistInfo chartInfo;
    QString metaErr;
    await([&](auto done) {
        om.fetchPlaylistMeta("19723756", &app, [&, done](const OnlineMusic::PlaylistInfo &i, const QString &e) {
            chartInfo = i; metaErr = e; done();
        });
    });
    check(!chartInfo.name.isEmpty() && chartInfo.trackCount >= 50 && metaErr.isEmpty(),
          QStringLiteral("获取飙升榜元数据（名称/首数/封面）"),
          QStringLiteral("name=%1 count=%2 err=%3").arg(chartInfo.name).arg(chartInfo.trackCount).arg(metaErr));

    // 2. 拉榜单可播列表（3B 过滤 VIP）
    QList<Song> chartSongs;
    QString plErr;
    OnlineMusic::PlaylistInfo plInfo;
    await([&](auto done) {
        om.fetchPlayablePlaylist("19723756", 40, &app,
            [&, done](bool ok, const QList<Song> &songs, const OnlineMusic::PlaylistInfo &info, const QString &e) {
                plInfo = info; plErr = ok ? QString() : e; chartSongs = songs; done();
            });
    });
    check(plErr.isEmpty() && !chartSongs.isEmpty() && plInfo.trackCount >= chartSongs.size(),
          QStringLiteral("拉取飙升榜可播列表（3B 过滤后非空且不超原首数）"),
          QStringLiteral("playable=%1 orig=%2 err=%3").arg(chartSongs.size()).arg(plInfo.trackCount).arg(plErr));

    bool allOnlineMeta = !chartSongs.isEmpty();
    for (const Song &s : chartSongs) {
        if (!s.isOnline() || s.neteaseId.isEmpty() || !s.filePath.isEmpty() || s.title.isEmpty())
            allOnlineMeta = false;
    }
    check(allOnlineMeta, QStringLiteral("在线歌曲 source=online、neteaseId 非空、filePath 留空（不污染本地页）"));

    // 3. 场景歌单搜索
    QList<OnlineMusic::PlaylistInfo> pls;
    await([&](auto done) {
        om.searchPlaylists("钢琴 纯音乐 学习", 3, &app,
            [&, done](const QList<OnlineMusic::PlaylistInfo> &l, const QString &) { pls = l; done(); });
    });
    check(!pls.isEmpty() && !pls.first().id.isEmpty() && !pls.first().coverUrl.isEmpty(),
          QStringLiteral("场景歌单搜索返回真实歌单（ID 与封面）"));

    // 4. 单曲在线搜索 + 过滤
    QList<Song> searchSongs;
    bool searchOk = false;
    await([&](auto done) {
        om.searchPlayableSongs("晴天", 15, &app,
            [&, done](bool ok, const QList<Song> &songs, const QString &) { searchOk = ok; searchSongs = songs; done(); });
    });
    check(searchOk && !searchSongs.isEmpty(), QStringLiteral("在线单曲搜索返回可直接播放的歌曲"),
          QStringLiteral("count=%1").arg(searchSongs.size()));

    // 5. 下载音频到缓存 → 本地 MediaDecoder 解码 PCM
    if (!chartSongs.isEmpty()) {
        const Song target = chartSongs.first();
        QString localPath, dlErr;
        await([&](auto done) {
            om.ensureAudioCached(target.neteaseId, &app, [&, done](const QString &p, const QString &e) {
                localPath = p; dlErr = e; done();
            });
        }, 45000);
        check(dlErr.isEmpty() && QFileInfo::exists(localPath) && QFileInfo(localPath).size() > 100000,
              QStringLiteral("在线 MP3 下载到磁盘缓存成功"),
              QStringLiteral("size=%1 err=%2").arg(QFileInfo(localPath).size()).arg(dlErr));

        // 检查文件头（ID3 或 MP3 同步帧）
        QFile f(localPath);
        f.open(QIODevice::ReadOnly);
        const QByteArray head = f.read(4);
        f.close();
        check(head.startsWith("ID3") || (head.size() >= 2 && (unsigned char)head[0] == 0xFF && ((unsigned char)head[1] & 0xE0) == 0xE0),
              QStringLiteral("缓存音频文件头是有效 MP3（ID3 / 同步帧）"), QString::fromLatin1(head.toHex()));

        MediaDecoder::DecodedAudio audio;
        QString decErr;
        const bool decoded = MediaDecoder::decode(localPath, &audio, &decErr);
        const qint64 ms = audio.sampleRate > 0 && audio.channels > 0
                              ? audio.pcm.size() * 1000 / (audio.sampleRate * audio.channels * 2) : 0;
        check(decoded && audio.sampleRate > 0 && ms > 10000 && !audio.pcm.isEmpty(),
              QStringLiteral("下载的在线 MP3 经现有 MediaDecoder 成功解码为可播 PCM（播放链路验证）"),
              QStringLiteral("rate=%1 ch=%2 durMs=%3 err=%4").arg(audio.sampleRate).arg(audio.channels).arg(ms).arg(decErr));

        // 二次请求走缓存立即返回
        qint64 elapsed = 0;
        QElapsedTimer et; et.start();
        await([&](auto done) {
            om.ensureAudioCached(target.neteaseId, &app, [&, done](const QString &, const QString &) { elapsed = et.elapsed(); done(); });
        }, 5000);
        check(elapsed < 500, QStringLiteral("二次播放命中本地磁盘缓存立即返回（不重复下载）"),
              QStringLiteral("%1 ms").arg(elapsed));

        // 预读下一首（若还有第 2 首）
        if (chartSongs.size() > 1) {
            om.prefetchAudio(chartSongs.at(1).neteaseId);
            const QString p2 = om.audioCacheDir() + "/" + chartSongs.at(1).neteaseId + ".mp3";
            bool appeared = false;
            for (int i = 0; i < 40; ++i) {
                if (QFileInfo::exists(p2) && QFileInfo(p2).size() > 20000) { appeared = true; break; }
                QEventLoop l; QTimer::singleShot(200, &l, &QEventLoop::quit); l.exec();
            }
            check(appeared, QStringLiteral("后台预读下一首音频到缓存成功"));
        }
    }

    // 5c. 对已缓存歌曲调用预读（空回调）不得抛 std::bad_function_call
    if (!chartSongs.isEmpty()) {
        om.prefetchAudio(chartSongs.first().neteaseId); // 该曲已在上面下载进缓存
        QEventLoop l; QTimer::singleShot(300, &l, &QEventLoop::quit); l.exec();
        check(true, QStringLiteral("对已缓存歌曲调用 prefetchAudio（空回调）安全不崩溃"));
    }

    // 6. 封面下载与缓存
    if (!chartSongs.isEmpty() && !chartSongs.first().coverUrl.isEmpty()) {
        const QString cu = chartSongs.first().coverUrl;
        bool gotCover = false;
        QObject connCtx;
        QObject::connect(&om, &OnlineMusic::coverReady, &connCtx, [&](const QString &u) {
            if (u == cu) gotCover = true;
        });
        om.ensureCover(cu);
        for (int i = 0; i < 40 && !gotCover; ++i) {
            QEventLoop l; QTimer::singleShot(150, &l, &QEventLoop::quit); l.exec();
        }
        const QPixmap pm = om.coverPixmap(cu);
        check(gotCover && !pm.isNull() && pm.width() >= 100, QStringLiteral("封面图异步下载并可获取 QPixmap"),
              QStringLiteral("w=%1").arg(pm.width()));
    }

    // 7. QQ音乐 搜索：结果带来源标识（qqMid / id 前缀）、保留 VIP 曲目并打 platformVip 标记
    QList<Song> qqSongs;
    bool qqOk = false;
    QString qqErr;
    await([&](auto done) {
        om.searchQqSongs(QStringLiteral("晴天 周杰伦"), 15, &app,
            [&, done](bool ok, const QList<Song> &songs, const QString &e) {
                qqOk = ok; qqSongs = songs; qqErr = e; done();
            });
    });
    bool qqMetaOk = !qqSongs.isEmpty();
    bool hasQqVip = false;
    for (const Song &s : qqSongs) {
        if (!s.isQqOnline() || !s.id.startsWith(QLatin1String("qq:")) || !s.neteaseId.isEmpty() || !s.filePath.isEmpty())
            qqMetaOk = false;
        if (s.platformVip)
            hasQqVip = true;
    }
    check(qqOk && qqMetaOk && hasQqVip,
          QStringLiteral("QQ音乐 搜索返回原唱候选、保留 VIP 曲并正确打标（source=online, id=qq:...）"),
          QStringLiteral("count=%1 ok=%2 err=%3").arg(qqSongs.size()).arg(qqOk).arg(qqErr));

    // 8. QQ 非 VIP 歌曲：vkey 换直链 → 下载缓存（qq_ 前缀）→ MediaDecoder 解码 PCM
    Song qqFreeSong;
    await([&](auto done) {
        om.searchQqSongs(QStringLiteral("强军战歌"), 15, &app,
            [&, done](bool ok, const QList<Song> &songs, const QString &) {
                if (ok) {
                    for (const Song &s : songs) {
                        if (!s.platformVip && s.durationMs > 60000) { qqFreeSong = s; break; }
                    }
                }
                done();
            });
    });
    check(!qqFreeSong.qqMid.isEmpty(), QStringLiteral("找到 QQ音乐 非 VIP 测试曲目"), qqFreeSong.title);
    if (!qqFreeSong.qqMid.isEmpty()) {
        QString qLocal, qErr;
        await([&](auto done) {
            om.ensureSongAudioCached(qqFreeSong, &app, [&, done](const QString &p, const QString &e) {
                qLocal = p; qErr = e; done();
            });
        }, 60000);
        check(qErr.isEmpty() && QFileInfo(qLocal).fileName().startsWith(QLatin1String("qq_"))
                  && QFileInfo(qLocal).size() > 200000,
              QStringLiteral("QQ音乐 非 VIP 音频下载到独立缓存文件成功"),
              QStringLiteral("path=%1 size=%2 err=%3").arg(qLocal).arg(QFileInfo(qLocal).size()).arg(qErr));
        MediaDecoder::DecodedAudio qAudio;
        QString qDecErr;
        const bool qDecoded = MediaDecoder::decode(qLocal, &qAudio, &qDecErr);
        const qint64 qMs = qAudio.sampleRate > 0 && qAudio.channels > 0
                               ? qAudio.pcm.size() * 1000 / (qAudio.sampleRate * qAudio.channels * 2) : 0;
        check(qDecoded && qMs > 30000, QStringLiteral("QQ音乐 下载的 MP3 经 MediaDecoder 成功解码完整 PCM"),
              QStringLiteral("durMs=%1 err=%2").arg(qMs).arg(qDecErr));
    }

    // 9. QQ VIP 曲目：不拿空地址，返回明确会员提示
    Song qqVipSong;
    for (const Song &s : qqSongs) {
        if (s.platformVip) { qqVipSong = s; break; }
    }
    if (!qqVipSong.qqMid.isEmpty()) {
        QString vipPath, vipErr;
        await([&](auto done) {
            om.ensureSongAudioCached(qqVipSong, &app, [&, done](const QString &p, const QString &e) {
                vipPath = p; vipErr = e; done();
            });
        }, 20000);
        check(vipPath.isEmpty() && vipErr.contains(QStringLiteral("会员")),
              QStringLiteral("QQ音乐 VIP 曲返回清晰的会员提示而不误播"),
              QStringLiteral("err=%1").arg(vipErr));
    }

    // 10. QQ 封面图（y.gtimg.cn 域名）下载
    QString qqCoverUrl;
    for (const Song &s : qqSongs) {
        if (!s.coverUrl.isEmpty()) { qqCoverUrl = s.coverUrl; break; }
    }
    if (!qqCoverUrl.isEmpty()) {
        bool gotQqCover = false;
        QObject qcCtx;
        QObject::connect(&om, &OnlineMusic::coverReady, &qcCtx, [&](const QString &u) {
            if (u == qqCoverUrl) gotQqCover = true;
        });
        om.ensureCover(qqCoverUrl);
        for (int i = 0; i < 40 && !gotQqCover; ++i) {
            QEventLoop l; QTimer::singleShot(150, &l, &QEventLoop::quit); l.exec();
        }
        check(gotQqCover && !om.coverPixmap(qqCoverUrl).isNull(), QStringLiteral("QQ音乐 专辑封面异步加载成功"));
    }

    QDir(sandbox).removeRecursively();
    QTextStream(stdout) << QStringLiteral("==== 结果：通过 %1 项，失败 %2 项 ====\n").arg(g_pass).arg(g_fail);
    return g_fail == 0 ? 0 : 1;
}
