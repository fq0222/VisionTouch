#pragma once

#include <QObject>
#include <QStringList>

#include "QtScrcpyCore.h"
#include "adbprocess.h"
#include "../script/frame/multideviceframecollector.h"

/**
 * @brief QML 投屏控制门面。
 *
 * 该类把 QtScrcpyCore 的 ADB、设备连接和投屏生命周期封装成 QML 可调用接口。
 * QML 页面只关心设备列表、分辨率、USB/WiFi 连接入口和状态日志；实际 ADB 命令、
 * scrcpy-server 路径和设备断开清理都集中在这里，避免页面层直接依赖上游实现细节。
 */
class ScreenCastController : public QObject
{
    Q_OBJECT
    /**
     * @property devices
     * @brief 当前 ADB 可见设备序列号列表。
     *
     * 列表由 refreshDevices() 触发 ADB 查询后更新，可能同时包含 USB 序列号和
     * WiFi ADB 地址。页面层只应展示和选择，不应自行解析 ADB 输出。
     */
    Q_PROPERTY(QStringList devices READ devices NOTIFY devicesChanged)
    /**
     * @property connectedSerials
     * @brief 当前保持 QtScrcpy 视频连接的全部设备序列号。
     *
     * 与 activeSerial 不同，该列表包含后台持续供脚本识别取帧的所有手机。
     */
    Q_PROPERTY(QStringList connectedSerials READ connectedSerials NOTIFY connectedSerialsChanged)
    /**
     * @property selectedSerial
     * @brief 当前界面选中的设备序列号。
     *
     * 该值不代表设备已经投屏成功，只表示后续 USB/WiFi 操作的目标设备。
     */
    Q_PROPERTY(QString selectedSerial READ selectedSerial WRITE setSelectedSerial NOTIFY selectedSerialChanged)
    /**
     * @property activeSerial
     * @brief 当前正在投屏的设备序列号。
     *
     * 仅在 QtScrcpyCore 回调确认连接成功后更新；为空表示当前没有活动投屏。
     */
    Q_PROPERTY(QString activeSerial READ activeSerial NOTIFY activeSerialChanged)
    /**
     * @property maxSize
     * @brief scrcpy 采集长边上限。
     *
     * 0 表示使用设备原始分辨率，其余值会作为 scrcpy server 的 max_size 参数。
     * 运行中修改会重启当前投屏，使新启动参数立即生效。
     */
    Q_PROPERTY(int maxSize READ maxSize WRITE setMaxSize NOTIFY maxSizeChanged)
    /**
     * @property bitRate
     * @brief scrcpy 视频码率，单位为 bit/s。
     *
     * 该值直接传给 QtScrcpyCore 的 DeviceParams::bitRate。运行中修改需要重启
     * scrcpy server，否则旧视频流仍会沿用旧码率。
     */
    Q_PROPERTY(int bitRate READ bitRate WRITE setBitRate NOTIFY bitRateChanged)
    /**
     * @property captureOrientation
     * @brief scrcpy 采集方向。
     *
     * 当前使用 0 表示竖屏采集，270 表示横屏逆时针 90 度采集。
     */
    Q_PROPERTY(int captureOrientation READ captureOrientation NOTIFY captureOrientationChanged)
    /**
     * @property wifiIp
     * @brief WiFi ADB 连接目标 IP。
     *
     * 可以由 getWifiIp() 从 USB 设备读取，也可以由用户手动输入。
     */
    Q_PROPERTY(QString wifiIp READ wifiIp WRITE setWifiIp NOTIFY wifiIpChanged)
    /**
     * @property wifiPort
     * @brief WiFi ADB 连接端口。
     *
     * 为空时业务逻辑会回退到 Android ADB 常用端口 5555。
     */
    Q_PROPERTY(QString wifiPort READ wifiPort WRITE setWifiPort NOTIFY wifiPortChanged)
    /**
     * @property statusText
     * @brief 面向界面的短状态文本。
     *
     * 该属性用于提示当前主流程状态；完整诊断信息应写入运行日志。
     */
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    /**
     * @property logText
     * @brief 运行日志的换行拼接文本。
     *
     * QML 文本控件使用该属性一次性渲染最近日志。
     */
    Q_PROPERTY(QString logText READ logText NOTIFY logTextChanged)
    /**
     * @property logLines
     * @brief 运行日志行列表。
     *
     * 预留给后续需要逐行模型展示或过滤日志的界面。
     */
    Q_PROPERTY(QStringList logLines READ logLines NOTIFY logTextChanged)

public:
    /**
     * @brief 创建投屏控制器并初始化 ADB/QtScrcpyCore 信号桥接。
     * @param parent Qt 对象树父对象。
     *
     * 构造时会安装一次全局 Qt 消息处理器，用于把上游 QtScrcpyCore 关键日志转发到
     * QML 运行日志。调用方需要保证控制器生命周期覆盖页面投屏操作周期。
     */
    explicit ScreenCastController(QObject *parent = nullptr);
    /**
     * @brief 销毁控制器并断开所有投屏设备。
     *
     * 析构会恢复之前的 Qt 消息处理器，避免页面关闭后继续访问已销毁控制器。
     */
    ~ScreenCastController() override;

    /**
     * @brief 获取最近一次刷新得到的设备列表。
     * @return 设备序列号列表。
     */
    QStringList devices() const;
    QStringList connectedSerials() const;
    /**
     * @brief 获取当前选中设备序列号。
     * @return 当前选中设备，可能为空。
     */
    QString selectedSerial() const;
    /**
     * @brief 设置当前选中设备序列号。
     * @param serial USB 序列号或 WiFi ADB 地址。
     */
    void setSelectedSerial(const QString &serial);

    /**
     * @brief 获取当前活动投屏设备序列号。
     * @return 已连接投屏设备序列号；无活动投屏时为空。
     */
    QString activeSerial() const;

    /**
     * @brief 获取当前 scrcpy 采集长边上限。
     * @return 0 表示原始分辨率，否则为长边像素上限。
     */
    int maxSize() const;
    /**
     * @brief 设置 scrcpy 采集长边上限。
     * @param maxSize 0 表示原始分辨率；正数表示传给 scrcpy 的 max_size。
     *
     * 如果已有活动投屏，会自动重启以应用新的 server 启动参数。
     */
    void setMaxSize(int maxSize);

    /**
     * @brief 获取当前 scrcpy 视频码率。
     * @return bit/s 为单位的视频码率。
     */
    int bitRate() const;
    /**
     * @brief 设置当前 scrcpy 视频码率。
     * @param bitRate bit/s 为单位的正整数码率。
     *
     * 非正数会被忽略。运行中修改会重启当前投屏以应用新码率。
     */
    void setBitRate(int bitRate);

    /**
     * @brief 当前 scrcpy 采集方向。
     * @return 0 表示竖屏采集，270 表示横屏逆时针 90 度采集。
     */
    int captureOrientation() const;

    /**
     * @brief 获取 WiFi ADB 目标 IP。
     * @return 当前输入或读取到的设备 IP。
     */
    QString wifiIp() const;
    /**
     * @brief 设置 WiFi ADB 目标 IP。
     * @param wifiIp 用户输入或 ADB 解析得到的 IP，保存前会裁剪首尾空白。
     */
    void setWifiIp(const QString &wifiIp);

    /**
     * @brief 获取 WiFi ADB 目标端口。
     * @return 端口字符串，默认 5555。
     */
    QString wifiPort() const;
    /**
     * @brief 设置 WiFi ADB 目标端口。
     * @param wifiPort 用户输入端口，保存前会裁剪首尾空白。
     */
    void setWifiPort(const QString &wifiPort);

    /**
     * @brief 获取当前界面短状态。
     * @return 用于 UI 展示的一行状态文本。
     */
    QString statusText() const;
    /**
     * @brief 获取拼接后的运行日志文本。
     * @return 最近日志行按换行符拼接后的字符串。
     */
    QString logText() const;
    /**
     * @brief 获取运行日志行列表。
     * @return 最近日志行列表。
     */
    QStringList logLines() const;

    /**
     * @brief 刷新 ADB 设备列表。
     *
     * 若 ADB 当前正忙，该请求会被忽略并记录日志。成功后更新 devices 和 selectedSerial。
     */
    Q_INVOKABLE void refreshDevices();
    /**
     * @brief 使用当前选中 USB 设备启动投屏。
     *
     * 如果当前未选择设备，会从设备列表中挑选第一个非 WiFi 地址的 USB 设备。
     */
    Q_INVOKABLE void connectUsb();
    /**
     * @brief 读取当前 USB 设备的 WiFi IP。
     *
     * 依赖设备已通过 USB 连接，并通过 ifconfig wlan0 解析 IP。
     */
    Q_INVOKABLE void getWifiIp();
    /**
     * @brief 在当前 USB 设备上开启 ADB TCP 端口。
     *
     * 该操作会执行 adb tcpip，通常需要随后调用 connectWifi() 连接设备地址。
     */
    Q_INVOKABLE void startAdbd();
    /**
     * @brief 通过 WiFi ADB 地址连接设备并启动投屏。
     *
     * IP 为空时不会执行 ADB 命令，并会写入状态提示和运行日志。
     */
    Q_INVOKABLE void connectWifi();
    /**
     * @brief 停止当前活动投屏。
     *
     * 当前没有活动设备时只更新状态，不调用 QtScrcpyCore。
     */
    Q_INVOKABLE void stopMirror();
    /**
     * @brief 追加来自 QML 或 QtScrcpyCore 的运行日志。
     * @param message 外部传入的日志内容。
     *
     * 该入口会额外识别 Android 权限拒绝触控注入的关键字，并给出用户可见提示。
     */
    Q_INVOKABLE void appendUiLog(const QString &message);

    /**
     * @brief 切换为竖屏投屏采集。
     *
     * scrcpy 的采集方向属于 server 启动参数，已连接设备会自动断开并重新启动投屏。
     */
    Q_INVOKABLE void setPortraitOrientation();

    /**
     * @brief 切换为横屏投屏采集。
     *
     * scrcpy 的采集方向属于 server 启动参数，已连接设备会自动断开并重新启动投屏。
     */
    Q_INVOKABLE void setLandscapeOrientation();

signals:
    /**
     * @brief 设备列表变化信号。
     */
    void devicesChanged();
    /**
     * @brief 多设备投屏连接集合变化信号。
     */
    void connectedSerialsChanged();
    /**
     * @brief 当前选中设备变化信号。
     */
    void selectedSerialChanged();
    /**
     * @brief 当前活动投屏设备变化信号。
     */
    void activeSerialChanged();
    /**
     * @brief 采集分辨率参数变化信号。
     */
    void maxSizeChanged();
    /**
     * @brief 视频码率参数变化信号。
     */
    void bitRateChanged();
    /**
     * @brief 采集方向参数变化信号。
     */
    void captureOrientationChanged();
    /**
     * @brief WiFi IP 变化信号。
     */
    void wifiIpChanged();
    /**
     * @brief WiFi 端口变化信号。
     */
    void wifiPortChanged();
    /**
     * @brief 界面短状态变化信号。
     */
    void statusTextChanged();
    /**
     * @brief 运行日志变化信号。
     */
    void logTextChanged();

private:
    /**
     * @brief 当前等待回调的 ADB 命令类型。
     *
     * ADB 执行结果统一从 handleAdbResult() 返回，需要该枚举区分 stdout 的解析方式。
     */
    enum class PendingAdbCommand {
        /// @brief 没有等待处理的 ADB 命令。
        None,
        /// @brief 正在刷新设备列表。
        RefreshDevices,
        /// @brief 正在读取 WiFi IP。
        GetWifiIp,
        /// @brief 正在执行 adb tcpip。
        StartAdbd,
        /// @brief 正在执行 adb connect。
        ConnectWifi,
    };

    /**
     * @brief 处理 ADB 命令执行结果。
     * @param result ADB 进程启动或执行结果。
     */
    void handleAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result);
    /**
     * @brief 处理 QtScrcpyCore 设备连接完成回调。
     * @param success 是否连接成功。
     * @param serial 设备序列号。
     * @param deviceName 上游识别到的设备名称。
     * @param size 首帧或设备画面尺寸。
     */
    void handleDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size);
    /**
     * @brief 处理 QtScrcpyCore 设备断开回调。
     * @param serial 已断开设备序列号。
     */
    void handleDeviceDisconnected(const QString &serial);
    /**
     * @brief 按当前采集参数启动指定设备投屏。
     * @param serial USB 序列号或 WiFi ADB 地址。
     *
     * 启动前会检查 scrcpy-server 是否存在，并在必要时断开其他活动设备。
     */
    void startMirror(const QString &serial);
    /**
     * @brief 为方向变更重启当前投屏。
     * @param serial 当前活动设备序列号。
     * @param label 用于日志展示的方向名称。
     */
    void restartMirrorForOrientation(QString serial, const QString &label);
    /**
     * @brief 为 scrcpy 采集参数变更重启当前投屏。
     * @param serial 当前活动设备序列号。
     * @param reason 用于日志展示的参数变更原因。
     *
     * 分辨率、方向等参数属于 scrcpy server 启动参数，运行中修改后必须重启投屏，
     * 否则界面选项已经变化但实际画面仍沿用旧采集配置。
     */
    void restartMirrorForSettings(QString serial, const QString &reason);
    /**
     * @brief 更新采集方向，并在已连接时让新参数立即生效。
     * @param orientation scrcpy 支持的方向角度，当前页面使用 0 和 90。
     * @param label 用于界面日志的中文方向名称。
     */
    void setCaptureOrientation(int orientation, const QString &label);
    /**
     * @brief 构建传给 QtScrcpyCore 的设备启动参数。
     * @param serial 目标设备序列号。
     * @return 填充好路径、分辨率、码率、方向等参数的 DeviceParams。
     */
    qsc::DeviceParams buildDeviceParams(const QString &serial) const;
    /**
     * @brief 获取构建输出目录中的应用附属文件路径。
     * @param fileName 文件名，例如 adb.exe 或 scrcpy-server。
     * @return 绝对路径字符串。
     */
    QString applicationFilePath(const QString &fileName) const;
    /**
     * @brief 判断 ADB 是否正在执行命令。
     * @return true 表示当前命令未结束，新请求应被忽略。
     */
    bool adbBusy();
    /**
     * @brief 更新界面短状态。
     * @param statusText 新状态文本。
     */
    void setStatusText(const QString &statusText);
    /**
     * @brief 追加一行带时间戳的运行日志。
     * @param message 日志正文。
     *
     * 日志最多保留最近 120 行，避免长时间运行后 UI 文本无限增长。
     */
    void appendLog(const QString &message);
    /**
     * @brief 更新设备列表并修正当前选中设备。
     * @param devices 新设备序列号列表。
     */
    void setDevices(const QStringList &devices);
    /**
     * @brief 为必须经 USB 执行的 ADB 操作选择设备序列号。
     * @param actionLabel 操作中文名称，用于状态提示和日志。
     * @return 可用 USB 序列号；没有可用 USB 设备时返回空字符串。
     *
     * 获取 WiFi IP、开启 adbd/tcpip 和 USB 连接都必须走 USB 设备。若当前界面
     * 选中的是 IP:port 形式的 WiFi ADB 地址，本函数会忽略它并回退到设备列表中的
     * 第一个 USB 序列号，避免把无线地址传给 adb -s 执行 USB 前置命令。
     */
    QString selectedUsbSerialForAdb(const QString &actionLabel);
    /**
     * @brief 判断序列号是否为 WiFi ADB 地址。
     * @param serial 待判断的设备序列号。
     * @return true 表示形如 IPv4:port 的 WiFi ADB 地址。
     */
    static bool isWifiSerial(const QString &serial);

    ///< 为所有已连接设备持续写入脚本识别帧，不依赖当前可视投屏项。
    vt::script::MultiDeviceFrameCollector m_frameCollector;
    ///< ADB 子进程封装，负责执行 devices、tcpip、connect 等命令。
    qsc::AdbProcess m_adb;
    ///< 当前等待处理的 ADB 命令类型。
    PendingAdbCommand m_pendingCommand = PendingAdbCommand::None;
    ///< 最近一次刷新得到的设备序列号列表。
    QStringList m_devices;
    ///< 当前保持视频流连接并持续供脚本取帧的设备序列号。
    QStringList m_connectedSerials;
    ///< 当前 UI 选中的设备序列号。
    QString m_selectedSerial;
    ///< 当前已成功启动投屏的设备序列号。
    QString m_activeSerial;
    ///< scrcpy 采集长边上限，0 表示原始分辨率。
    int m_maxSize = 1080;
    ///< scrcpy 视频码率，单位 bit/s。
    int m_bitRate = 16000000;
    ///< scrcpy 采集方向，当前使用 0 或 270。
    int m_captureOrientation = 0;
    ///< WiFi ADB 目标 IP。
    QString m_wifiIp;
    ///< WiFi ADB 目标端口。
    QString m_wifiPort = QStringLiteral("5555");
    ///< 当前界面短状态文本。
    QString m_statusText;
    ///< 最近运行日志行，按时间顺序保存。
    QStringList m_logs;
};
