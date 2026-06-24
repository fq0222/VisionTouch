#include "screencastcontroller.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {
QPointer<ScreenCastController> g_screenCastMessageController;
QtMessageHandler g_previousMessageHandler = nullptr;
bool g_messageHandlerInstalled = false;

/**
 * @brief 捕获 QtScrcpyCore 的关键控制通道日志并转发到 QML 运行日志。
 *
 * QtScrcpyCore 的触控写入和 Android server 输出都发生在上游内部，页面层只能知道事件
 * 已经进入桥接对象。这里筛选固定前缀的控制通道日志和 ADB server 输出，异步转发到控制器，
 * 便于判断点击无响应时是客户端控制包异常、socket 不可用，还是 Android 端忽略/注入失败。
 */
void handleQtScrcpyMessage(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const bool shouldForward = message.contains(QStringLiteral("[QtScrcpyCore]"))
        || message.contains(QStringLiteral("AdbProcessImpl::out:"))
        || message.contains(QStringLiteral("AdbProcessImpl::error:"));
    if (shouldForward && g_screenCastMessageController) {
        const QString logMessage = message;
        QPointer<ScreenCastController> controller = g_screenCastMessageController;
        QMetaObject::invokeMethod(controller.data(), [controller, logMessage]() {
            if (controller) {
                controller->appendUiLog(logMessage);
            }
        }, Qt::QueuedConnection);
    }

    if (g_previousMessageHandler) {
        g_previousMessageHandler(type, context, message);
    }
}
}

ScreenCastController::ScreenCastController(QObject *parent)
    : QObject(parent)
{
    g_screenCastMessageController = this;
    if (!g_messageHandlerInstalled) {
        g_previousMessageHandler = qInstallMessageHandler(handleQtScrcpyMessage);
        g_messageHandlerInstalled = true;
    }

#ifdef Q_OS_WIN
    qsc::AdbProcess::setAdbPath(applicationFilePath(QStringLiteral("adb.exe")));
#else
    qsc::AdbProcess::setAdbPath(applicationFilePath(QStringLiteral("adb")));
#endif

    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, &ScreenCastController::handleAdbResult);
    connect(&qsc::IDeviceManage::getInstance(),
            &qsc::IDeviceManage::deviceConnected,
            this,
            &ScreenCastController::handleDeviceConnected);
    connect(&qsc::IDeviceManage::getInstance(),
            &qsc::IDeviceManage::deviceDisconnected,
            this,
            &ScreenCastController::handleDeviceDisconnected);

    setStatusText(QStringLiteral("等待刷新设备。"));
    appendLog(QStringLiteral("投屏控制器已初始化，ADB 路径：%1").arg(applicationFilePath(QStringLiteral("adb.exe"))));
}

ScreenCastController::~ScreenCastController()
{
    qsc::IDeviceManage::getInstance().disconnectAllDevice();
    if (g_screenCastMessageController == this) {
        g_screenCastMessageController.clear();
        qInstallMessageHandler(g_previousMessageHandler);
        g_previousMessageHandler = nullptr;
        g_messageHandlerInstalled = false;
    }
}

QStringList ScreenCastController::devices() const
{
    return m_devices;
}

QString ScreenCastController::selectedSerial() const
{
    return m_selectedSerial;
}

void ScreenCastController::setSelectedSerial(const QString &serial)
{
    if (m_selectedSerial == serial) {
        return;
    }

    m_selectedSerial = serial;
    emit selectedSerialChanged();
}

QString ScreenCastController::activeSerial() const
{
    return m_activeSerial;
}

int ScreenCastController::maxSize() const
{
    return m_maxSize;
}

void ScreenCastController::setMaxSize(int maxSize)
{
    if (m_maxSize == maxSize) {
        return;
    }

    m_maxSize = maxSize;
    emit maxSizeChanged();
    appendLog(QStringLiteral("投屏分辨率已切换：%1").arg(maxSize == 0 ? QStringLiteral("原始") : QString::number(maxSize)));

    if (!m_activeSerial.isEmpty()) {
        restartMirrorForSettings(m_activeSerial, QStringLiteral("分辨率"));
    }
}

int ScreenCastController::bitRate() const
{
    return m_bitRate;
}

void ScreenCastController::setBitRate(int bitRate)
{
    if (bitRate <= 0 || m_bitRate == bitRate) {
        return;
    }

    m_bitRate = bitRate;
    emit bitRateChanged();
    appendLog(QStringLiteral("投屏码率已切换：%1 Mbps").arg(m_bitRate / 1000000));

    if (!m_activeSerial.isEmpty()) {
        restartMirrorForSettings(m_activeSerial, QStringLiteral("码率"));
    }
}

int ScreenCastController::captureOrientation() const
{
    return m_captureOrientation;
}

QString ScreenCastController::wifiIp() const
{
    return m_wifiIp;
}

void ScreenCastController::setWifiIp(const QString &wifiIp)
{
    if (m_wifiIp == wifiIp) {
        return;
    }

    m_wifiIp = wifiIp.trimmed();
    emit wifiIpChanged();
}

QString ScreenCastController::wifiPort() const
{
    return m_wifiPort;
}

void ScreenCastController::setWifiPort(const QString &wifiPort)
{
    if (m_wifiPort == wifiPort) {
        return;
    }

    m_wifiPort = wifiPort.trimmed();
    emit wifiPortChanged();
}

QString ScreenCastController::statusText() const
{
    return m_statusText;
}

QString ScreenCastController::logText() const
{
    return m_logs.join(QLatin1Char('\n'));
}

QStringList ScreenCastController::logLines() const
{
    return m_logs;
}

void ScreenCastController::refreshDevices()
{
    if (adbBusy()) {
        return;
    }

    m_pendingCommand = PendingAdbCommand::RefreshDevices;
    setStatusText(QStringLiteral("正在刷新设备列表..."));
    appendLog(QStringLiteral("执行 ADB 设备刷新。"));
    m_adb.execute(QString(), QStringList() << QStringLiteral("devices"));
}

void ScreenCastController::connectUsb()
{
    QString serial = m_selectedSerial.trimmed();
    if (serial.isEmpty()) {
        for (const QString &candidate : m_devices) {
            if (!isWifiSerial(candidate)) {
                serial = candidate;
                break;
            }
        }
    }

    if (serial.isEmpty()) {
        setStatusText(QStringLiteral("未找到可用 USB 设备，请先刷新设备。"));
        appendLog(QStringLiteral("USB 连接失败：设备列表为空。"));
        return;
    }

    setSelectedSerial(serial);
    startMirror(serial);
}

void ScreenCastController::getWifiIp()
{
    if (adbBusy()) {
        return;
    }

    const QString serial = m_selectedSerial.trimmed();
    if (serial.isEmpty()) {
        setStatusText(QStringLiteral("请先选择 USB 设备再获取 WiFi IP。"));
        appendLog(QStringLiteral("获取 WiFi IP 失败：未选择 USB 设备。"));
        return;
    }

    m_pendingCommand = PendingAdbCommand::GetWifiIp;
    setStatusText(QStringLiteral("正在读取设备 WiFi IP..."));
    appendLog(QStringLiteral("读取设备 WiFi IP，设备：%1").arg(serial));
    m_adb.execute(serial, QStringList() << QStringLiteral("shell") << QStringLiteral("ifconfig") << QStringLiteral("wlan0"));
}

void ScreenCastController::startAdbd()
{
    if (adbBusy()) {
        return;
    }

    const QString serial = m_selectedSerial.trimmed();
    if (serial.isEmpty()) {
        setStatusText(QStringLiteral("请先选择 USB 设备再开启无线调试。"));
        appendLog(QStringLiteral("开启无线调试失败：未选择 USB 设备。"));
        return;
    }

    const QString port = m_wifiPort.trimmed().isEmpty() ? QStringLiteral("5555") : m_wifiPort.trimmed();
    m_pendingCommand = PendingAdbCommand::StartAdbd;
    setStatusText(QStringLiteral("正在开启设备无线调试端口..."));
    appendLog(QStringLiteral("执行 adb tcpip，设备：%1，端口：%2").arg(serial, port));
    m_adb.execute(serial, QStringList() << QStringLiteral("tcpip") << port);
}

void ScreenCastController::connectWifi()
{
    if (adbBusy()) {
        return;
    }

    if (m_wifiIp.trimmed().isEmpty()) {
        setStatusText(QStringLiteral("请输入 WiFi IP。"));
        appendLog(QStringLiteral("WiFi 连接失败：IP 为空。"));
        return;
    }

    const QString port = m_wifiPort.trimmed().isEmpty() ? QStringLiteral("5555") : m_wifiPort.trimmed();
    const QString address = QStringLiteral("%1:%2").arg(m_wifiIp.trimmed(), port);
    m_pendingCommand = PendingAdbCommand::ConnectWifi;
    setStatusText(QStringLiteral("正在连接 WiFi 设备..."));
    appendLog(QStringLiteral("执行 adb connect：%1").arg(address));
    m_adb.execute(QString(), QStringList() << QStringLiteral("connect") << address);
}

void ScreenCastController::stopMirror()
{
    if (m_activeSerial.isEmpty()) {
        setStatusText(QStringLiteral("当前没有正在投屏的设备。"));
        return;
    }

    appendLog(QStringLiteral("停止投屏，设备：%1").arg(m_activeSerial));
    qsc::IDeviceManage::getInstance().disconnectDevice(m_activeSerial);
}

void ScreenCastController::appendUiLog(const QString &message)
{
    appendLog(message);
    if (message.contains(QStringLiteral("INJECT_EVENTS"))
        || message.contains(QStringLiteral("USB debugging (Security Settings)"))) {
        const QString hint = QStringLiteral("设备拒绝触控注入：请开启 USB debugging (Security Settings) 后重启手机。");
        if (m_statusText != hint) {
            setStatusText(hint);
            appendLog(QStringLiteral("触控控制被 Android 系统拒绝：缺少 INJECT_EVENTS 权限。请在开发者选项中开启 USB debugging (Security Settings)，然后重启手机并重新连接。"));
        }
    }
}

void ScreenCastController::setPortraitOrientation()
{
    setCaptureOrientation(0, QStringLiteral("竖屏"));
}

void ScreenCastController::setLandscapeOrientation()
{
    setCaptureOrientation(270, QStringLiteral("横屏（逆时针 90 度）"));
}

void ScreenCastController::handleAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result)
{
    if (result == qsc::AdbProcess::AER_SUCCESS_START) {
        return;
    }

    const PendingAdbCommand command = m_pendingCommand;
    m_pendingCommand = PendingAdbCommand::None;

    if (result == qsc::AdbProcess::AER_ERROR_MISSING_BINARY) {
        setStatusText(QStringLiteral("ADB 文件不存在，请检查构建输出目录。"));
        appendLog(QStringLiteral("ADB 启动失败：找不到 adb 可执行文件。"));
        return;
    }

    if (result == qsc::AdbProcess::AER_ERROR_START || result == qsc::AdbProcess::AER_ERROR_EXEC) {
        setStatusText(QStringLiteral("ADB 命令执行失败。"));
        appendLog(QStringLiteral("ADB 命令失败：%1").arg(m_adb.getErrorOut().trimmed()));
        return;
    }

    switch (command) {
    case PendingAdbCommand::RefreshDevices: {
        setDevices(m_adb.getDevicesSerialFromStdOut());
        setStatusText(QStringLiteral("设备列表已刷新。"));
        appendLog(QStringLiteral("发现设备数量：%1").arg(m_devices.size()));
        break;
    }
    case PendingAdbCommand::GetWifiIp: {
        const QString ip = m_adb.getDeviceIPFromStdOut().trimmed();
        if (ip.isEmpty()) {
            setStatusText(QStringLiteral("未读取到 WiFi IP，请确认设备已连接无线网络。"));
            appendLog(QStringLiteral("读取 WiFi IP 结果为空。"));
        } else {
            setWifiIp(ip);
            setStatusText(QStringLiteral("已读取 WiFi IP。"));
            appendLog(QStringLiteral("设备 WiFi IP：%1").arg(ip));
        }
        break;
    }
    case PendingAdbCommand::StartAdbd:
        setStatusText(QStringLiteral("设备无线调试端口已开启。"));
        appendLog(QStringLiteral("adb tcpip 执行完成。"));
        break;
    case PendingAdbCommand::ConnectWifi: {
        const QString port = m_wifiPort.trimmed().isEmpty() ? QStringLiteral("5555") : m_wifiPort.trimmed();
        const QString serial = QStringLiteral("%1:%2").arg(m_wifiIp.trimmed(), port);
        setSelectedSerial(serial);
        appendLog(QStringLiteral("WiFi ADB 已连接，准备启动投屏：%1").arg(serial));
        startMirror(serial);
        break;
    }
    case PendingAdbCommand::None:
        break;
    }
}

void ScreenCastController::handleDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size)
{
    if (!success) {
        setStatusText(QStringLiteral("投屏启动失败。"));
        appendLog(QStringLiteral("设备投屏启动失败：%1").arg(serial));
        return;
    }

    m_activeSerial = serial;
    emit activeSerialChanged();
    setStatusText(QStringLiteral("投屏已连接。"));
    appendLog(QStringLiteral("设备已连接：%1，名称：%2，画面尺寸：%3x%4")
                  .arg(serial, deviceName)
                  .arg(size.width())
                  .arg(size.height()));
}

void ScreenCastController::handleDeviceDisconnected(const QString &serial)
{
    appendLog(QStringLiteral("设备已断开：%1").arg(serial));
    if (m_activeSerial == serial) {
        m_activeSerial.clear();
        emit activeSerialChanged();
        setStatusText(QStringLiteral("投屏已断开。"));
    }
}

void ScreenCastController::startMirror(const QString &serial)
{
    const QString serverPath = applicationFilePath(QStringLiteral("scrcpy-server"));
    if (!QFileInfo::exists(serverPath)) {
        setStatusText(QStringLiteral("scrcpy-server 文件不存在，请先完成构建。"));
        appendLog(QStringLiteral("投屏启动失败：缺少 server 文件，路径：%1").arg(serverPath));
        return;
    }

    if (!m_activeSerial.isEmpty() && m_activeSerial != serial) {
        qsc::IDeviceManage::getInstance().disconnectDevice(m_activeSerial);
    }

    appendLog(QStringLiteral("启动投屏，设备：%1，分辨率：%2，码率：%3 Mbps")
                  .arg(serial)
                  .arg(m_maxSize == 0 ? QStringLiteral("原始") : QString::number(m_maxSize))
                  .arg(m_bitRate / 1000000));
    setStatusText(QStringLiteral("正在启动投屏..."));
    qsc::IDeviceManage::getInstance().connectDevice(buildDeviceParams(serial));
}

void ScreenCastController::restartMirrorForOrientation(QString serial, const QString &label)
{
    restartMirrorForSettings(serial, QStringLiteral("方向：%1").arg(label));
}

void ScreenCastController::restartMirrorForSettings(QString serial, const QString &reason)
{
    if (serial.trimmed().isEmpty()) {
        return;
    }

    appendLog(QStringLiteral("投屏采集参数变更需要重启，设备：%1，原因：%2").arg(serial, reason));
    qsc::IDeviceManage::getInstance().disconnectDevice(serial);
    startMirror(serial);
}

void ScreenCastController::setCaptureOrientation(int orientation, const QString &label)
{
    if (m_captureOrientation == orientation) {
        appendLog(QStringLiteral("投屏方向已是%1，无需切换。").arg(label));
        return;
    }

    m_captureOrientation = orientation;
    emit captureOrientationChanged();
    appendLog(QStringLiteral("投屏方向切换为%1。").arg(label));

    if (!m_activeSerial.isEmpty()) {
        restartMirrorForOrientation(m_activeSerial, label);
    }
}

qsc::DeviceParams ScreenCastController::buildDeviceParams(const QString &serial) const
{
    qsc::DeviceParams params;
    params.serial = serial;
    params.serverLocalPath = applicationFilePath(QStringLiteral("scrcpy-server"));
    params.maxSize = static_cast<quint16>(m_maxSize);
    params.bitRate = static_cast<quint32>(m_bitRate);
    params.maxFps = 60;
    params.useReverse = true;
    params.display = true;
    params.renderExpiredFrames = false;
    params.closeScreen = false;
    params.stayAwake = true;
    params.captureOrientationLock = 1;
    params.captureOrientation = m_captureOrientation;
    params.logLevel = QStringLiteral("verbose");
    params.scid = QRandomGenerator::global()->bounded(1, 10000) & 0x7FFFFFFF;
    return params;
}

QString ScreenCastController::applicationFilePath(const QString &fileName) const
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(fileName);
}

bool ScreenCastController::adbBusy()
{
    if (!m_adb.isRuning()) {
        return false;
    }

    setStatusText(QStringLiteral("请等待当前 ADB 命令结束。"));
    appendLog(QStringLiteral("ADB 忙碌，忽略新的操作请求。"));
    return true;
}

void ScreenCastController::setStatusText(const QString &statusText)
{
    if (m_statusText == statusText) {
        return;
    }

    m_statusText = statusText;
    emit statusTextChanged();
}

void ScreenCastController::appendLog(const QString &message)
{
    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy/M/d H:mm:ss"));
    m_logs.append(QStringLiteral("%1  %2").arg(timestamp, message));
    while (m_logs.size() > 120) {
        m_logs.removeFirst();
    }
    emit logTextChanged();
}

void ScreenCastController::setDevices(const QStringList &devices)
{
    if (m_devices == devices) {
        return;
    }

    m_devices = devices;
    emit devicesChanged();

    if (!m_devices.contains(m_selectedSerial)) {
        setSelectedSerial(m_devices.isEmpty() ? QString() : m_devices.first());
    }
}

bool ScreenCastController::isWifiSerial(const QString &serial)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\b(?:(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\.){3}(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?):\d{1,5}\b)"));
    return pattern.match(serial).hasMatch();
}
