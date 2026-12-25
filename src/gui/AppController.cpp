#include "AppController.h"
#include "DebugMacros.h"
#include <QDebug>
#include <QCoreApplication>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QFile>
#include <QDir>
#include <QRegularExpression>
#include <qobject.h>

namespace {

// 旧版配置把 roi_x / roi_y 存成 0-based；现在参数 API 是 1-based，
// 0 等价于第一列/第一行。读取旧配置时顺手迁移，避免 GUI 显示和实际
// 驱动状态不一致。
void migrateLegacyRoiOffsets(QVariantMap &parameters)
{
    for (const char *name : {"roi_x", "roi_y"}) {
        auto it = parameters.find(QString::fromLatin1(name));
        if (it != parameters.end() && it.value().toInt() == 0) {
            it.value() = 1;
        }
    }
}

} // namespace


AppController::AppController(QObject *parent)
    : QObject(parent)
{
}

AppController::~AppController()
{
    if (m_driver) {
        disconnectCamera();
        saveDynamicConfig(m_cameraId, m_parameters);
    }
}

void AppController::scanPlugins()
{
    emit pluginScanStarted();

    app::plugins::setLoadFailedCallback(
        [this](const QString &filePath, const QString &error) {
            emit pluginLoadFailed(filePath, error);
        });
    app::plugins::setScanProgressCallback(
        [this](int current, int total, const QString &currentFile) {
            emit pluginScanProgress(current, total, currentFile);
        });
    int loaded = app::plugins::scanDefaultRoots();
    emit pluginScanCompleted(loaded, loaded);
}

QStringList AppController::availableCameras() const
{
    return app::plugins::enumerateCameras();
}

QVector<app::plugins::Entry> AppController::loadedPlugins() const
{
    return app::plugins::entries();
}

bool AppController::hasPlugins() const
{
    return !app::plugins::entries().isEmpty();
}

bool AppController::connectCamera(const QString &cameraId)
{
    if (!canConnect()) {
        qWarning() << "AppController: Cannot connect - current state:" << static_cast<int>(m_state.load());
        emit errorOccurred(CameraError::makeError(
            CameraError::Code::StateInvalid,
            "Cannot connect: Already connected or invalid state"));
        emit connectCameraFinished(cameraId, false, QStringLiteral("Invalid state"));
        return false;
    }

    if (cameraId.isEmpty()) {
        emit errorOccurred(CameraError::makeError(
            CameraError::Code::InvalidParameter,
            "Cannot connect: Empty camera ID"));
        emit connectCameraFinished(cameraId, false, QStringLiteral("Empty camera ID"));
        return false;
    }

    // Error 状态下重试连接（或连接失败后再次连接）时，旧的 driver 实例和
    // 信号连接可能还在。先断开，否则同一个 frameReady 会被处理多次。
    if (m_driver) {
        disconnectFromDriver();
    }

    enterConnectingState();
    m_cameraId = cameraId;

    const std::optional<app::plugins::Entry> pluginInfo = app::plugins::findByCamera(cameraId);
    if (!pluginInfo) {
        enterErrorState(CameraError::makeError(
            CameraError::Code::PluginLoadFailed,
            "No plugin found for camera: " + cameraId));
        emit connectCameraFinished(cameraId, false, QStringLiteral("No plugin found"));
        return false;
    }

    if (pluginInfo->instance) {
        m_driver = pluginInfo->instance;
    } else {
        enterErrorState(CameraError::makeError(
            CameraError::Code::PluginLoadFailed,
            "Failed to get driver instance"));
        emit connectCameraFinished(cameraId, false, QStringLiteral("Failed to get driver instance"));
        return false;
    }

    connect(m_driver, &ICameraDriver::frameReady,
            this, &AppController::onDriverFrameReady, Qt::DirectConnection);
    connect(m_driver, &ICameraDriver::captureStarted,
            this, &AppController::onDriverCaptureStarted, Qt::DirectConnection);
    connect(m_driver, &ICameraDriver::captureStopped,
            this, &AppController::onDriverCaptureStopped, Qt::DirectConnection);
    connect(m_driver, &ICameraDriver::connectionChanged,
            this, &AppController::onDriverConnectionChanged, Qt::DirectConnection);
    connect(m_driver, &ICameraDriver::errorOccurred,
            this, &AppController::onDriverError, Qt::DirectConnection);

    if (!m_driver->connectToCamera(cameraId)) {
        qWarning() << "AppController: Driver failed to connect";
        disconnectFromDriver();
        enterErrorState(CameraError::makeError(
            CameraError::Code::ConnectionFailed,
            "Driver failed to connect"));
        emit connectCameraFinished(cameraId, false, QStringLiteral("Driver failed to connect"));
        return false;
    }

    // 驱动连接时会把参数表重建为默认值，
    // 所以这里要把上次成功提交过的参数重新下发给驱动。
    restoreSavedParameters();

    enterConnectedState();
    emit connectCameraFinished(cameraId, true, QString());
    return true;
}

void AppController::disconnectCamera()
{
    if (!canDisconnect()) {
        return;
    }

    if (m_state.load() == CameraState::Acquiring) {
        stopCapture();
    }

    disconnectFromDriver();
    enterDisconnectedState();
    
    m_fisrtSetParameter = true;
}

bool AppController::isConnected() const
{
    return m_state.load() == CameraState::Connected;
}

bool AppController::isActive() const
{
    return m_state.load() == CameraState::Connected || m_state.load() == CameraState::Acquiring;
}

bool AppController::hasError() const
{
    return m_state.load() == CameraState::Error;
}

QString AppController::currentCameraId() const
{
    return m_cameraId;
}

bool AppController::startCapture(int captureCount)
{
    if (!canStartCapture()) {
        qWarning() << "AppController: Cannot start capture - not connected";
        emit errorOccurred(CameraError::makeError(
            CameraError::Code::StateInvalid,
            "Cannot start capture: Camera not ready"));
        return false;
    }

    if (!m_driver) {
        emit errorOccurred(CameraError::makeError(
            CameraError::Code::NotConnected,
            "Cannot start capture: No driver"));
        return false;
    }

    m_captureCount = captureCount;

    if (!m_driver->startCapture(captureCount)) {
        qWarning() << "AppController: Driver failed to start capture";
        emit errorOccurred(CameraError::makeError(
            CameraError::Code::CaptureFailed,
            "Failed to start capture"));
        return false;
    }

    return true;
}

void AppController::stopCapture(int timeoutMs)
{
    if (!canStopCapture()) {
        return;
    }

    if (m_driver) {
        m_driver->stopCapture(timeoutMs);
    }
}

bool AppController::canDisconnect() const
{
    return m_state.load() != CameraState::Disconnected;
}

bool AppController::canStartCapture() const
{
    return m_state.load() == CameraState::Connected;
}

bool AppController::canStopCapture() const
{
    return m_state.load() == CameraState::Acquiring;
}

bool AppController::canConfigure() const
{
    return m_state.load() == CameraState::Connected;
}

void AppController::enterConnectingState()
{
    setState(CameraState::Connecting);
}

void AppController::enterConnectedState()
{
    setState(CameraState::Connected);
}

void AppController::enterAcquiringState()
{
    setState(CameraState::Acquiring);
}

void AppController::enterDisconnectedState()
{
    setState(CameraState::Disconnected);
}

void AppController::enterErrorState(const CameraError &error)
{
    m_lastError = error;
    setState(CameraState::Error);
    emit errorOccurred(error);
}

void AppController::disconnectFromDriver()
{
    if (!m_driver) {
        return;
    }

    disconnect(m_driver, nullptr, this, nullptr);
    m_driver->disconnectCamera();
    m_driver = nullptr;
    m_cameraId.clear();
    // 未提交的暂存参数属于上一条连接，不能带到下一次连接里。
    m_pendingParameters.clear();
    m_fisrtSetParameter = true;
}

void AppController::cleanupDriver()
{
    if (m_driver) {
        disconnect(m_driver, nullptr, this, nullptr);
        m_driver = nullptr;
    }
    m_cameraId.clear();
}

QString AppController::getConfigDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/configs";
}

QString AppController::getConfigPath(const QString &cameraId)
{
    return getConfigDirectory() + "/" + sanitizeFilenameComponent(cameraId) + ".ini";
}

QString AppController::sanitizeFilenameComponent(const QString &name)
{
    if (name.isEmpty()) {
        return QStringLiteral("_");
    }
    QString s = name;
    static const QRegularExpression bad(R"([<>:"/\\|?*\x00-\x1F])");
    s.replace(bad, QStringLiteral("_"));
    while (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' '))) {
        s.chop(1);
    }
    if (s.isEmpty()) {
        s = QStringLiteral("_");
    }
    return s;
}

void AppController::saveDynamicConfig(const QString &cameraId, const QVariantMap &parameters)
{
    QString path = getConfigPath(cameraId);

    QFileInfo fileInfo(path);
    QDir dir = fileInfo.dir();
    if (!dir.exists()) {
        if (!dir.mkpath(".")) {
            qWarning() << "AppController: Failed to create directory for:" << path;
            return;
        }
    }

    if (!saveParameters(path, cameraId, parameters)) {
        qWarning() << "AppController: Failed to save dynamic config to:" << path;
    }
}

QVariantMap AppController::loadDynamicConfig(const QString &cameraId)
{
    QVariantMap parameters;
    QString path = getConfigPath(cameraId);

    QFile file(path);
    if (!file.exists()) {
        return parameters;
    }

    QString camId;
    if (!loadParameters(path, camId, parameters)) {
        qWarning() << "AppController: Failed to load dynamic config file:" << path;
        return QVariantMap();
    }

    migrateLegacyRoiOffsets(parameters);
    return parameters;
}

void AppController::restoreSavedParameters()
{
    if (!m_driver) {
        return;
    }

    const QVariantMap savedParams = loadDynamicConfig(m_cameraId);
    if (savedParams.isEmpty()) {
        return;
    }

    const QStringList paramNames = m_driver->parameterNames();
    QVariantMap restorable;
    for (auto it = savedParams.constBegin(); it != savedParams.constEnd(); ++it) {
        if (!paramNames.contains(it.key())) {
            continue;
        }
        const ParameterDefinition def = m_driver->parameter(it.key());
        if (!def.isValid() || def.isReadOnly) {
            continue;
        }
        restorable.insert(it.key(), it.value());
    }
    if (restorable.isEmpty()) {
        return;
    }

    QStringList failed;
    if (!m_driver->setParameters(restorable, &failed) || !failed.isEmpty()) {
        qWarning() << "AppController: Failed to restore parameters:" << failed;
        return;
    }
    if (!m_driver->commitParameters(&failed) || !failed.isEmpty()) {
        qWarning() << "AppController: Failed to commit restored parameters:" << failed;
    }
}

bool AppController::ensureDirectoryExists(const QString &dirPath)
{
    QFileInfo fileInfo(dirPath);
    QDir dir = fileInfo.dir();
    if (!dir.exists()) {
        return dir.mkpath(".");
    }
    return true;
}

QString AppController::variantToString(const QVariant &value)
{
    QString typePrefix;
    QString stringValue;

    switch (value.typeId()) {
    case QMetaType::Double:
    case QMetaType::Float:
        typePrefix = "double:";
        stringValue = value.toString();
        break;
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::UInt:
    case QMetaType::ULongLong:
        typePrefix = "int:";
        stringValue = value.toString();
        break;
    case QMetaType::Bool:
        typePrefix = "bool:";
        stringValue = value.toString();
        break;
    default:
        typePrefix = "string:";
        stringValue = value.toString();
        break;
    }

    return typePrefix + stringValue;
}

QVariant AppController::stringToVariant(const QString &valueStr)
{
    int colonPos = valueStr.indexOf(':');
    if (colonPos <= 0) {
        return valueStr;
    }

    QString typePrefix = valueStr.left(colonPos);
    QString actualValue = valueStr.mid(colonPos + 1);

    if (typePrefix == "double") {
        return QVariant(actualValue).toDouble();
    } else if (typePrefix == "int") {
        return QVariant(actualValue).toInt();
    } else if (typePrefix == "int64") {
        return QVariant(actualValue).toLongLong();
    } else if (typePrefix == "bool") {
        return QVariant(actualValue).toBool();
    } else {
        return actualValue;
    }
}

bool AppController::saveParameters(const QString &filePath,
                                 const QString &cameraId,
                                 const QVariantMap &parameters)
{
    if (!ensureDirectoryExists(filePath)) {
        qWarning() << "AppController: Failed to create directory for" << filePath;
        return false;
    }

    QSettings settings(filePath, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        qWarning() << "AppController: Failed to create QSettings for" << filePath;
        return false;
    }

    settings.beginGroup("Camera");
    settings.setValue("id", cameraId);
    settings.endGroup();

    settings.beginGroup("Parameters");
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it) {
        settings.setValue(it.key(), variantToString(it.value()));
    }
    settings.endGroup();

    settings.sync();
    return settings.status() == QSettings::NoError;
}

bool AppController::loadParameters(const QString &filePath,
                                 QString &cameraId,
                                 QVariantMap &parameters)
{
    QFileInfo fileInfo(filePath);
    if (!fileInfo.exists()) {
        return false;
    }

    QSettings settings(filePath, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        return false;
    }

    settings.beginGroup("Camera");
    cameraId = settings.value("id").toString();
    settings.endGroup();

    parameters.clear();
    settings.beginGroup("Parameters");
    const QStringList keys = settings.allKeys();
    for (const QString &key : keys) {
        parameters.insert(key, stringToVariant(settings.value(key).toString()));
    }
    settings.endGroup();

    return true;
}

// ——— Public State Access ———

CameraState AppController::state() const
{
    return m_state.load();
}

// ——— Private Helpers ———

void AppController::setState(CameraState newState)
{
    if (m_state.load() != newState) {
        m_state.store(newState);
        emit stateChanged(newState);
    }
}

bool AppController::canConnect() const
{
    return m_state.load() == CameraState::Disconnected || m_state.load() == CameraState::Error;
}

// ——— Parameter Management ———

QVariantMap AppController::allParameters() const
{
    return m_parameters;
}

QStringList AppController::parameterNames() const
{
    if (!m_driver) {
        return QStringList();
    }
    return m_driver->parameterNames();
}

ParameterDefinition AppController::parameter(const QString &name) const
{
    if (!m_driver) {
        return ParameterDefinition();
    }
    return m_driver->parameter(name);
}

QVariant AppController::parameterValue(const QString &name) const
{
    if (!m_driver) {
        return QVariant();
    }
    return m_driver->parameterValue(name);
}

bool AppController::setParameter(const QString &name, const QVariant &value)
{
    if (!m_driver) {
        return false;
    }

    QVariant oldValue = m_parameters.value(name);
    if (!m_fisrtSetParameter && oldValue == value && !m_pendingParameters.contains(name)) {
        return true;
    }

    if (m_driver->setParameter(name, value)) {
        m_pendingParameters[name] = value;
        if(m_fisrtSetParameter){
            PARAM_DEBUG << "First set parameter:" << name << ":" << value;
        } else {
            PARAM_DEBUG << name << ":" << oldValue << "->" << value;
        }
        return true;
    }
    return false;
}

bool AppController::setParameters(const QVariantMap &params)
{
    if (!m_driver) {
        emit setParametersFinished(params.keys());
        return false;
    }
    
    QVariantMap filteredParams = params;
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        QVariant oldValue = m_parameters.value(it.key());
        if (!m_fisrtSetParameter && oldValue == it.value() && !m_pendingParameters.contains(it.key())) {
            filteredParams.remove(it.key());
            continue;
        }
        PARAM_DEBUG << it.key() << ":" << oldValue << "->" << it.value();
    }

    QStringList failed;
    bool ok = m_driver->setParameters(filteredParams, &failed);

    if (failed.isEmpty()) {
        for (auto it = filteredParams.constBegin(); it != filteredParams.constEnd(); ++it) {
            m_pendingParameters[it.key()] = it.value();
        }
    } else {
        for (const QString &name : failed) {
            m_pendingParameters.remove(name);
        }
    }

    m_fisrtSetParameter = false;
    emit setParametersFinished(failed);
    return ok && failed.isEmpty();
}

bool AppController::validateParameters()
{
    if (!m_driver) {
        return false;
    }
    return m_driver->validateParameters();
}

bool AppController::commitParameters()
{
    if (!m_driver || !m_driver->isConnected()) {
        emit commitParametersFinished(m_pendingParameters.keys());
        return false;
    }

    QStringList failed;
    bool ok = m_driver->commitParameters(&failed);

    if (failed.isEmpty()) {
        for (auto it = m_pendingParameters.constBegin(); it != m_pendingParameters.constEnd(); ++it) {
            m_parameters[it.key()] = it.value();
        }
        m_pendingParameters.clear();
        saveDynamicConfig(m_cameraId, m_parameters);
    } else {
        QStringList stagedNames = m_pendingParameters.keys();
        for (const QString &name : failed) {
            m_pendingParameters.remove(name);
        }
        for (auto it = m_pendingParameters.constBegin(); it != m_pendingParameters.constEnd(); ++it) {
            m_parameters[it.key()] = it.value();
        }
        m_pendingParameters.clear();
        Q_UNUSED(stagedNames);
    }
    
    // update dynamic parameters
    QStringList paramNames = parameterNames();
    for (const QString &paramName : paramNames) {
        ParameterDefinition def = parameter(paramName);
        if (def.isDynamic && !def.isReadOnly) {
            m_parameters[paramName] = parameterValue(paramName);
        }
    }

    emit commitParametersFinished(failed);
    return ok && failed.isEmpty();
}

// ——— Private Slots ———

void AppController::onDriverFrameReady(const QSharedPointer<QImage> &image,
                                        quint64 timestamp,
                                        int frameNumber,
                                        const QString &cameraId,
                                     const QVariantMap &parameters)
{
    if (!image) {
        return;
    }

    ImageData frame;
    frame.image = *image;
    frame.timestamp = timestamp;
    frame.frameNumber = frameNumber;
    frame.cameraId = cameraId;
    frame.parameters = parameters;

    emit frameReady(frame);
}

void AppController::onDriverCaptureStarted(const QString &cameraId)
{
    Q_UNUSED(cameraId);
    enterAcquiringState();
    emit captureStarted();
}

void AppController::onDriverCaptureStopped(const QString &cameraId)
{
    Q_UNUSED(cameraId);
    setState(CameraState::Connected);
    emit captureStopped();
}
void AppController::onDriverConnectionChanged(bool connected, const QString &cameraId)
{
    Q_UNUSED(cameraId);
    if (connected && m_state.load() != CameraState::Connected) {
        QStringList paramNames = m_driver->parameterNames();
        for (const QString &name : paramNames) {
            ParameterDefinition def = m_driver->parameter(name);
            if (def.isValid()) {
                m_parameters[name] = def.defaultValue;
            }
        }

        QVariantMap savedParams = loadDynamicConfig(m_cameraId);
        for (auto it = savedParams.constBegin(); it != savedParams.constEnd(); ++it) {
            if (m_parameters.contains(it.key())) {
                m_parameters[it.key()] = it.value();
            }
        }

        setState(CameraState::Connected);
    } else {
        setState(CameraState::Disconnected);
    }
}

void AppController::onDriverError(const CameraError &error)
{
    // 单帧获取失败只说明这次采集失败，不代表相机断开了。QHY 在
    // start 后立刻 stop 时会取消曝光，从而走到这里；若把它升级成
    // Error 状态，GUI 会清空参数面板、假装断开，用户重连后还会因为
    // 旧信号连接重复保存。真正的连接错误由 connectionChanged 报告。
    if (error.code == CameraError::Code::CaptureFailed &&
        error.severity == CameraError::Severity::Error) {
        m_lastError = error;
        emit errorOccurred(error);
        return;
    }

    if (error.severity == CameraError::Severity::Error ||
        error.severity == CameraError::Severity::Fatal) {
        enterErrorState(error);                       // 内部已 emit
    } else {
        m_lastError = error;
        emit errorOccurred(error);                    // 仅 Warning/Info 走这里
    }
}
