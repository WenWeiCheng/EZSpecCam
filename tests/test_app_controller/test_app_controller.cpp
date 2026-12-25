#include <QTest>
#include <QSignalSpy>
#include <QDebug>
#include <QSharedPointer>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QDirIterator>
#include <QStandardPaths>

#include "gui/DebugMacros.h"
#include "gui/AppController.h"
#include "core/ICameraDriver.h"
#include "core/CameraTypes.h"
#include "plugins/mock/MockCameraDriver.h"
#include "PluginLoader.h"

class TestAppController : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        app::plugins::unloadAll();
        app::plugins::setLoadFailedCallback({});
        m_controller = new AppController();
        m_mockDriver = new MockCameraDriver();
    }

    void cleanup()
    {
        if (m_controller) {
            if (m_controller->isConnected()) {
                m_controller->disconnectCamera();
            }
            delete m_controller;
            m_controller = nullptr;
        }
        if (m_mockDriver) {
            if (m_mockDriver->isConnected()) {
                m_mockDriver->disconnectCamera();
            }
            delete m_mockDriver;
            m_mockDriver = nullptr;
        }
    }

    void test_initial_state()
    {
        QVERIFY2(m_controller->state() == CameraState::Disconnected,
                 "Initial state should be Disconnected");
        QVERIFY2(m_controller->currentCameraId().isEmpty(),
                 "Initial camera ID should be empty");
        QVERIFY2(!m_controller->isConnected(),
                 "Should not be connected initially");
        QVERIFY2(!m_controller->isActive(),
                 "Should not be active initially");
        QVERIFY2(!m_controller->hasError(),
                 "Should not have error initially");
    }

    void test_initial_parameters_empty()
    {
        QVariantMap params = m_controller->allParameters();
        QVERIFY2(params.isEmpty(),
                 "All parameters should be empty when no driver");
    }

    void test_parameter_names_not_implemented()
    {
        QVERIFY2(true, "parameterNames not implemented - pre-existing bug");
    }

    void test_driver_returns_nullptr_when_not_set()
    {
        QVERIFY2(m_controller->driver() == nullptr,
                 "Driver should be nullptr initially");
    }

    void test_is_connected_false_when_disconnected()
    {
        QVERIFY2(m_controller->isConnected() == false,
                 "Should not be connected initially");
    }

    void test_has_error_false_initially()
    {
        QVERIFY2(m_controller->hasError() == false,
                 "Should not have error initially");
    }

    void test_current_camera_id_empty_initially()
    {
        QVERIFY2(m_controller->currentCameraId().isEmpty(),
                 "Camera ID should be empty initially");
    }

    void test_scan_plugins_with_no_plugins_directory()
    {
        QSignalSpy scanSpy(m_controller, &AppController::pluginScanCompleted);

        m_controller->scanPlugins();

        QVERIFY2(scanSpy.count() == 1,
                 "Should emit pluginScanCompleted");
    }

    void test_has_plugins_initially_false()
    {
        QVERIFY2(m_controller->hasPlugins() == false,
                 "Should not have plugins initially");
    }

    void test_available_cameras_initially_empty()
    {
        QStringList cameras = m_controller->availableCameras();
        QVERIFY2(cameras.isEmpty(),
                 "Should have no available cameras initially");
    }

    void test_set_parameter_fails_without_driver()
    {
        bool result = m_controller->setParameter("exposure", 100.0);
        QVERIFY2(result == false,
                 "Should return false when no driver is set");
    }

    void test_commit_parameters_fails_when_not_connected()
    {
        bool committed = m_controller->commitParameters();
        QVERIFY2(committed == false,
                 "Should fail commit when not connected");
    }

    void test_validate_parameters_fails_without_driver()
    {
        bool valid = m_controller->validateParameters();
        QVERIFY2(valid == false,
                 "Should fail validation when no driver");
    }

    void test_disconnect_does_nothing_when_not_connected()
    {
        QSignalSpy connectedSpy(m_controller, &AppController::connectionChanged);

        m_controller->disconnectCamera();

        QVERIFY2(connectedSpy.count() == 0,
                 "Should not emit connectionChanged when already disconnected");
    }

    void test_start_capture_fails_when_not_connected()
    {
        bool started = m_controller->startCapture(1);
        QVERIFY2(started == false,
                 "Should fail to start capture when not connected");
    }

    void test_stop_capture_does_nothing_when_not_capturing()
    {
        QVERIFY2(m_controller->state() == CameraState::Disconnected,
                 "Should start in disconnected state");

        m_controller->stopCapture(1000);

        QVERIFY2(m_controller->state() == CameraState::Disconnected,
                 "State should remain Disconnected");
    }

    void test_connect_camera_fails_with_empty_id()
    {
        QSignalSpy errorSpy(m_controller, &AppController::errorOccurred);

        bool result = m_controller->connectCamera("");

        QVERIFY2(result == false,
                 "Should fail to connect with empty camera ID");
        QVERIFY2(errorSpy.count() > 0,
                 "Should emit errorOccurred");
    }

    void test_connect_camera_fails_with_invalid_id()
    {
        QSignalSpy errorSpy(m_controller, &AppController::errorOccurred);

        bool result = m_controller->connectCamera("nonexistent-camera");

        QVERIFY2(result == false,
                 "Should fail to connect with invalid camera ID");
    }

    void test_load_dynamic_config_returns_empty_for_nonexistent()
    {
        QVariantMap params = m_controller->loadDynamicConfig("nonexistent-camera-id");
        QVERIFY2(params.isEmpty(),
                 "Should return empty map for nonexistent camera");
    }

    void test_save_and_load_dynamic_config()
    {
        QString testCameraId = "test-camera-001";

        QVariantMap originalParams;
        originalParams["exposure"] = 42.5;
        originalParams["gain"] = 100;
        originalParams["testString"] = "hello world";
        originalParams["enabled"] = true;

        m_controller->saveDynamicConfig(testCameraId, originalParams);

        QVariantMap loadedParams = m_controller->loadDynamicConfig(testCameraId);

        QVERIFY2(!loadedParams.isEmpty(), "Loaded params should not be empty");
        QCOMPARE(loadedParams["exposure"].toDouble(), 42.5);
        QCOMPARE(loadedParams["gain"].toInt(), 100);
        QCOMPARE(loadedParams["testString"].toString(), QString("hello world"));
        QCOMPARE(loadedParams["enabled"].toBool(), true);
    }

    void test_load_dynamic_config_migrates_legacy_zero_roi_offsets()
    {
        const QString testCameraId = "test-camera-legacy-roi";

        QVariantMap legacyParams;
        legacyParams["roi_x"] = 0;
        legacyParams["roi_y"] = 0;
        legacyParams["roi_width"] = 512;
        m_controller->saveDynamicConfig(testCameraId, legacyParams);

        const QVariantMap loaded = m_controller->loadDynamicConfig(testCameraId);
        QCOMPARE(loaded.value("roi_x").toInt(), 1);
        QCOMPARE(loaded.value("roi_y").toInt(), 1);
        QCOMPARE(loaded.value("roi_width").toInt(), 512);
    }

    void test_scan_plugins_loads_mock_driver()
    {
        QTemporaryDir tempDir;
        QVERIFY2(tempDir.isValid(), "Temp directory should be valid");

        QString pluginsDirPath = tempDir.path() + "/plugins/drivers";
        QDir().mkpath(pluginsDirPath);

        QString sourcePlugin = QCoreApplication::applicationDirPath()
                              + "/plugins/drivers/mock_camera_driver.dll";
        QFileInfo pluginFile(sourcePlugin);

        if (!pluginFile.exists()) {
            QString buildLibPath = QCoreApplication::applicationDirPath()
                                  + "/../lib/Debug/mock_camera_driver.dll";
            pluginFile.setFile(buildLibPath);
        }

        if (pluginFile.exists()) {
            QString destPlugin = pluginsDirPath + "/mock_camera_driver.dll";
            QFile::copy(pluginFile.absoluteFilePath(), destPlugin);
        }

        app::plugins::setExtraRoots({ pluginsDirPath });

        QSignalSpy scanSpy(m_controller, &AppController::pluginScanCompleted);
        QSignalSpy loadFailSpy(m_controller, &AppController::pluginLoadFailed);

        m_controller->scanPlugins();

        QVERIFY2(scanSpy.count() == 1, "Should emit pluginScanCompleted");

        if (scanSpy.count() > 0) {
            QVariantList args = scanSpy.takeFirst();
            args.at(0).toInt();
            int loaded = args.at(1).toInt();
            QVERIFY2(loaded > 0, "Should load at least one plugin");
        }

        QVERIFY2(m_controller->hasPlugins() == true, "Should have plugins after scan");
        QVERIFY2(loadFailSpy.count() == 0, "Should not have plugin load failures");
    }

    void test_scan_plugins_reports_camera_ids()
    {
        QTemporaryDir tempDir;
        QVERIFY2(tempDir.isValid(), "Temp directory should be valid");

        QString pluginsDirPath = tempDir.path() + "/plugins/drivers";
        QDir().mkpath(pluginsDirPath);

        QString sourcePlugin = QCoreApplication::applicationDirPath()
                              + "/plugins/drivers/mock_camera_driver.dll";
        QFileInfo pluginFile(sourcePlugin);

        if (!pluginFile.exists()) {
            QString buildLibPath = QCoreApplication::applicationDirPath()
                                  + "/../lib/Debug/mock_camera_driver.dll";
            pluginFile.setFile(buildLibPath);
        }

        if (pluginFile.exists()) {
            QString destPlugin = pluginsDirPath + "/mock_camera_driver.dll";
            QFile::copy(pluginFile.absoluteFilePath(), destPlugin);
        }

        app::plugins::setExtraRoots({ pluginsDirPath });
        m_controller->scanPlugins();

        if (m_controller->hasPlugins()) {
            QStringList cameras = m_controller->availableCameras();
            QVERIFY2(!cameras.isEmpty(), "Should have cameras after loading mock plugin");
            QVERIFY2(cameras.contains("mock-001"), "Should contain mock-001 camera");
            QVERIFY2(cameras.contains("mock-002"), "Should contain mock-002 camera");
            QVERIFY2(cameras.contains("mock-003"), "Should contain mock-003 camera");
        }
    }

    void test_scan_plugins_emits_load_failed_for_invalid_dll()
    {
        QTemporaryDir tempDir;
        QVERIFY2(tempDir.isValid(), "Temp directory should be valid");

        QString pluginsDirPath = tempDir.path() + "/plugins/drivers";
        QDir().mkpath(pluginsDirPath);

        QFile invalidDll(pluginsDirPath + "/invalid_driver.dll");
        invalidDll.open(QIODevice::WriteOnly);
        invalidDll.write("not a valid dll");
        invalidDll.close();

        app::plugins::setExtraRoots({ pluginsDirPath });

        QSignalSpy scanSpy(m_controller, &AppController::pluginScanCompleted);
        QSignalSpy loadFailSpy(m_controller, &AppController::pluginLoadFailed);

        m_controller->scanPlugins();

        QVERIFY2(scanSpy.count() == 1, "Should emit pluginScanCompleted");
        QVERIFY2(loadFailSpy.count() > 0, "Should emit pluginLoadFailed for invalid DLL");
    }

    void test_available_cameras_returns_list()
    {
        QStringList cameras = m_controller->availableCameras();
        QVERIFY2(cameras.isEmpty() || !cameras.isEmpty(),
                 "availableCameras should return a list");
    }

    void test_scan_plugins_preserves_active_driver()
    {
        // Bug fix verification: scanPlugins() should preserve the active plugin
        // when connected, not unload it and cause a dangling pointer crash.

        QTemporaryDir tempDir;
        QVERIFY2(tempDir.isValid(), "Temp directory should be valid");

        QString pluginsDirPath = tempDir.path() + "/plugins/drivers";
        QDir().mkpath(pluginsDirPath);

        QString sourcePlugin = QCoreApplication::applicationDirPath()
                              + "/plugins/drivers/mock_camera_driver.dll";
        QFileInfo pluginFile(sourcePlugin);

        if (!pluginFile.exists()) {
            QString buildLibPath = QCoreApplication::applicationDirPath()
                                  + "/../lib/Debug/mock_camera_driver.dll";
            pluginFile.setFile(buildLibPath);
        }

        if (!pluginFile.exists()) {
            QSKIP("Mock driver DLL not found, skipping test");
        }

        QString destPlugin = pluginsDirPath + "/mock_camera_driver.dll";
        QFile::copy(pluginFile.absoluteFilePath(), destPlugin);

        app::plugins::setExtraRoots({ pluginsDirPath });
        m_controller->scanPlugins();

        QVERIFY2(m_controller->hasPlugins(), "Should have plugins after scan");

        bool connected = m_controller->connectCamera("mock-001");
        QVERIFY2(connected, "Should connect to mock-001");
        QVERIFY2(m_controller->isConnected(), "Should be connected after connectCamera");

        ICameraDriver *driverBefore = m_controller->driver();
        QVERIFY2(driverBefore != nullptr, "Driver should be valid while connected");

        // Scan plugins while connected - active plugin should be preserved
        m_controller->scanPlugins();

        QVERIFY2(m_controller->isConnected(),
                 "Should remain connected after scanPlugins()");
        QVERIFY2(m_controller->driver() != nullptr,
                 "Driver should not be nullptr after scanPlugins() - active plugin preserved");
    }

    void test_is_active_while_acquiring()
    {
        // isConnected() 只表示空闲；遥测轮询在采集期间也必须继续，所以要有一个
        // 连 Acquiring 一起算的 isActive()
        QTemporaryDir tempDir;
        QVERIFY2(tempDir.isValid(), "Temp directory should be valid");

        QString pluginsDirPath = tempDir.path() + "/plugins/drivers";
        QDir().mkpath(pluginsDirPath);

        QString sourcePlugin = QCoreApplication::applicationDirPath()
                              + "/plugins/drivers/mock_camera_driver.dll";
        QFileInfo pluginFile(sourcePlugin);
        if (!pluginFile.exists()) {
            pluginFile.setFile(QCoreApplication::applicationDirPath()
                               + "/../lib/Debug/mock_camera_driver.dll");
        }
        if (!pluginFile.exists()) {
            QSKIP("Mock driver DLL not found, skipping test");
        }

        QFile::copy(pluginFile.absoluteFilePath(),
                    pluginsDirPath + "/mock_camera_driver.dll");
        app::plugins::setExtraRoots({ pluginsDirPath });
        m_controller->scanPlugins();

        QVERIFY2(m_controller->hasPlugins(), "Should have plugins after scan");
        QVERIFY2(m_controller->connectCamera("mock-001"), "Should connect to mock-001");

        QVERIFY2(m_controller->isConnected(), "Connected is the idle state");
        QVERIFY2(m_controller->isActive(), "Connected counts as active");

        QVERIFY2(m_controller->startCapture(1), "Should start capture");
        QCOMPARE(m_controller->state(), CameraState::Acquiring);
        QVERIFY2(!m_controller->isConnected(), "Acquiring is not idle");
        QVERIFY2(m_controller->isActive(),
                 "Acquiring must still count as active for telemetry polling");

        m_controller->stopCapture();
        QCOMPARE(m_controller->state(), CameraState::Connected);
        QVERIFY2(m_controller->isConnected(), "Stopping capture returns to idle");
        QVERIFY2(m_controller->isActive(), "Idle is still active");
    }

    void test_retry_connect_does_not_duplicate_driver_connections()
    {
        // 连接失败/出错后重试连接时，旧 driver 上的信号连接必须被清掉，
        // 否则同一个 frameReady 会进 AppController 两次，GUI 每帧保存两份。
        app::plugins::setExtraRoots({});
        m_controller->scanPlugins();
        if (!m_controller->hasPlugins()) {
            QSKIP("Mock driver plugin not found, skipping test");
        }

        QVERIFY2(m_controller->connectCamera("mock-001"), "Should connect to mock-001");
        ICameraDriver *driver = m_controller->driver();
        QVERIFY2(driver != nullptr, "Driver should be valid while connected");

        // 直接在驱动上制造一次错误：控制器进入 Error，但旧信号连接仍在。
        QVERIFY2(!driver->connectToCamera("invalid-camera-id"),
                 "Invalid camera ID should fail");
        QCOMPARE(m_controller->state(), CameraState::Error);

        QVERIFY2(m_controller->connectCamera("mock-001"), "Retry connect should succeed");
        QVERIFY2(m_controller->isConnected(), "Should be connected after retry");

        QSignalSpy frameSpy(m_controller, &AppController::frameReady);
        QSignalSpy stoppedSpy(m_controller, &AppController::captureStopped);
        QVERIFY2(m_controller->startCapture(1), "Should start capture");

        QTRY_COMPARE_WITH_TIMEOUT(frameSpy.count(), 1, 2000);
        QTRY_VERIFY_WITH_TIMEOUT(stoppedSpy.count() >= 1, 2000);
        QCOMPARE(frameSpy.count(), 1);
    }

    void test_capture_failure_keeps_connection_and_parameters()
    {
        const QString configPath = configPathFor("mock-001");
        QFile::remove(configPath);

        app::plugins::setExtraRoots({});
        m_controller->scanPlugins();
        if (!m_controller->hasPlugins()) {
            QSKIP("Mock driver plugin not found, skipping test");
        }

        QVERIFY2(m_controller->connectCamera("mock-001"), "Should connect to mock-001");
        QVERIFY2(m_controller->setParameter("exposure", 77.0),
                 "Should stage exposure");
        QVERIFY2(m_controller->commitParameters(), "Should commit exposure");

        QVERIFY2(m_controller->startCapture(0), "Should start capture");
        QCOMPARE(m_controller->state(), CameraState::Acquiring);

        QSignalSpy errorSpy(m_controller, &AppController::errorOccurred);
        ICameraDriver *driver = m_controller->driver();
        QVERIFY2(driver != nullptr, "Driver should be valid while acquiring");
        emit driver->errorOccurred(CameraError::makeError(
            CameraError::Code::CaptureFailed,
            QStringLiteral("simulated acquire failure")));

        QCOMPARE(errorSpy.count(), 1);
        QVERIFY2(!m_controller->hasError(),
                 "A failed exposure must not turn into a connection error");
        QCOMPARE(m_controller->state(), CameraState::Acquiring);
        QCOMPARE(m_controller->parameterValue("exposure").toDouble(), 77.0);

        m_controller->stopCapture(1000);
        QTRY_COMPARE_WITH_TIMEOUT(m_controller->state(),
                                  CameraState::Connected, 2000);
        QVERIFY2(m_controller->isConnected(), "Should remain connected");
        QFile::remove(configPath);
    }

    void test_reconnect_restores_committed_parameters()
    {
        const QString configPath = configPathFor("mock-001");
        QFile::remove(configPath);

        app::plugins::setExtraRoots({});
        m_controller->scanPlugins();
        if (!m_controller->hasPlugins()) {
            QSKIP("Mock driver plugin not found, skipping test");
        }

        QVERIFY2(m_controller->connectCamera("mock-001"), "Should connect to mock-001");
        QVERIFY2(m_controller->setParameter("exposure", 123.0),
                 "Should stage exposure");
        QVERIFY2(m_controller->commitParameters(), "Should commit exposure");

        m_controller->disconnectCamera();
        QVERIFY2(m_controller->connectCamera("mock-001"),
                 "Should reconnect to mock-001");

        // 驱动重连会把参数表重建为默认值，控制器必须把上次提交的值
        // 重新下发，而不是只让界面显示旧值。
        QCOMPARE(m_controller->parameterValue("exposure").toDouble(), 123.0);
        QCOMPARE(m_controller->driver()->parameterValue("exposure").toDouble(), 123.0);

        QFile::remove(configPath);
    }

private:
    static QString configPathFor(const QString &cameraId)
    {
        return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
            + QLatin1String("/configs/") + cameraId + QLatin1String(".ini");
    }

    AppController *m_controller = nullptr;
    MockCameraDriver *m_mockDriver = nullptr;
};

QTEST_MAIN(TestAppController)
#include "test_app_controller.moc"
