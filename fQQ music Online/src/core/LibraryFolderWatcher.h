#ifndef SNOWAR_LIBRARYFOLDERWATCHER_H
#define SNOWAR_LIBRARYFOLDERWATCHER_H

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

class Library;
class QFileSystemWatcher;
class QTimer;

// 歌曲文件夹（library/）实时新增监听（决策 3C）：
//  - 用 QFileSystemWatcher 监听 library 根及所有子目录（目录增删会重新挂载）；
//  - 600ms 去抖 + 大小/mtime 两次稳定后才入库（避免大文件复制到一半被当成新歌）；
//  - 只负责“新增”自动入库；改名 / 移出 / 删除由切回窗口、启动、手动扫描时的完整同步处理
//    （syncLibraryAdditions 发现已有记录缺失时会 deferred，避免把改名误判为新增）。
class LibraryFolderWatcher : public QObject
{
    Q_OBJECT
public:
    explicit LibraryFolderWatcher(Library *lib, QObject *parent = nullptr);

    void start();

signals:
    void filesAdded(const QStringList &titles);
    void addFailed(const QString &firstError, int count);

private slots:
    void onDirectoryChanged(const QString &path);
    void processPending();

private:
    void refreshWatches();
    void snapshotExisting();

    Library *m_lib = nullptr;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_debounce = nullptr;
    QSet<QString> m_watchedDirs;
    QHash<QString, QString> m_signatures; // 小写路径 → "size|mtimeMs"
    bool m_started = false;
};

#endif // SNOWAR_LIBRARYFOLDERWATCHER_H
