#include "LibraryFolderWatcher.h"

#include "AppPaths.h"
#include "MediaImport.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>

LibraryFolderWatcher::LibraryFolderWatcher(Library *lib, QObject *parent)
    : QObject(parent)
    , m_lib(lib)
    , m_watcher(new QFileSystemWatcher(this))
    , m_debounce(new QTimer(this))
{
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(600);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged,
            this, &LibraryFolderWatcher::onDirectoryChanged);
    connect(m_debounce, &QTimer::timeout, this, &LibraryFolderWatcher::processPending);
}

void LibraryFolderWatcher::start()
{
    if (m_started)
        return;
    m_started = true;
    refreshWatches();
    snapshotExisting(); // 现有文件先记签名，只有之后新增/变化的才算“待稳定”
}

void LibraryFolderWatcher::snapshotExisting()
{
    const QStringList files = MediaImport::collectAudioFiles(QStringList{AppPaths::libraryDir()});
    m_signatures.clear();
    for (const QString &f : files) {
        const QFileInfo fi(f);
        m_signatures.insert(f.toLower(), QStringLiteral("%1|%2").arg(fi.size()).arg(fi.lastModified().toMSecsSinceEpoch()));
    }
}

void LibraryFolderWatcher::refreshWatches()
{
    const QString rootDir = AppPaths::libraryDir();
    QSet<QString> dirs;
    dirs.insert(QDir::cleanPath(rootDir));
    QDirIterator it(rootDir, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext())
        dirs.insert(QDir::cleanPath(it.next()));

    // 目录被删/移走后停止监听
    const QSet<QString> gone = m_watchedDirs - dirs;
    for (const QString &d : gone)
        m_watcher->removePath(d);

    // 新增目录（用户用资源管理器新建分类子文件夹时）补上监听
    for (const QString &d : dirs) {
        if (!m_watchedDirs.contains(d) && QDir(d).exists())
            m_watcher->addPath(d);
    }
    m_watchedDirs = dirs;
}

void LibraryFolderWatcher::onDirectoryChanged(const QString &)
{
    if (!m_started)
        return;
    // 合并短时间内的多次事件；到点后再看文件是否写完
    m_debounce->start(600);
}

void LibraryFolderWatcher::processPending()
{
    if (!m_started || !m_lib)
        return;
    refreshWatches();

    const QStringList files = MediaImport::collectAudioFiles(QStringList{AppPaths::libraryDir()});
    bool unstable = false;
    QSet<QString> currentKeys;
    for (const QString &f : files) {
        const QString key = f.toLower();
        currentKeys.insert(key);
        const QFileInfo fi(f);
        const QString sig = QStringLiteral("%1|%2").arg(fi.size()).arg(fi.lastModified().toMSecsSinceEpoch());
        const auto it = m_signatures.constFind(key);
        if (it == m_signatures.constEnd() || it.value() != sig) {
            m_signatures.insert(key, sig);
            unstable = true; // 刚出现或大小/时间还在变：等下一轮确认稳定
        }
    }
    for (auto it = m_signatures.begin(); it != m_signatures.end();) {
        if (!currentKeys.contains(it.key()))
            it = m_signatures.erase(it);
        else
            ++it;
    }
    if (unstable) {
        m_debounce->start(500);
        return;
    }

    // 只做新增；若有缺失记录（改名/移出进行中）会 deferred，等完整同步处理
    const MediaImport::SyncResult res = MediaImport::syncLibraryAdditions(m_lib);
    if (!res.addedTitles.isEmpty())
        emit filesAdded(res.addedTitles);
    if (res.failed > 0 && !res.errors.isEmpty())
        emit addFailed(res.errors.first(), res.failed);
}
