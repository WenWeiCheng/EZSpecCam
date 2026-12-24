#include "PluginLoader.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMutexLocker>
#include <QPluginLoader>
#include <QRecursiveMutex>
#include <QSet>

#include "ICameraDriver.h"

namespace
{

// GUI 线程会在扫描进行中读取相机列表（Config 对话框一打开就会刷新），
// 扫描则在 AppController 的线程里跑。列表、额外搜索路径和回调都归这把锁；
// 不加锁时 QVector 在扫描追加元素时可能正好在重分配，另一线程还拿着旧指针，
// 会直接写坏堆（典型表现就是 malloc 报 fastbin chunk 损坏）。
QRecursiveMutex g_mutex;
QVector<app::plugins::Entry> g_entries;
QStringList g_extraRoots;
app::plugins::LoadFailedCallback g_loadFailedCallback;
app::plugins::ScanProgressCallback g_scanProgressCallback;

QStringList defaultRoots()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    return { appDir + "/plugins/drivers", appDir + "/../plugins/drivers" };
}

QStringList gatherCandidateFiles(const QStringList &roots, QSet<QString> &seenFiles)
{
    QStringList out;
    for (const QString &root : roots)
    {
        QDir dir(root);
        if (!dir.exists())
            continue;

        const QStringList nameFilters = QStringList()
            << "*.dll" << "*.so" << "*.dylib";
        for (const QFileInfo &fi : dir.entryInfoList(nameFilters, QDir::Files))
        {
            const QString path = fi.absoluteFilePath();
            const QString canon = QFileInfo(path).canonicalFilePath();
            if (seenFiles.contains(canon))
                continue;
            seenFiles.insert(canon);
            out.append(path);
        }
    }
    return out;
}

}

namespace app::plugins
{

void setExtraRoots(const QStringList &roots)
{
    QMutexLocker locker(&g_mutex);
    g_extraRoots = roots;
}

void setLoadFailedCallback(LoadFailedCallback cb)
{
    QMutexLocker locker(&g_mutex);
    g_loadFailedCallback = std::move(cb);
}

void setScanProgressCallback(ScanProgressCallback cb)
{
    QMutexLocker locker(&g_mutex);
    g_scanProgressCallback = std::move(cb);
}

int scan(const QStringList &roots)
{
    unloadAll();

    QSet<QString> seenFiles;
    const QStringList candidates = gatherCandidateFiles(roots, seenFiles);
    const int total = candidates.size();

    int loaded = 0;
    for (int i = 0; i < total; ++i)
    {
        const QString &path = candidates[i];

        ScanProgressCallback progressCallback;
        {
            QMutexLocker locker(&g_mutex);
            progressCallback = g_scanProgressCallback;
        }
        if (progressCallback)
            progressCallback(i + 1, total, path);

        auto *loader = new QPluginLoader(path);
        if (!loader->load())
        {
            const QString error = loader->errorString();
            LoadFailedCallback failedCallback;
            {
                QMutexLocker locker(&g_mutex);
                failedCallback = g_loadFailedCallback;
            }
            if (failedCallback) failedCallback(path, error);
            delete loader;
            continue;
        }

        QObject *obj = loader->instance();
        auto *driver = qobject_cast<ICameraDriver *>(obj);
        if (!driver)
        {
            LoadFailedCallback failedCallback;
            {
                QMutexLocker locker(&g_mutex);
                failedCallback = g_loadFailedCallback;
            }
            if (failedCallback) failedCallback(path, "Plugin does not implement ICameraDriver");
            loader->unload();
            delete loader;
            continue;
        }

        Entry e;
        e.filePath = path;
        e.cameraIds = driver->enumerate();
        e.instance = driver;
        {
            QMutexLocker locker(&g_mutex);
            g_entries.append(e);
        }
        ++loaded;
    }
    return loaded;
}

int scanDefaultRoots()
{
    QStringList roots = defaultRoots();
    {
        QMutexLocker locker(&g_mutex);
        roots += g_extraRoots;
    }
    return scan(roots);
}

QVector<Entry> entries()
{
    QMutexLocker locker(&g_mutex);
    return g_entries;
}

std::optional<Entry> findByCamera(const QString &cameraId)
{
    QMutexLocker locker(&g_mutex);
    for (const Entry &e : g_entries)
    {
        if (e.cameraIds.contains(cameraId))
            return e;
    }
    return std::nullopt;
}

QStringList enumerateCameras()
{
    QMutexLocker locker(&g_mutex);
    QStringList ids;
    for (const Entry &e : g_entries)
        ids += e.cameraIds;
    return ids;
}

void unloadAll()
{
    QMutexLocker locker(&g_mutex);
    g_entries.clear();
}

}
