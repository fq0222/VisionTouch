#pragma once

#include "../action/actionrouter.h"
#include "../frame/framesnapshotstore.h"
#include "../model/scriptmodels.h"
#include "../vision/visionengine.h"
#include "teameventbus.h"

#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>

#include <functional>

namespace vt::script {

/**
 * @brief 单设备脚本运行器。
 *
 * DeviceRuntime 按 TaskScript 的步骤顺序异步驱动识别、动作下发、状态补丁和队伍事件发布。
 * 所有状态转换都回到对象所属线程；耗时识别在线程池执行，QtScrcpy 动作留在安全线程。
 */
class DeviceRuntime : public QObject
{
    Q_OBJECT

public:
    DeviceRuntime(int deviceSlot,
                  QString serial,
                  TaskScript script,
                  VisionEngine *visionEngine,
                  ActionRouter *actionRouter,
                  TeamEventBus *eventBus,
                  QObject *parent = nullptr);
    ~DeviceRuntime() override;

    int deviceSlot() const;
    QString deviceSerial() const;
    QString currentStepId() const;
    QString roleState() const;
    TaskState taskState() const;
    RecognitionResult lastResult() const;

public slots:
    void start();
    void pause();
    void resume();
    void stop();
    void runOneStep();
    /**
     * @brief 将运行时切换为异步退休状态。
     *
     * 该调用立即停止状态推进并丢弃晚到回调；若仍有识别任务，任务完成后发出
     * retirementReady，由所有者在对象所属线程延迟析构。
     */
    void retire();
    /**
     * @brief 热更新当前运行时绑定的设备序列号。
     * @param serial 新设备序列号；空值表示解除绑定。
     */
    void setDeviceSerial(const QString &serial);

signals:
    void runtimeLogRequested(const QString &message);
    void stateChanged();
    void retirementReady();

private:
    const ScriptStep *currentStep() const;
    int nextStepIndex(const ScriptStep &step, const QString &explicitNext) const;
    void enterWaitingManual(const ScriptStep &step, const RecognitionResult &result);
    void schedule(int delayMs, std::function<void()> task);
    void cancelScheduledWork();
    void beginRecognition(const ScriptStep &step);
    void handleRecognitionFinished(int stepIndex, quint64 generation, const RecognitionResult &result);
    void beginActions(const QList<ActionSpec> &actions, const RecognitionResult &result);
    void runNextAction();
    void finishCurrentStep();
    void waitForRecognitionTasks();

    int m_deviceSlot = 1;
    QString m_serial;
    TaskScript m_script;
    VisionEngine *m_visionEngine = nullptr;
    ActionRouter *m_actionRouter = nullptr;
    TeamEventBus *m_eventBus = nullptr;
    int m_stepIndex = 0;
    int m_retryAttempt = 0;
    QString m_roleState = QStringLiteral("unknown");
    TaskState m_taskState = TaskState::Idle;
    RecognitionResult m_lastResult;
    QTimer m_scheduleTimer;
    QTimer m_eventTimeoutTimer;
    std::function<void()> m_scheduledTask;
    quint64 m_generation = 0;
    int m_waitingEventStepIndex = -1;
    QHash<QString, quint64> m_consumedEventSequences;
    QList<ActionSpec> m_pendingActions;
    int m_actionIndex = 0;
    bool m_actionSequenceActive = false;
    bool m_retiring = false;
    QSet<QFutureWatcher<RecognitionResult> *> m_recognitionWatchers;
};

} // namespace vt::script
