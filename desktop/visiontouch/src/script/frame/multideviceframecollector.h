#pragma once

#include "QtScrcpyCore.h"

#include <QHash>
#include <QObject>

#include <memory>

namespace vt::script {

/**
 * @brief 为所有已连接 QtScrcpy 设备持续采集最近一帧。
 *
 * 该对象与可视化 ScreenCastItem 解耦：界面可以只显示当前手机，但脚本运行时仍能同时
 * 获得最多五台手机的新鲜帧。每台设备使用独立观察者保存 serial，避免帧回调缺少设备标识。
 */
class MultiDeviceFrameCollector : public QObject
{
    Q_OBJECT

public:
    explicit MultiDeviceFrameCollector(QObject *parent = nullptr);
    /**
     * @brief 使用指定设备管理器创建采集器。
     * @param deviceManage 设备管理器；调用方需保证其生命周期覆盖采集器。
     * @param parent Qt 父对象。
     */
    MultiDeviceFrameCollector(qsc::IDeviceManage *deviceManage, QObject *parent = nullptr);
    ~MultiDeviceFrameCollector() override;

private:
    class FrameObserver;

    void handleDeviceConnected(bool success,
                               const QString &serial,
                               const QString &deviceName,
                               const QSize &size);
    void handleDeviceDisconnected(const QString &serial);
    void attachDevice(const QString &serial);
    void detachDevice(const QString &serial);

    qsc::IDeviceManage *m_deviceManage = nullptr;
    QHash<QString, std::shared_ptr<FrameObserver>> m_observers;
};

} // namespace vt::script
