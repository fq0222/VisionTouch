#include "deviceruntime.h"

#include "../vision/visiondiagnostic.h"

#include <QFutureWatcher>
#include <QJsonObject>
#include <QtConcurrentRun>

namespace vt::script {
namespace {

QString actionTypeLabel(ActionType type)
{
    switch (type) {
    case ActionType::Click:
        return QStringLiteral("点击");
    case ActionType::DoubleClick:
        return QStringLiteral("双击");
    case ActionType::Swipe:
        return QStringLiteral("滑动");
    case ActionType::Wait:
        return QStringLiteral("等待");
    }
    return QStringLiteral("未知动作");
}

bool hasRecognition(const RecognitionSpec &spec)
{
    return spec.type != RecognitionType::None;
}

} // namespace

DeviceRuntime::DeviceRuntime(int deviceSlot,
                             QString serial,
                             TaskScript script,
                             VisionEngine *visionEngine,
                             ActionRouter *actionRouter,
                             TeamEventBus *eventBus,
                             QObject *parent)
    : QObject(parent)
    , m_deviceSlot(deviceSlot)
    , m_serial(std::move(serial))
    , m_script(std::move(script))
    , m_visionEngine(visionEngine)
    , m_actionRouter(actionRouter)
    , m_eventBus(eventBus)
{
    m_scheduleTimer.setSingleShot(true);
    m_eventTimeoutTimer.setSingleShot(true);

    connect(&m_scheduleTimer, &QTimer::timeout, this, [this]() {
        std::function<void()> task = std::move(m_scheduledTask);
        m_scheduledTask = {};
        if (m_taskState == TaskState::Running && task) {
            task();
        }
    });
    connect(&m_eventTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_taskState != TaskState::Running || m_waitingEventStepIndex != m_stepIndex) {
            return;
        }
        const ScriptStep *step = currentStep();
        if (step == nullptr || step->waitEvent.name.isEmpty()) {
            return;
        }

        emit runtimeLogRequested(QStringLiteral("等待队伍事件超时，设备槽位：%1，步骤：%2，事件：%3，超时：%4ms。")
                                     .arg(m_deviceSlot)
                                     .arg(step->id)
                                     .arg(step->waitEvent.name)
                                     .arg(step->waitEvent.timeoutMs));
        enterWaitingManual(*step, RecognitionResult());
    });

    if (m_eventBus != nullptr) {
        connect(m_eventBus, &TeamEventBus::eventPublished, this, [this](const TeamEvent &event) {
            if (m_taskState != TaskState::Running) {
                return;
            }
            const ScriptStep *step = currentStep();
            if (step != nullptr && step->waitEvent.name == event.name) {
                schedule(0, [this]() {
                    runOneStep();
                });
            }
        });
    }
}

DeviceRuntime::~DeviceRuntime()
{
    ++m_generation;
    cancelScheduledWork();
    m_eventTimeoutTimer.stop();
    waitForRecognitionTasks();
}

int DeviceRuntime::deviceSlot() const
{
    return m_deviceSlot;
}

QString DeviceRuntime::deviceSerial() const
{
    return m_serial;
}

QString DeviceRuntime::currentStepId() const
{
    const ScriptStep *step = currentStep();
    return step == nullptr ? QString() : step->id;
}

QString DeviceRuntime::roleState() const
{
    return m_roleState;
}

TaskState DeviceRuntime::taskState() const
{
    return m_taskState;
}

RecognitionResult DeviceRuntime::lastResult() const
{
    return m_lastResult;
}

void DeviceRuntime::start()
{
    ++m_generation;
    cancelScheduledWork();
    m_eventTimeoutTimer.stop();
    m_stepIndex = 0;
    m_retryAttempt = 0;
    m_waitingEventStepIndex = -1;
    m_actionSequenceActive = false;
    m_pendingActions.clear();
    m_actionIndex = 0;
    m_lastResult = RecognitionResult();
    m_taskState = TaskState::Running;
    emit runtimeLogRequested(QStringLiteral("脚本启动，设备槽位：%1，脚本：%2。").arg(m_deviceSlot).arg(m_script.scriptId));
    emit stateChanged();
    schedule(0, [this]() {
        runOneStep();
    });
}

void DeviceRuntime::pause()
{
    if (m_taskState != TaskState::Running) {
        return;
    }

    ++m_generation;
    cancelScheduledWork();
    m_eventTimeoutTimer.stop();
    m_waitingEventStepIndex = -1;
    m_taskState = TaskState::Paused;
    emit runtimeLogRequested(QStringLiteral("脚本已暂停，设备槽位：%1，当前步骤：%2。").arg(m_deviceSlot).arg(currentStepId()));
    emit stateChanged();
}

void DeviceRuntime::resume()
{
    if (m_taskState != TaskState::Paused) {
        return;
    }

    m_taskState = TaskState::Running;
    emit runtimeLogRequested(QStringLiteral("脚本继续运行，设备槽位：%1，当前步骤：%2。").arg(m_deviceSlot).arg(currentStepId()));
    emit stateChanged();
    if (m_actionSequenceActive) {
        schedule(0, [this]() {
            runNextAction();
        });
    } else {
        schedule(0, [this]() {
            runOneStep();
        });
    }
}

void DeviceRuntime::stop()
{
    if (m_taskState == TaskState::Idle) {
        return;
    }

    ++m_generation;
    cancelScheduledWork();
    m_eventTimeoutTimer.stop();
    m_waitingEventStepIndex = -1;
    m_actionSequenceActive = false;
    m_pendingActions.clear();
    m_actionIndex = 0;
    m_taskState = TaskState::Idle;
    m_retryAttempt = 0;
    emit runtimeLogRequested(QStringLiteral("脚本已停止，设备槽位：%1，当前步骤：%2。").arg(m_deviceSlot).arg(currentStepId()));
    emit stateChanged();
}

void DeviceRuntime::retire()
{
    if (m_retiring) {
        return;
    }

    m_retiring = true;
    ++m_generation;
    cancelScheduledWork();
    m_eventTimeoutTimer.stop();
    m_waitingEventStepIndex = -1;
    m_actionSequenceActive = false;
    m_pendingActions.clear();
    m_actionIndex = 0;
    m_taskState = TaskState::Idle;
    if (m_recognitionWatchers.isEmpty()) {
        emit retirementReady();
    }
}

void DeviceRuntime::setDeviceSerial(const QString &serial)
{
    m_serial = serial;
    emit runtimeLogRequested(QStringLiteral("运行时设备绑定已热更新，设备槽位：%1，设备：%2。")
                                 .arg(m_deviceSlot)
                                 .arg(serial.isEmpty() ? QStringLiteral("未绑定") : serial));
}

void DeviceRuntime::runOneStep()
{
    if (m_taskState != TaskState::Running || m_actionSequenceActive) {
        return;
    }

    const ScriptStep *step = currentStep();
    if (step == nullptr) {
        m_taskState = TaskState::Completed;
        emit runtimeLogRequested(QStringLiteral("脚本步骤已全部完成，设备槽位：%1，脚本：%2。").arg(m_deviceSlot).arg(m_script.scriptId));
        emit stateChanged();
        return;
    }

    if (!step->waitEvent.name.isEmpty()) {
        const quint64 consumedSequence = m_consumedEventSequences.value(step->waitEvent.name);
        const quint64 publishedSequence =
            m_eventBus != nullptr ? m_eventBus->eventSequence(step->waitEvent.name) : 0;
        if (publishedSequence > consumedSequence) {
            m_consumedEventSequences.insert(step->waitEvent.name, consumedSequence + 1);
            m_eventTimeoutTimer.stop();
            m_waitingEventStepIndex = -1;
            m_retryAttempt = 0;
            emit runtimeLogRequested(QStringLiteral("等待事件已消费，设备槽位：%1，步骤：%2，事件：%3。")
                                         .arg(m_deviceSlot)
                                         .arg(step->id)
                                         .arg(step->waitEvent.name));
            finishCurrentStep();
            return;
        }

        if (m_waitingEventStepIndex != m_stepIndex) {
            m_waitingEventStepIndex = m_stepIndex;
            emit runtimeLogRequested(QStringLiteral("等待队伍事件，设备槽位：%1，步骤：%2，事件：%3。")
                                         .arg(m_deviceSlot)
                                         .arg(step->id)
                                         .arg(step->waitEvent.name));
            if (step->waitEvent.timeoutMs > 0) {
                m_eventTimeoutTimer.start(step->waitEvent.timeoutMs);
            }
        }
        return;
    }

    if (hasRecognition(step->recognize)) {
        beginRecognition(*step);
        return;
    }

    RecognitionResult result;
    result.found = true;
    result.type = RecognitionType::None;
    m_lastResult = result;
    emit stateChanged();
    m_retryAttempt = 0;
    beginActions(step->onFound.actions, result);
}

const ScriptStep *DeviceRuntime::currentStep() const
{
    if (m_stepIndex < 0 || m_stepIndex >= m_script.steps.size()) {
        return nullptr;
    }
    return &m_script.steps.at(m_stepIndex);
}

int DeviceRuntime::nextStepIndex(const ScriptStep &step, const QString &explicitNext) const
{
    if (explicitNext.isEmpty()) {
        return m_stepIndex + 1;
    }

    for (int i = 0; i < m_script.steps.size(); ++i) {
        if (m_script.steps.at(i).id == explicitNext) {
            return i;
        }
    }

    Q_UNUSED(step)
    return m_script.steps.size();
}

void DeviceRuntime::enterWaitingManual(const ScriptStep &step, const RecognitionResult &result)
{
    cancelScheduledWork();
    m_eventTimeoutTimer.stop();
    m_waitingEventStepIndex = -1;
    m_actionSequenceActive = false;
    m_lastResult = result;
    m_taskState = TaskState::WaitingManual;
    emit runtimeLogRequested(QStringLiteral("步骤进入人工等待，设备槽位：%1，步骤：%2，waitingManual。")
                                 .arg(m_deviceSlot)
                                 .arg(step.id));

    if (m_eventBus != nullptr) {
        TeamEvent event;
        event.name = QStringLiteral("waitingManual");
        event.sourceDeviceSlot = m_deviceSlot;
        event.payload = QJsonObject {
            {QStringLiteral("stepId"), step.id},
            {QStringLiteral("scriptId"), m_script.scriptId},
        };
        m_eventBus->publish(event);
    }

    emit stateChanged();
}

void DeviceRuntime::schedule(int delayMs, std::function<void()> task)
{
    if (m_taskState != TaskState::Running) {
        return;
    }
    m_scheduledTask = std::move(task);
    m_scheduleTimer.start(qMax(0, delayMs));
}

void DeviceRuntime::cancelScheduledWork()
{
    m_scheduleTimer.stop();
    m_scheduledTask = {};
}

void DeviceRuntime::beginRecognition(const ScriptStep &step)
{
    if (m_visionEngine == nullptr) {
        emit runtimeLogRequested(QStringLiteral("识别引擎不可用，设备槽位：%1，步骤：%2。").arg(m_deviceSlot).arg(step.id));
        handleRecognitionFinished(m_stepIndex, m_generation, RecognitionResult());
        return;
    }

    const FrameSnapshot snapshot = FrameSnapshotStore::instance().snapshot(m_serial);
    if (!snapshot.isValid()) {
        emit runtimeLogRequested(QStringLiteral("识别输入无效，设备槽位：%1，步骤：%2，设备：%3。")
                                     .arg(m_deviceSlot)
                                     .arg(step.id)
                                     .arg(m_serial));
    }

    const int stepIndex = m_stepIndex;
    const quint64 generation = m_generation;
    const RecognitionSpec spec = step.recognize;
    VisionEngine *visionEngine = m_visionEngine;
    auto *watcher = new QFutureWatcher<RecognitionResult>(this);
    m_recognitionWatchers.insert(watcher);
    connect(watcher, &QFutureWatcher<RecognitionResult>::finished, this, [this, watcher, stepIndex, generation]() {
        const RecognitionResult result = watcher->result();
        m_recognitionWatchers.remove(watcher);
        watcher->deleteLater();
        if (m_retiring) {
            if (m_recognitionWatchers.isEmpty()) {
                emit retirementReady();
            }
            return;
        }
        handleRecognitionFinished(stepIndex, generation, result);
    });
    watcher->setFuture(QtConcurrent::run([visionEngine, snapshot, spec]() {
        return visionEngine->recognize(snapshot, spec);
    }));
}

void DeviceRuntime::handleRecognitionFinished(int stepIndex,
                                              quint64 generation,
                                              const RecognitionResult &result)
{
    if (m_taskState != TaskState::Running || generation != m_generation || stepIndex != m_stepIndex) {
        return;
    }

    const ScriptStep *step = currentStep();
    if (step == nullptr) {
        return;
    }

    const QString diagnostic = visionDiagnostic(result);
    if (!diagnostic.isEmpty()) {
        emit runtimeLogRequested(QStringLiteral("识别环境故障，设备槽位：%1，步骤：%2，故障：%3")
                                     .arg(m_deviceSlot)
                                     .arg(step->id)
                                     .arg(diagnostic));
    }

    if (!result.found) {
        const FailurePolicy policy = step->hasCustomFailurePolicy ? step->failurePolicy : m_script.defaultFailure;
        if (m_retryAttempt < policy.retry) {
            ++m_retryAttempt;
            emit runtimeLogRequested(QStringLiteral("步骤识别失败，准备重试当前步骤，设备槽位：%1，步骤：%2，retryAttempt：%3，间隔：%4ms。")
                                         .arg(m_deviceSlot)
                                         .arg(step->id)
                                         .arg(m_retryAttempt)
                                         .arg(qMax(0, policy.intervalMs)));
            schedule(policy.intervalMs, [this]() {
                runOneStep();
            });
            return;
        }

        enterWaitingManual(*step, result);
        return;
    }

    m_lastResult = result;
    m_retryAttempt = 0;
    beginActions(step->onFound.actions, result);
}

void DeviceRuntime::beginActions(const QList<ActionSpec> &actions, const RecognitionResult &result)
{
    m_lastResult = result;
    m_pendingActions = actions;
    m_actionIndex = 0;
    m_actionSequenceActive = !actions.isEmpty();
    if (!m_actionSequenceActive) {
        finishCurrentStep();
        return;
    }
    runNextAction();
}

void DeviceRuntime::runNextAction()
{
    if (m_taskState != TaskState::Running || !m_actionSequenceActive) {
        return;
    }
    if (m_actionIndex >= m_pendingActions.size()) {
        m_actionSequenceActive = false;
        m_pendingActions.clear();
        finishCurrentStep();
        return;
    }

    const ScriptStep *step = currentStep();
    if (step == nullptr || m_actionRouter == nullptr) {
        if (step != nullptr) {
            emit runtimeLogRequested(QStringLiteral("动作执行失败，设备槽位：%1，步骤：%2，失败原因：动作路由不可用。")
                                         .arg(m_deviceSlot)
                                         .arg(step->id));
            enterWaitingManual(*step, m_lastResult);
        }
        return;
    }

    const ActionSpec action = m_pendingActions.at(m_actionIndex);
    ActionRequest request;
    request.deviceSlot = m_deviceSlot;
    request.serial = m_serial;
    request.action = action;
    request.action.delayAfterMs = 0;
    if (action.type == ActionType::Wait) {
        request.action.durationMs = 0;
    }
    request.lastResult = m_lastResult;

    const quint64 generation = m_generation;
    const int actionIndex = m_actionIndex;
    m_actionRouter->executeAsync(request, this, [this, generation, actionIndex, action](const ActionResult &actionResult) {
        if (m_taskState != TaskState::Running || generation != m_generation
            || !m_actionSequenceActive || actionIndex != m_actionIndex) {
            return;
        }

        const ScriptStep *activeStep = currentStep();
        if (activeStep == nullptr) {
            return;
        }
        if (!actionResult.success) {
            emit runtimeLogRequested(
                QStringLiteral("动作执行失败，设备槽位：%1，动作类型：%2，失败原因：%3。")
                    .arg(m_deviceSlot)
                    .arg(actionTypeLabel(action.type))
                    .arg(actionResult.message));
            enterWaitingManual(*activeStep, m_lastResult);
            return;
        }

        ++m_actionIndex;
        const int waitDuration =
            action.type == ActionType::Wait ? qMax(0, action.durationMs) : 0;
        const int delayMs = waitDuration + qMax(0, action.delayAfterMs);
        schedule(delayMs, [this]() {
            runNextAction();
        });
    });
}

void DeviceRuntime::finishCurrentStep()
{
    const ScriptStep *step = currentStep();
    if (step == nullptr || m_taskState != TaskState::Running) {
        return;
    }

    if (!step->emitEvent.name.isEmpty() && m_eventBus != nullptr) {
        TeamEvent event;
        event.name = step->emitEvent.name;
        event.sourceDeviceSlot = m_deviceSlot;
        event.payload = step->emitEvent.payload;
        m_eventBus->publish(event);
        emit runtimeLogRequested(QStringLiteral("步骤事件已发布，设备槽位：%1，步骤：%2，事件：%3。")
                                     .arg(m_deviceSlot)
                                     .arg(step->id)
                                     .arg(event.name));
    }

    const StatePatch &patch = step->onFound.setState;
    if (!patch.roleState.isEmpty()) {
        m_roleState = patch.roleState;
        emit runtimeLogRequested(QStringLiteral("角色状态已更新，设备槽位：%1，步骤：%2，状态：%3。")
                                     .arg(m_deviceSlot)
                                     .arg(step->id)
                                     .arg(m_roleState));
    }
    if (patch.hasTaskCompleted && patch.taskCompleted) {
        m_taskState = TaskState::Completed;
        emit runtimeLogRequested(QStringLiteral("脚本任务已标记完成，设备槽位：%1，步骤：%2。").arg(m_deviceSlot).arg(step->id));
        emit stateChanged();
        return;
    }

    const QString completedStepId = step->id;
    const int nextIndex = nextStepIndex(*step, step->onFound.next);
    if (nextIndex >= m_script.steps.size()) {
        m_stepIndex = m_script.steps.size();
        m_taskState = TaskState::Completed;
        emit runtimeLogRequested(QStringLiteral("脚本到达末尾并完成，设备槽位：%1，步骤：%2。").arg(m_deviceSlot).arg(completedStepId));
        emit stateChanged();
        return;
    }

    m_stepIndex = nextIndex;
    m_waitingEventStepIndex = -1;
    emit stateChanged();
    schedule(0, [this]() {
        runOneStep();
    });
}

void DeviceRuntime::waitForRecognitionTasks()
{
    const QSet<QFutureWatcher<RecognitionResult> *> watchers = m_recognitionWatchers;
    for (QFutureWatcher<RecognitionResult> *watcher : watchers) {
        disconnect(watcher, nullptr, this, nullptr);
        watcher->waitForFinished();
        delete watcher;
    }
    m_recognitionWatchers.clear();
}

} // namespace vt::script
