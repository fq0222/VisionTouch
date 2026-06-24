#pragma once

#include <QObject>
#include <QStringList>

#include "QtScrcpyCore.h"
#include "adbprocess.h"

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
    Q_PROPERTY(QStringList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString selectedSerial READ selectedSerial WRITE setSelectedSerial NOTIFY selectedSerialChanged)
    Q_PROPERTY(QString activeSerial READ activeSerial NOTIFY activeSerialChanged)
    Q_PROPERTY(int maxSize READ maxSize WRITE setMaxSize NOTIFY maxSizeChanged)
    Q_PROPERTY(int bitRate READ bitRate WRITE setBitRate NOTIFY bitRateChanged)
    Q_PROPERTY(int captureOrientation READ captureOrientation NOTIFY captureOrientationChanged)
    Q_PROPERTY(QString wifiIp READ wifiIp WRITE setWifiIp NOTIFY wifiIpChanged)
    Q_PROPERTY(QString wifiPort READ wifiPort WRITE setWifiPort NOTIFY wifiPortChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logTextChanged)
    Q_PROPERTY(QStringList logLines READ logLines NOTIFY logTextChanged)

public:
    explicit ScreenCastController(QObject *parent = nullptr);
    ~ScreenCastController() override;

    QStringList devices() const;
    QString selectedSerial() const;
    void setSelectedSerial(const QString &serial);

    QString activeSerial() const;

    int maxSize() const;
    void setMaxSize(int maxSize);

    int bitRate() const;
    void setBitRate(int bitRate);

    /**
     * @brief 当前 scrcpy 采集方向。
     * @return 0 表示竖屏采集，270 表示横屏逆时针 90 度采集。
     */
    int captureOrientation() const;

    QString wifiIp() const;
    void setWifiIp(const QString &wifiIp);

    QString wifiPort() const;
    void setWifiPort(const QString &wifiPort);

    QString statusText() const;
    QString logText() const;
    QStringList logLines() const;

    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void connectUsb();
    Q_INVOKABLE void getWifiIp();
    Q_INVOKABLE void startAdbd();
    Q_INVOKABLE void connectWifi();
    Q_INVOKABLE void stopMirror();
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
    void devicesChanged();
    void selectedSerialChanged();
    void activeSerialChanged();
    void maxSizeChanged();
    void bitRateChanged();
    void captureOrientationChanged();
    void wifiIpChanged();
    void wifiPortChanged();
    void statusTextChanged();
    void logTextChanged();

private:
    enum class PendingAdbCommand {
        None,
        RefreshDevices,
        GetWifiIp,
        StartAdbd,
        ConnectWifi,
    };

    void handleAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result);
    void handleDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size);
    void handleDeviceDisconnected(const QString &serial);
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
    qsc::DeviceParams buildDeviceParams(const QString &serial) const;
    QString applicationFilePath(const QString &fileName) const;
    bool adbBusy();
    void setStatusText(const QString &statusText);
    void appendLog(const QString &message);
    void setDevices(const QStringList &devices);
    static bool isWifiSerial(const QString &serial);

    qsc::AdbProcess m_adb;
    PendingAdbCommand m_pendingCommand = PendingAdbCommand::None;
    QStringList m_devices;
    QString m_selectedSerial;
    QString m_activeSerial;
    int m_maxSize = 1080;
    int m_bitRate = 16000000;
    int m_captureOrientation = 0;
    QString m_wifiIp;
    QString m_wifiPort = QStringLiteral("5555");
    QString m_statusText;
    QStringList m_logs;
};
