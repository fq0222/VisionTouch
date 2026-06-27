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
/**
 * @brief 当前接收 QtScrcpyCore 日志转发的控制器。
 *
 * 使用 QPointer 是为了在 QML 页面销毁后自动变空，避免全局消息处理器访问悬空对象。
 */
QPointer<ScreenCastController> g_screenCastMessageController;
/**
 * @brief 安装自定义消息处理器前的 Qt 原始消息处理器。
 */
QtMessageHandler g_previousMessageHandler = nullptr;
/**
 * @brief 标记全局 Qt 消息处理器是否已经安装。
 */
bool g_messageHandlerInstalled = false;

/**
 * @brief 捕获 QtScrcpyCore 的关键控制通道日志并转发到 QML 运行日志。
 * @param type Qt 消息级别。
 * @param context Qt 消息上下文。
 * @param message Qt 日志正文。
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

/**
 * @brief 创建投屏控制器并连接 ADB 与 QtScrcpyCore 回调。
 * @param parent Qt 对象树父对象。
 *
 * 构造函数会设置平台相关 ADB 路径、安装一次全局日志转发器，并初始化界面状态。
 */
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

/**
 * @brief 销毁投屏控制器并恢复全局日志处理器。
 *
 * 销毁时主动断开所有 QtScrcpyCore 设备，避免后台线程继续向已销毁页面发送帧或设备状态。
 */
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

/**
 * @brief 获取最近一次 ADB 刷新得到的设备列表。
 * @return 设备序列号列表。
 */
QStringList ScreenCastController::devices() const
{
    return m_devices;
}

QStringList ScreenCastController::connectedSerials() const
{
    return m_connectedSerials;
}

/**
 * @brief 获取当前选中的设备序列号。
 * @return USB 序列号、WiFi ADB 地址或空字符串。
 */
QString ScreenCastController::selectedSerial() const
{
    return m_selectedSerial;
}

/**
 * @brief 设置当前选中设备。
 * @param serial 设备序列号。
 */
void ScreenCastController::setSelectedSerial(const QString &serial)
{
    if (m_selectedSerial == serial) {
        return;
    }

    m_selectedSerial = serial;
    emit selectedSerialChanged();
}

/**
 * @brief 获取当前正在投屏的设备序列号。
 * @return 活动设备序列号；无活动投屏时为空。
 */
QString ScreenCastController::activeSerial() const
{
    return m_activeSerial;
}

/**
 * @brief 获取当前 scrcpy 采集长边上限。
 * @return 0 表示原始分辨率，否则为长边像素上限。
 */
int ScreenCastController::maxSize() const
{
    return m_maxSize;
}

/**
 * @brief 设置 scrcpy 采集长边上限。
 * @param maxSize 0 表示原始分辨率；正数表示长边像素上限。
 *
 * 该参数属于 scrcpy server 启动参数；如果当前已经投屏，会重启连接使参数生效。
 */
void ScreenCastController::setMaxSize(int maxSize)
{
    if (m_maxSize == maxSize) {
        return;
    }

    m_maxSize = maxSize;
    emit maxSizeChanged();
    appendLog(QStringLiteral("投屏分辨率已切换：%1").arg(maxSize == 0 ? QStringLiteral("原始") : QString::number(maxSize)));

    const QString targetSerial =
        m_connectedSerials.contains(m_selectedSerial) ? m_selectedSerial : m_activeSerial;
    if (!targetSerial.isEmpty()) {
        restartMirrorForSettings(targetSerial, QStringLiteral("分辨率"));
    }
}

/**
 * @brief 获取当前视频码率。
 * @return bit/s 为单位的视频码率。
 */
int ScreenCastController::bitRate() const
{
    return m_bitRate;
}

/**
 * @brief 设置当前视频码率。
 * @param bitRate bit/s 为单位的视频码率。
 *
 * 非正数会被忽略。该参数属于 scrcpy server 启动参数，活动投屏会被重启。
 */
void ScreenCastController::setBitRate(int bitRate)
{
    if (bitRate <= 0 || m_bitRate == bitRate) {
        return;
    }

    m_bitRate = bitRate;
    emit bitRateChanged();
    appendLog(QStringLiteral("投屏码率已切换：%1 Mbps").arg(m_bitRate / 1000000));

    const QString targetSerial =
        m_connectedSerials.contains(m_selectedSerial) ? m_selectedSerial : m_activeSerial;
    if (!targetSerial.isEmpty()) {
        restartMirrorForSettings(targetSerial, QStringLiteral("码率"));
    }
}

/**
 * @brief 获取当前采集方向。
 * @return scrcpy capture_orientation 使用的角度值。
 */
int ScreenCastController::captureOrientation() const
{
    return m_captureOrientation;
}

/**
 * @brief 获取 WiFi ADB 目标 IP。
 * @return IP 字符串，可能为空。
 */
QString ScreenCastController::wifiIp() const
{
    return m_wifiIp;
}

/**
 * @brief 设置 WiFi ADB 目标 IP。
 * @param wifiIp IP 字符串，保存前会裁剪首尾空白。
 */
void ScreenCastController::setWifiIp(const QString &wifiIp)
{
    if (m_wifiIp == wifiIp) {
        return;
    }

    m_wifiIp = wifiIp.trimmed();
    emit wifiIpChanged();
}

/**
 * @brief 获取 WiFi ADB 目标端口。
 * @return 端口字符串。
 */
QString ScreenCastController::wifiPort() const
{
    return m_wifiPort;
}

/**
 * @brief 设置 WiFi ADB 目标端口。
 * @param wifiPort 端口字符串，保存前会裁剪首尾空白。
 */
void ScreenCastController::setWifiPort(const QString &wifiPort)
{
    if (m_wifiPort == wifiPort) {
        return;
    }

    m_wifiPort = wifiPort.trimmed();
    emit wifiPortChanged();
}

/**
 * @brief 获取界面短状态文本。
 * @return 当前状态文本。
 */
QString ScreenCastController::statusText() const
{
    return m_statusText;
}

/**
 * @brief 获取换行拼接后的运行日志。
 * @return 最近日志行文本。
 */
QString ScreenCastController::logText() const
{
    return m_logs.join(QLatin1Char('\n'));
}

/**
 * @brief 获取运行日志行列表。
 * @return 最近日志行列表。
 */
QStringList ScreenCastController::logLines() const
{
    return m_logs;
}

/**
 * @brief 执行 adb devices 并刷新设备列表。
 *
 * 如果 ADB 进程正在执行其他命令，本次刷新会被拒绝并写入日志。
 */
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

/**
 * @brief 使用 USB 设备启动投屏。
 *
 * 优先使用界面选中设备；没有选中时自动选择第一个非 WiFi 地址的 USB 设备。
 */
void ScreenCastController::connectUsb()
{
    const QString serial = selectedUsbSerialForAdb(QStringLiteral("USB 连接"));
    if (serial.isEmpty()) {
        return;
    }

    setSelectedSerial(serial);
    startMirror(serial);
}

/**
 * @brief 从当前 USB 设备读取 wlan0 IP。
 *
 * 该函数依赖 USB 连接和设备存在 wlan0 网络接口；解析失败时会提示用户确认网络。
 */
void ScreenCastController::getWifiIp()
{
    if (adbBusy()) {
        return;
    }

    const QString serial = selectedUsbSerialForAdb(QStringLiteral("获取 WiFi IP"));
    if (serial.isEmpty()) {
        return;
    }

    setSelectedSerial(serial);
    m_pendingCommand = PendingAdbCommand::GetWifiIp;
    setStatusText(QStringLiteral("正在读取设备 WiFi IP..."));
    appendLog(QStringLiteral("读取设备 WiFi IP，设备：%1").arg(serial));
    m_adb.execute(serial, QStringList() << QStringLiteral("shell") << QStringLiteral("ifconfig") << QStringLiteral("wlan0"));
}

/**
 * @brief 在当前 USB 设备上执行 adb tcpip。
 *
 * 端口为空时使用 5555。执行完成后仍需要 connectWifi() 建立 WiFi ADB 连接。
 */
void ScreenCastController::startAdbd()
{
    if (adbBusy()) {
        return;
    }

    const QString serial = selectedUsbSerialForAdb(QStringLiteral("开启 adbd"));
    if (serial.isEmpty()) {
        return;
    }

    setSelectedSerial(serial);
    const QString port = m_wifiPort.trimmed().isEmpty() ? QStringLiteral("5555") : m_wifiPort.trimmed();
    m_pendingCommand = PendingAdbCommand::StartAdbd;
    setStatusText(QStringLiteral("正在开启设备无线调试端口..."));
    appendLog(QStringLiteral("执行 adb tcpip，设备：%1，端口：%2").arg(serial, port));
    m_adb.execute(serial, QStringList() << QStringLiteral("tcpip") << port);
}

/**
 * @brief 通过 WiFi ADB 地址连接设备并启动投屏。
 *
 * IP 为空时不会执行 ADB 命令。连接命令成功后会把 IP:port 作为选中设备并启动投屏。
 */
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

/**
 * @brief 停止当前活动投屏。
 *
 * 没有活动设备时只更新界面状态；有活动设备时交由 QtScrcpyCore 断开。
 */
void ScreenCastController::stopMirror()
{
    const QString targetSerial =
        m_connectedSerials.contains(m_selectedSerial) ? m_selectedSerial : m_activeSerial;
    if (targetSerial.isEmpty()) {
        setStatusText(QStringLiteral("当前没有正在投屏的设备。"));
        return;
    }

    appendLog(QStringLiteral("停止投屏，设备：%1").arg(targetSerial));
    qsc::IDeviceManage::getInstance().disconnectDevice(targetSerial);
}

/**
 * @brief 追加 UI 或 QtScrcpyCore 转发来的日志。
 * @param message 日志正文。
 *
 * 该函数会识别 Android 触控注入权限缺失的典型日志，并写入更明确的界面提示。
 */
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

/**
 * @brief 切换为竖屏采集。
 */
void ScreenCastController::setPortraitOrientation()
{
    setCaptureOrientation(0, QStringLiteral("竖屏"));
}

/**
 * @brief 切换为横屏采集。
 */
void ScreenCastController::setLandscapeOrientation()
{
    setCaptureOrientation(270, QStringLiteral("横屏（逆时针 90 度）"));
}

/**
 * @brief 处理 ADB 子进程执行结果。
 * @param result ADB 进程启动或执行结果。
 *
 * 该函数根据 m_pendingCommand 解析 stdout：设备刷新解析序列号，WiFi IP 解析 wlan0，
 * connect 成功后会继续启动投屏。错误路径会同时更新界面状态和运行日志。
 */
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
        const QString output = m_adb.getStdOut().trimmed();
        const QString errorOutput = m_adb.getErrorOut().trimmed();
        const QString connectText = output.isEmpty() ? errorOutput : output;
        const bool connected = output.contains(QStringLiteral("connected to"), Qt::CaseInsensitive)
            || output.contains(QStringLiteral("already connected to"), Qt::CaseInsensitive);
        if (!connected) {
            setStatusText(QStringLiteral("WiFi ADB 连接失败。"));
            appendLog(QStringLiteral("WiFi ADB 连接失败：%1").arg(connectText.isEmpty() ? QStringLiteral("ADB 未返回连接结果。") : connectText));
            break;
        }

        setSelectedSerial(serial);
        appendLog(QStringLiteral("WiFi ADB 已连接，准备启动投屏：%1").arg(serial));
        startMirror(serial);
        break;
    }
    case PendingAdbCommand::None:
        break;
    }
}

/**
 * @brief 处理 QtScrcpyCore 设备连接回调。
 * @param success 是否连接成功。
 * @param serial 设备序列号。
 * @param deviceName QtScrcpyCore 返回的设备名称。
 * @param size 设备画面尺寸。
 *
 * 只有 success 为 true 时才会把设备标记为 activeSerial，失败只记录状态和日志。
 */
void ScreenCastController::handleDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size)
{
    if (!success) {
        setStatusText(QStringLiteral("投屏启动失败。"));
        appendLog(QStringLiteral("设备投屏启动失败：%1").arg(serial));
        return;
    }

    m_activeSerial = serial;
    emit activeSerialChanged();
    if (!m_connectedSerials.contains(serial)) {
        m_connectedSerials.append(serial);
        emit connectedSerialsChanged();
    }
    setStatusText(QStringLiteral("投屏已连接。"));
    appendLog(QStringLiteral("设备已连接：%1，名称：%2，画面尺寸：%3x%4")
                  .arg(serial, deviceName)
                  .arg(size.width())
                  .arg(size.height()));
}

/**
 * @brief 处理 QtScrcpyCore 设备断开回调。
 * @param serial 已断开设备序列号。
 *
 * 如果断开的正是当前活动设备，会清空 activeSerial 并更新界面状态。
 */
void ScreenCastController::handleDeviceDisconnected(const QString &serial)
{
    appendLog(QStringLiteral("设备已断开：%1").arg(serial));
    if (m_connectedSerials.removeAll(serial) > 0) {
        emit connectedSerialsChanged();
    }
    if (m_activeSerial == serial) {
        m_activeSerial.clear();
        emit activeSerialChanged();
        setStatusText(QStringLiteral("投屏已断开。"));
    }
}

/**
 * @brief 启动指定设备的 scrcpy 投屏。
 * @param serial USB 序列号或 WiFi ADB 地址。
 *
 * 该函数会检查 scrcpy-server 是否存在，并使用当前分辨率、码率和方向构建设备参数。
 * 已连接的其他设备会继续采集帧；activeSerial 只决定当前页面显示哪一路。
 */
void ScreenCastController::startMirror(const QString &serial)
{
    const QString serverPath = applicationFilePath(QStringLiteral("scrcpy-server"));
    if (!QFileInfo::exists(serverPath)) {
        setStatusText(QStringLiteral("scrcpy-server 文件不存在，请先完成构建。"));
        appendLog(QStringLiteral("投屏启动失败：缺少 server 文件，路径：%1").arg(serverPath));
        return;
    }

    appendLog(QStringLiteral("启动投屏，设备：%1，分辨率：%2，码率：%3 Mbps")
                  .arg(serial)
                  .arg(m_maxSize == 0 ? QStringLiteral("原始") : QString::number(m_maxSize))
                  .arg(m_bitRate / 1000000));
    setStatusText(QStringLiteral("正在启动投屏..."));
    qsc::IDeviceManage::getInstance().connectDevice(buildDeviceParams(serial));
}

/**
 * @brief 因采集方向变化重启投屏。
 * @param serial 当前活动设备序列号。
 * @param label 方向中文名称。
 */
void ScreenCastController::restartMirrorForOrientation(QString serial, const QString &label)
{
    restartMirrorForSettings(serial, QStringLiteral("方向：%1").arg(label));
}

/**
 * @brief 因 scrcpy server 启动参数变化重启投屏。
 * @param serial 当前活动设备序列号。
 * @param reason 参数变化原因，用于运行日志。
 *
 * 分辨率、码率和方向都只能在启动 server 时传入；运行中修改必须断开并重新连接。
 */
void ScreenCastController::restartMirrorForSettings(QString serial, const QString &reason)
{
    if (serial.trimmed().isEmpty()) {
        return;
    }

    appendLog(QStringLiteral("投屏采集参数变更需要重启，设备：%1，原因：%2").arg(serial, reason));
    qsc::IDeviceManage::getInstance().disconnectDevice(serial);
    startMirror(serial);
}

/**
 * @brief 设置采集方向并按需重启当前投屏。
 * @param orientation scrcpy capture_orientation 参数。
 * @param label 中文方向名称。
 */
void ScreenCastController::setCaptureOrientation(int orientation, const QString &label)
{
    if (m_captureOrientation == orientation) {
        appendLog(QStringLiteral("投屏方向已是%1，无需切换。").arg(label));
        return;
    }

    m_captureOrientation = orientation;
    emit captureOrientationChanged();
    appendLog(QStringLiteral("投屏方向切换为%1。").arg(label));

    const QString targetSerial =
        m_connectedSerials.contains(m_selectedSerial) ? m_selectedSerial : m_activeSerial;
    if (!targetSerial.isEmpty()) {
        restartMirrorForOrientation(targetSerial, label);
    }
}

/**
 * @brief 构建 QtScrcpyCore 连接设备所需参数。
 * @param serial 目标设备序列号。
 * @return 填充当前投屏参数的 DeviceParams。
 *
 * 此处集中维护 scrcpy server 路径、视频分辨率、码率、帧率和方向参数，避免 QML
 * 或其他调用点直接依赖上游 QtScrcpyCore 的结构体细节。
 */
qsc::DeviceParams ScreenCastController::buildDeviceParams(const QString &serial) const
{
    qsc::DeviceParams params;
    params.serial = serial;
    params.serverLocalPath = applicationFilePath(QStringLiteral("scrcpy-server"));
    params.maxSize = static_cast<quint16>(m_maxSize);
    params.bitRate = static_cast<quint32>(m_bitRate);
    params.maxFps = 60;
    params.useReverse = !isWifiSerial(serial);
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

/**
 * @brief 解析构建输出目录下的附属文件路径。
 * @param fileName 文件名。
 * @return 位于应用程序目录下的绝对路径。
 */
QString ScreenCastController::applicationFilePath(const QString &fileName) const
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(fileName);
}

/**
 * @brief 检查当前 ADB 子进程是否忙碌。
 * @return true 表示已有命令在执行，新命令应被忽略。
 *
 * 忙碌时会写入状态和日志，防止用户连续点击导致 pending command 状态被覆盖。
 */
bool ScreenCastController::adbBusy()
{
    if (!m_adb.isRuning()) {
        return false;
    }

    setStatusText(QStringLiteral("请等待当前 ADB 命令结束。"));
    appendLog(QStringLiteral("ADB 忙碌，忽略新的操作请求。"));
    return true;
}

/**
 * @brief 更新界面短状态。
 * @param statusText 新状态文本。
 */
void ScreenCastController::setStatusText(const QString &statusText)
{
    if (m_statusText == statusText) {
        return;
    }

    m_statusText = statusText;
    emit statusTextChanged();
}

/**
 * @brief 追加一行运行日志。
 * @param message 日志正文。
 *
 * 日志会自动附加本地时间戳并限制最多 120 行，避免长时间投屏导致 QML 文本无限增长。
 */
void ScreenCastController::appendLog(const QString &message)
{
    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy/M/d H:mm:ss"));
    m_logs.append(QStringLiteral("%1  %2").arg(timestamp, message));
    while (m_logs.size() > 120) {
        m_logs.removeFirst();
    }
    emit logTextChanged();
}

/**
 * @brief 更新设备列表并修正当前选中设备。
 * @param devices 新设备序列号列表。
 *
 * 如果当前选中设备已经不在新列表里，会自动选择列表首项或清空选择。
 */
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

/**
 * @brief 为 USB 前置 ADB 命令选择 USB 设备。
 * @param actionLabel 操作名称，用于日志和界面状态。
 * @return 可用于 adb -s 的 USB 序列号；没有可用 USB 设备时为空。
 *
 * 多手机配置会保存 USB 序列号和 WiFi ADB 地址。获取 IP、adb tcpip 和 USB 连接
 * 必须使用 USB 序列号，如果当前选中的是 IP:port，会记录原因并从设备列表中回退查找。
 */
QString ScreenCastController::selectedUsbSerialForAdb(const QString &actionLabel)
{
    QString serial = m_selectedSerial.trimmed();
    const bool selectedWifiSerial = isWifiSerial(serial);
    if (selectedWifiSerial) {
        appendLog(QStringLiteral("%1忽略当前 WiFi ADB 地址：%2。").arg(actionLabel, serial));
        serial.clear();
    }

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
        appendLog(selectedWifiSerial
                      ? QStringLiteral("%1失败：当前选择为 WiFi ADB 地址，设备列表中没有可用 USB 设备。").arg(actionLabel)
                      : QStringLiteral("%1失败：设备列表中没有可用 USB 设备。").arg(actionLabel));
        return QString();
    }

    return serial;
}

/**
 * @brief 判断设备序列号是否为 WiFi ADB 地址。
 * @param serial 待判断序列号。
 * @return true 表示形如 IPv4:port。
 */
bool ScreenCastController::isWifiSerial(const QString &serial)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\b(?:(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\.){3}(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?):\d{1,5}\b)"));
    return pattern.match(serial).hasMatch();
}
