#include "teameventbus.h"

#include <QMutexLocker>

namespace vt::script {

TeamEventBus::TeamEventBus(QObject *parent)
    : QObject(parent)
    , m_supportedEvents({
          QStringLiteral("leaderEnteredBattle"),
          QStringLiteral("memberEnteredBattle"),
          QStringLiteral("battleEnded"),
          QStringLiteral("memberLost"),
          QStringLiteral("taskCompleted"),
          QStringLiteral("waitingManual"),
      })
{
    qRegisterMetaType<vt::script::TeamEvent>("vt::script::TeamEvent");
}

bool TeamEventBus::isSupportedEvent(const QString &name) const
{
    QMutexLocker locker(&m_mutex);
    return m_supportedEvents.contains(name);
}

void TeamEventBus::publish(const TeamEvent &event)
{
    bool supported = false;

    {
        QMutexLocker locker(&m_mutex);
        supported = m_supportedEvents.contains(event.name);
        if (supported) {
            m_eventSequences[event.name] = m_eventSequences.value(event.name) + 1;
        }
    }

    if (!supported) {
        emit eventLogRequested(QStringLiteral("忽略不支持的队伍事件：%1，来源设备槽位：%2")
                                   .arg(event.name, QString::number(event.sourceDeviceSlot)));
        return;
    }

    emit eventPublished(event);
}

bool TeamEventBus::hasEvent(const QString &name) const
{
    QMutexLocker locker(&m_mutex);
    return m_eventSequences.value(name) > 0;
}

quint64 TeamEventBus::eventSequence(const QString &name) const
{
    QMutexLocker locker(&m_mutex);
    return m_eventSequences.value(name);
}

void TeamEventBus::clear()
{
    QMutexLocker locker(&m_mutex);
    m_eventSequences.clear();
}

} // namespace vt::script
