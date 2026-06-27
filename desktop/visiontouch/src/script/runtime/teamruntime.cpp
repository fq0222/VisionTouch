#include "teamruntime.h"

namespace vt::script {

TeamRuntime::TeamRuntime(QObject *parent)
    : TeamRuntime(nullptr, parent)
{
}

TeamRuntime::TeamRuntime(VisionEngine *visionEngine, QObject *parent)
    : QObject(parent)
    , m_eventBus(this)
    , m_actionRouter(this)
    , m_ocrClient(this)
    , m_defaultVisionEngine(&m_ocrClient, this)
    , m_visionEngine(visionEngine != nullptr ? visionEngine : &m_defaultVisionEngine)
{
    connect(&m_eventBus, &TeamEventBus::eventLogRequested, this, &TeamRuntime::teamLogRequested);
    connect(&m_actionRouter, &ActionRouter::actionLogRequested, this, &TeamRuntime::teamLogRequested);
}

TeamRuntime::~TeamRuntime()
{
    retireCurrentRuntimes();
    const QList<DeviceRuntime *> retiredRuntimes = findChildren<DeviceRuntime *>(
        QString(), Qt::FindDirectChildrenOnly);
    for (DeviceRuntime *runtime : retiredRuntimes) {
        delete runtime;
    }
}

void TeamRuntime::configure(const TeamConfig &teamConfig, const QMap<QString, TaskScript> &scriptsByName)
{
    retireCurrentRuntimes();
    m_eventBus.clear();
    m_teamConfig = teamConfig;

    emit teamLogRequested(QStringLiteral("队伍运行时开始配置，队伍：%1，成员数：%2，人工等待作用域：%3。")
                              .arg(m_teamConfig.name.isEmpty() ? m_teamConfig.teamId : m_teamConfig.name)
                              .arg(m_teamConfig.members.size())
                              .arg(m_teamConfig.waitingManualScope));

    for (const TeamMemberSpec &member : m_teamConfig.members) {
        const auto scriptIt = scriptsByName.constFind(member.script);
        if (scriptIt == scriptsByName.constEnd()) {
            emit teamLogRequested(QStringLiteral("队伍成员脚本缺失，设备槽位：%1，角色：%2，脚本：%3。")
                                      .arg(member.deviceSlot)
                                      .arg(member.teamRole)
                                      .arg(member.script));
            continue;
        }

        const QString serial = m_serialBySlot.value(member.deviceSlot);
        m_runtimes.push_back(std::make_unique<DeviceRuntime>(member.deviceSlot,
                                                            serial,
                                                            scriptIt.value(),
                                                            m_visionEngine,
                                                            &m_actionRouter,
                                                            &m_eventBus,
                                                            this));
        DeviceRuntime *runtime = m_runtimes.back().get();
        connect(runtime, &DeviceRuntime::runtimeLogRequested, this, &TeamRuntime::teamLogRequested);
        connect(runtime, &DeviceRuntime::stateChanged, this, &TeamRuntime::stateChanged);

        emit teamLogRequested(QStringLiteral("队伍成员运行时已创建，设备槽位：%1，角色：%2，脚本：%3，设备：%4。")
                                  .arg(member.deviceSlot)
                                  .arg(member.teamRole)
                                  .arg(member.script)
                                  .arg(serial.isEmpty() ? QStringLiteral("未绑定") : serial));
    }

    emit stateChanged();
}

void TeamRuntime::retireCurrentRuntimes()
{
    for (std::unique_ptr<DeviceRuntime> &runtimeOwner : m_runtimes) {
        DeviceRuntime *runtime = runtimeOwner.get();
        disconnect(runtime, nullptr, this, nullptr);
        disconnect(&m_eventBus, nullptr, runtime, nullptr);
        connect(runtime, &DeviceRuntime::retirementReady, runtime, &QObject::deleteLater);
        runtime->retire();
        runtimeOwner.release();
    }
    m_runtimes.clear();
}

void TeamRuntime::setDeviceSerial(int deviceSlot, const QString &serial)
{
    if (m_serialBySlot.value(deviceSlot) == serial) {
        return;
    }
    m_serialBySlot.insert(deviceSlot, serial);
    for (const std::unique_ptr<DeviceRuntime> &runtime : m_runtimes) {
        if (runtime->deviceSlot() == deviceSlot) {
            runtime->setDeviceSerial(serial);
        }
    }
    emit teamLogRequested(QStringLiteral("设备序列号绑定已更新，设备槽位：%1，设备：%2；现有运行时已同步。")
                              .arg(deviceSlot)
                              .arg(serial.isEmpty() ? QStringLiteral("未绑定") : serial));
    emit stateChanged();
}

int TeamRuntime::runtimeCount() const
{
    return static_cast<int>(m_runtimes.size());
}

TaskState TeamRuntime::aggregateState() const
{
    if (m_runtimes.empty()) {
        return TaskState::Idle;
    }

    bool hasWaitingManual = false;
    bool hasRunning = false;
    bool hasPaused = false;
    bool allCompleted = true;
    for (const std::unique_ptr<DeviceRuntime> &runtime : m_runtimes) {
        const TaskState state = runtime->taskState();
        if (state == TaskState::Failed) {
            return TaskState::Failed;
        }
        hasWaitingManual = hasWaitingManual || state == TaskState::WaitingManual;
        hasRunning = hasRunning || state == TaskState::Running;
        hasPaused = hasPaused || state == TaskState::Paused;
        allCompleted = allCompleted && state == TaskState::Completed;
    }

    if (hasWaitingManual) {
        return TaskState::WaitingManual;
    }
    if (hasRunning) {
        return TaskState::Running;
    }
    if (hasPaused) {
        return TaskState::Paused;
    }
    return allCompleted ? TaskState::Completed : TaskState::Idle;
}

QString TeamRuntime::deviceStatusText() const
{
    QStringList lines;
    for (const std::unique_ptr<DeviceRuntime> &runtime : m_runtimes) {
        const RecognitionResult result = runtime->lastResult();
        QString recognition = QStringLiteral("暂无");
        if (result.type != RecognitionType::None) {
            recognition = QStringLiteral("%1，%2，得分 %3，坐标 %4,%5")
                              .arg(recognitionTypeName(result.type))
                              .arg(result.found ? QStringLiteral("命中") : QStringLiteral("未命中"))
                              .arg(result.score, 0, 'f', 2)
                              .arg(result.center.x())
                              .arg(result.center.y());
        }

        lines.append(QStringLiteral("手机 %1 | 设备 %2 | 状态 %3 | 角色 %4 | 步骤 %5 | 最近识别：%6")
                         .arg(runtime->deviceSlot())
                         .arg(runtime->deviceSerial().isEmpty() ? QStringLiteral("未绑定")
                                                                : runtime->deviceSerial())
                         .arg(taskStateName(runtime->taskState()))
                         .arg(runtime->roleState())
                         .arg(runtime->currentStepId().isEmpty() ? QStringLiteral("无")
                                                                 : runtime->currentStepId())
                         .arg(recognition));
    }
    return lines.isEmpty() ? QStringLiteral("尚未创建手机运行时。") : lines.join(QLatin1Char('\n'));
}

void TeamRuntime::startAll()
{
    emit teamLogRequested(QStringLiteral("队伍脚本启动，运行时数量：%1。").arg(m_runtimes.size()));
    for (const std::unique_ptr<DeviceRuntime> &runtime : m_runtimes) {
        runtime->start();
    }
    emit stateChanged();
}

void TeamRuntime::pauseAll()
{
    emit teamLogRequested(QStringLiteral("队伍脚本暂停，运行时数量：%1。").arg(m_runtimes.size()));
    for (const std::unique_ptr<DeviceRuntime> &runtime : m_runtimes) {
        runtime->pause();
    }
    emit stateChanged();
}

void TeamRuntime::stopAll()
{
    emit teamLogRequested(QStringLiteral("队伍脚本停止，运行时数量：%1。").arg(m_runtimes.size()));
    for (const std::unique_ptr<DeviceRuntime> &runtime : m_runtimes) {
        runtime->stop();
    }
    emit stateChanged();
}

} // namespace vt::script
