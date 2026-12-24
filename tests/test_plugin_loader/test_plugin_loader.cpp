#include <QtTest>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <atomic>
#include <thread>

#include "PluginLoader.h"

class TestPluginLoader : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();

    void scan_extra_roots_finds_plugin();
    void find_by_camera_returns_entry();
    void enumerate_cameras_returns_ids();
    void unload_all_clears_entries();
    void missing_root_does_not_crash();
    void empty_dir_returns_zero();
    void scan_default_roots_includes_default_paths();
    void scan_invokes_progress_callback_for_each_file();
    void entries_returns_an_independent_snapshot();
    void find_by_camera_returns_an_independent_entry();
    void concurrent_scan_and_read_do_not_corrupt();

private:
    QTemporaryDir m_tempDir;
    QString m_pluginDir;
};

void TestPluginLoader::initTestCase() {
    QVERIFY(m_tempDir.isValid());
#ifndef MOCK_PLUGIN_PATH
    QSKIP("MOCK_PLUGIN_PATH not defined at compile time");
#else
    const QString srcPath = QString::fromLocal8Bit(MOCK_PLUGIN_PATH);
    const QString suffix = QFileInfo(srcPath).suffix();
    m_pluginDir = m_tempDir.path() + "/plugins";
    QDir().mkpath(m_pluginDir);
    const QString dst = m_pluginDir + "/mock_camera_driver." + suffix;
    QVERIFY(QFile::copy(srcPath, dst));
#endif
}

void TestPluginLoader::cleanupTestCase() {
    app::plugins::unloadAll();
    app::plugins::setExtraRoots({});
}

void TestPluginLoader::scan_extra_roots_finds_plugin() {
    app::plugins::unloadAll();
    int loaded = app::plugins::scan({ m_pluginDir });
    QVERIFY(loaded >= 1);
    QVERIFY(app::plugins::entries().size() >= 1);
}

void TestPluginLoader::find_by_camera_returns_entry() {
    app::plugins::unloadAll();
    app::plugins::scan({ m_pluginDir });
    const std::optional<app::plugins::Entry> e = app::plugins::findByCamera("mock-001");
    QVERIFY(e.has_value());
    QVERIFY(e->cameraIds.contains("mock-001"));
    QVERIFY(!e->filePath.isEmpty());
    QVERIFY(e->instance != nullptr);
}

void TestPluginLoader::entries_returns_an_independent_snapshot() {
    app::plugins::unloadAll();
    app::plugins::scan({ m_pluginDir });
    const QVector<app::plugins::Entry> snapshot = app::plugins::entries();
    QVERIFY(!snapshot.isEmpty());

    // 快照不能是内部列表的别名：扫描线程之后清空/重建列表时，
    // 调用方手里的这份数据必须原样保留（Config 对话框就在另一个线程读）
    app::plugins::unloadAll();
    QVERIFY(!snapshot.isEmpty());
    QVERIFY(app::plugins::entries().isEmpty());
}

void TestPluginLoader::find_by_camera_returns_an_independent_entry() {
    app::plugins::unloadAll();
    app::plugins::scan({ m_pluginDir });
    const std::optional<app::plugins::Entry> entry =
        app::plugins::findByCamera("mock-001");
    QVERIFY(entry.has_value());

    // 拿到副本后再扫描/清空不能把结果变成悬空指针
    app::plugins::unloadAll();
    QVERIFY(entry->cameraIds.contains("mock-001"));
    QVERIFY(entry->instance != nullptr);
}

void TestPluginLoader::concurrent_scan_and_read_do_not_corrupt() {
    app::plugins::unloadAll();
    app::plugins::scan({ m_pluginDir });

    // Config 对话框在 GUI 线程读相机列表，插件扫描在 AppController 线程里
    // 增删列表。没有同步时 QVector 会在另一线程迭代途中重分配，写坏堆。
    std::atomic<bool> stop{ false };
    std::atomic<int> reads{ 0 };
    std::thread reader([&]() {
        while (!stop.load(std::memory_order_relaxed)) {
            const QStringList ids = app::plugins::enumerateCameras();
            const QVector<app::plugins::Entry> snapshot = app::plugins::entries();
            Q_UNUSED(ids);
            Q_UNUSED(snapshot);
            reads.fetch_add(1, std::memory_order_relaxed);
        }
    });

    int loaded = 0;
    for (int i = 0; i < 200; ++i) {
        app::plugins::unloadAll();
        loaded = app::plugins::scan({ m_pluginDir });
    }

    stop.store(true, std::memory_order_relaxed);
    reader.join();

    QVERIFY(loaded >= 1);
    QVERIFY(reads.load() > 0);
}

void TestPluginLoader::enumerate_cameras_returns_ids() {
    app::plugins::unloadAll();
    app::plugins::scan({ m_pluginDir });
    QStringList ids = app::plugins::enumerateCameras();
    QVERIFY(ids.contains("mock-001"));
}

void TestPluginLoader::unload_all_clears_entries() {
    app::plugins::unloadAll();
    app::plugins::scan({ m_pluginDir });
    QVERIFY(!app::plugins::entries().isEmpty());
    app::plugins::unloadAll();
    QVERIFY(app::plugins::entries().isEmpty());
}

void TestPluginLoader::missing_root_does_not_crash() {
    app::plugins::unloadAll();
    int loaded = app::plugins::scan({ "Z:/nonexistent/path/that/does/not/exist" });
    QCOMPARE(loaded, 0);
    QVERIFY(app::plugins::entries().isEmpty());
}

void TestPluginLoader::empty_dir_returns_zero() {
    app::plugins::unloadAll();
    const QString emptyDir = m_tempDir.path() + "/empty";
    QDir().mkpath(emptyDir);
    int loaded = app::plugins::scan({ emptyDir });
    QCOMPARE(loaded, 0);
    QVERIFY(app::plugins::entries().isEmpty());
}

void TestPluginLoader::scan_default_roots_includes_default_paths() {
    app::plugins::unloadAll();
    app::plugins::setExtraRoots({ m_pluginDir });
    int loaded = app::plugins::scanDefaultRoots();
    QVERIFY(loaded >= 1);
    QVERIFY(app::plugins::findByCamera("mock-001").has_value());
}

void TestPluginLoader::scan_invokes_progress_callback_for_each_file() {
    app::plugins::unloadAll();
    app::plugins::setScanProgressCallback({});

    QVector<QPair<int, int>> observations;   // (current, total) seen
    QStringList filesSeen;
    app::plugins::setScanProgressCallback(
        [&](int current, int total, const QString &file) {
            observations.append({ current, total });
            filesSeen.append(file);
        });

    int loaded = app::plugins::scan({ m_pluginDir });
    QVERIFY(loaded >= 1);

    QVERIFY(!observations.isEmpty());
    const int reportedTotal = observations.first().second;
    QCOMPARE(observations.size(), reportedTotal);

    // current must monotonically increase from 1 to total
    for (int i = 0; i < observations.size(); ++i)
        QCOMPARE(observations[i].first, i + 1);
    QSet<QString> unique(filesSeen.begin(), filesSeen.end());
    QCOMPARE(unique.size(), observations.size());

    app::plugins::setScanProgressCallback({});
}

QTEST_MAIN(TestPluginLoader)
#include "test_plugin_loader.moc"
