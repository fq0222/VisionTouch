#pragma once

#include <QJsonObject>
#include <QHash>
#include <QMetaType>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>

namespace vt::script {

/**
 * @brief 队伍运行时之间传递的轻量事件。
 *
 * 事件名称必须来自 TeamEventBus 支持列表；sourceDeviceSlot 用于定位事件来源设备，
 * payload 保存事件附加上下文。该结构按值传递，发布后调用方可继续修改原始对象。
 */
struct TeamEvent {
    QString name;
    int sourceDeviceSlot = 0;
    QJsonObject payload;
};

/**
 * @brief 维护队伍脚本可识别事件和已见事件状态的线程安全事件总线。
 *
 * 事件总线只负责校验、记录和广播队伍级事件，不直接调度设备动作。跨线程发布事件时，
 * 内部集合由互斥锁保护，外部监听者可通过 eventPublished 继续驱动 TeamRuntime。
 */
class TeamEventBus : public QObject
{
    Q_OBJECT

public:
    explicit TeamEventBus(QObject *parent = nullptr);

    bool isSupportedEvent(const QString &name) const;
    void publish(const TeamEvent &event);
    bool hasEvent(const QString &name) const;
    /**
     * @brief 获取指定事件的最新发布序号。
     * @param name 事件名称。
     * @return 从 1 开始递增的发布序号；从未发布时返回 0。
     *
     * 每个 DeviceRuntime 保存自己的已消费序号，因此同一次队伍广播可被所有手机各自处理，
     * 同一手机的后续等待步骤又不会重复消费旧事件。
     */
    quint64 eventSequence(const QString &name) const;
    void clear();

signals:
    void eventPublished(const vt::script::TeamEvent &event);
    void eventLogRequested(const QString &message);

private:
    QSet<QString> m_supportedEvents;
    QHash<QString, quint64> m_eventSequences;
    mutable QMutex m_mutex;
};

} // namespace vt::script

Q_DECLARE_METATYPE(vt::script::TeamEvent)
