#include "../src/script/ocr/ocrworkerclient.h"
#include "../src/script/gamescriptcontroller.h"
#include "../src/script/runtime/deviceruntime.h"
#include "../src/script/runtime/teamruntime.h"
#include "../src/script/vision/visionengine.h"

#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QRegularExpression>
#include <QSemaphore>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <thread>

using namespace vt::script;

namespace {

TaskScript makeScript(const QString &id, int stepCount)
{
    TaskScript script;
    script.scriptId = id;
    script.defaultFailure.retry = 0;
    script.defaultFailure.intervalMs = 0;
    for (int index = 0; index < stepCount; ++index) {
        ScriptStep step;
        step.id = QStringLiteral("step-%1").arg(index + 1);
        script.steps.append(step);
    }
    return script;
}

bool spyContains(const QSignalSpy &spy, const QString &needle)
{
    for (const QList<QVariant> &arguments : spy) {
        if (!arguments.isEmpty() && arguments.constFirst().toString().contains(needle)) {
            return true;
        }
    }
    return false;
}

void writeControllerTestFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate),
             qPrintable(QStringLiteral("无法写入控制器测试文件：%1").arg(path)));
    QCOMPARE(file.write(content), content.size());
}

class SlowVisionEngine final : public VisionEngine
{
public:
    SlowVisionEngine()
        : VisionEngine(nullptr)
    {
    }

    RecognitionResult recognize(const FrameSnapshot &snapshot, const RecognitionSpec &spec) override
    {
        Q_UNUSED(snapshot)
        QThread::msleep(120);
        RecognitionResult result;
        result.type = spec.type;
        result.found = true;
        return result;
    }
};

class BlockingVisionEngine final : public VisionEngine
{
public:
    BlockingVisionEngine()
        : VisionEngine(nullptr)
    {
    }

    RecognitionResult recognize(const FrameSnapshot &snapshot, const RecognitionSpec &spec) override
    {
        Q_UNUSED(snapshot)
        recognitionStarted.release();
        allowCompletion.acquire();
        RecognitionResult result;
        result.type = spec.type;
        result.found = true;
        return result;
    }

    QSemaphore recognitionStarted;
    QSemaphore allowCompletion;
};

class FixedResultVisionEngine final : public VisionEngine
{
public:
    FixedResultVisionEngine()
        : VisionEngine(nullptr)
    {
    }

    RecognitionResult recognize(const FrameSnapshot &snapshot, const RecognitionSpec &spec) override
    {
        Q_UNUSED(snapshot)
        RecognitionResult result;
        result.type = spec.type;
        result.found = true;
        result.center = QPoint(12, 34);
        result.score = 0.88;
        return result;
    }
};

class ThreadRecordingDevice final : public qsc::IDevice
{
public:
    using qsc::IDevice::IDevice;

    void setUserData(void *data) override { m_userData = data; }
    void *getUserData() override { return m_userData; }
    void registerDeviceObserver(qsc::DeviceObserver *observer) override { Q_UNUSED(observer) }
    void deRegisterDeviceObserver(qsc::DeviceObserver *observer) override { Q_UNUSED(observer) }
    bool connectDevice() override { return true; }
    void disconnectDevice() override {}
    void mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize) override
    {
        Q_UNUSED(from)
        Q_UNUSED(frameSize)
        Q_UNUSED(showSize)
        QMutexLocker locker(&m_mutex);
        m_mouseEventThreads.append(QThread::currentThread());
    }
    void wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize) override
    {
        Q_UNUSED(from)
        Q_UNUSED(frameSize)
        Q_UNUSED(showSize)
    }
    void keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize) override
    {
        Q_UNUSED(from)
        Q_UNUSED(frameSize)
        Q_UNUSED(showSize)
    }
    void postGoBack() override {}
    void postGoHome() override {}
    void postGoMenu() override {}
    void postAppSwitch() override {}
    void postPower() override {}
    void postVolumeUp() override {}
    void postVolumeDown() override {}
    void postCopy() override {}
    void postCut() override {}
    void setDisplayPower(bool on) override { Q_UNUSED(on) }
    void expandNotificationPanel() override {}
    void collapsePanel() override {}
    void postBackOrScreenOn(bool down) override { Q_UNUSED(down) }
    void postTextInput(QString &text) override { Q_UNUSED(text) }
    void requestDeviceClipboard() override {}
    void setDeviceClipboard(bool pause) override { Q_UNUSED(pause) }
    void clipboardPaste() override {}
    void pushFileRequest(const QString &file, const QString &devicePath) override
    {
        Q_UNUSED(file)
        Q_UNUSED(devicePath)
    }
    void installApkRequest(const QString &apkFile) override { Q_UNUSED(apkFile) }
    void screenshot() override {}
    void showTouch(bool show) override { Q_UNUSED(show) }
    bool isReversePort(quint16 port) override
    {
        Q_UNUSED(port)
        return false;
    }
    const QString &getSerial() override { return m_serial; }
    void updateScript(QString script) override { Q_UNUSED(script) }
    bool isCurrentCustomKeymap() override { return false; }

    QList<QThread *> mouseEventThreads() const
    {
        QMutexLocker locker(&m_mutex);
        return m_mouseEventThreads;
    }

private:
    void *m_userData = nullptr;
    QString m_serial = QStringLiteral("thread-device");
    mutable QMutex m_mutex;
    QList<QThread *> m_mouseEventThreads;
};

} // namespace

class ScriptRuntimeTest : public QObject
{
    Q_OBJECT

private slots:
    void startAutomaticallyAdvancesUntilCompleted();
    void failedRecognitionRetriesAfterConfiguredInterval();
    void waitEventIsConsumedOncePerRuntimeAndBroadcasts();
    void crossThreadEventPublicationWakesWaitingRuntime();
    void waitEventTimesOutIntoManualWaiting();
    void pausedEventWaitTimesOutAfterResume();
    void deviceSerialHotUpdatesAfterConfigure();
    void configureDuringRecognitionReturnsImmediatelyAndRetiresSafely();
    void actionDelayDoesNotBlockEventLoop();
    void actionExecutesOnRouterObjectThread();
    void adbActionExecutesOnDeviceObjectThread();
    void adbSwipeAsyncDoesNotBlockEventLoop();
    void pauseAndStopCancelScheduledProgress();
    void stopDuringRecognitionDiscardsLateCallback();
    void destructionDuringRecognitionWaitsWithoutLateCallback();
    void slowRecognitionDoesNotBlockEventLoop_data();
    void slowRecognitionDoesNotBlockEventLoop();
    void ocrWorkerFailuresAreObservable();
    void ocrWorkerCrashIsDistinguishedFromNonzeroExit();
    void ocrFailureReachesTeamLog_data();
    void ocrFailureReachesTeamLog();
    void teamStatusSummaryReflectsRuntimeStateAndRecognition();
    void controllerRejectsStartBeforeTeamIsLoaded();
    void controllerDiscoversSelectsAndLoadsTaskPlan();
    void controllerClearsLoadedStateWhenSelectedPlanFails();
    void controllerRefreshPreservesSelectedTaskByPath();
    void controllerSelectionDoesNotReplaceLoadedTaskUntilLoad();
};

void ScriptRuntimeTest::startAutomaticallyAdvancesUntilCompleted()
{
    TeamEventBus eventBus;
    DeviceRuntime runtime(1, QStringLiteral("device-1"), makeScript(QStringLiteral("auto"), 3), nullptr, nullptr, &eventBus);

    runtime.start();

    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Completed, 300);
}

void ScriptRuntimeTest::failedRecognitionRetriesAfterConfiguredInterval()
{
    OcrWorkerClient ocrClient;
    VisionEngine visionEngine(&ocrClient);
    TeamEventBus eventBus;
    TaskScript script = makeScript(QStringLiteral("retry"), 1);
    script.defaultFailure.retry = 1;
    script.defaultFailure.intervalMs = 80;
    script.steps[0].recognize.type = RecognitionType::FindMultiColor;
    script.steps[0].recognize.firstColor = QStringLiteral("FFFFFF");

    DeviceRuntime runtime(1, QStringLiteral("missing-frame-device"), script, &visionEngine, nullptr, &eventBus);
    QSignalSpy logSpy(&runtime, &DeviceRuntime::runtimeLogRequested);
    QElapsedTimer elapsed;
    elapsed.start();

    runtime.start();

    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::WaitingManual, 500);
    QVERIFY2(elapsed.elapsed() >= 70, "识别重试没有遵守 intervalMs。");
    QVERIFY(spyContains(logSpy, QStringLiteral("准备重试")));
}

void ScriptRuntimeTest::waitEventIsConsumedOncePerRuntimeAndBroadcasts()
{
    TeamEventBus eventBus;
    TaskScript script = makeScript(QStringLiteral("wait"), 2);
    script.steps[0].waitEvent.name = QStringLiteral("battleEnded");
    script.steps[1].waitEvent.name = QStringLiteral("battleEnded");

    TeamEvent event;
    event.name = QStringLiteral("battleEnded");
    event.sourceDeviceSlot = 1;
    eventBus.publish(event);

    DeviceRuntime first(1, QStringLiteral("device-1"), script, nullptr, nullptr, &eventBus);
    DeviceRuntime second(2, QStringLiteral("device-2"), script, nullptr, nullptr, &eventBus);
    first.start();
    second.start();
    QTest::qWait(50);
    QCOMPARE(first.taskState(), TaskState::Running);
    QCOMPARE(second.taskState(), TaskState::Running);

    event.sourceDeviceSlot = 1;
    eventBus.publish(event);
    QTRY_COMPARE_WITH_TIMEOUT(first.taskState(), TaskState::Completed, 300);
    QTRY_COMPARE_WITH_TIMEOUT(second.taskState(), TaskState::Completed, 300);
}

void ScriptRuntimeTest::crossThreadEventPublicationWakesWaitingRuntime()
{
    TeamEventBus eventBus;
    QVERIFY2(QMetaType::fromName("vt::script::TeamEvent").isValid(), "TeamEvent 未显式注册到 Qt 元类型系统。");
    TaskScript script = makeScript(QStringLiteral("cross-thread-event"), 1);
    script.steps[0].waitEvent.name = QStringLiteral("battleEnded");
    DeviceRuntime runtime(1, QStringLiteral("device-1"), script, nullptr, nullptr, &eventBus);
    QThread publisherThread;
    QObject publisher;
    publisher.moveToThread(&publisherThread);
    publisherThread.start();

    runtime.start();
    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Running, 100);

    QMetaObject::invokeMethod(&publisher, [&eventBus]() {
        TeamEvent event;
        event.name = QStringLiteral("battleEnded");
        event.sourceDeviceSlot = 2;
        eventBus.publish(event);
        QThread::currentThread()->quit();
    }, Qt::QueuedConnection);

    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Completed, 500);
    QVERIFY(publisherThread.wait(1000));
}

void ScriptRuntimeTest::waitEventTimesOutIntoManualWaiting()
{
    TeamEventBus eventBus;
    TaskScript script = makeScript(QStringLiteral("timeout"), 1);
    script.steps[0].waitEvent.name = QStringLiteral("memberEnteredBattle");
    script.steps[0].waitEvent.timeoutMs = 60;

    DeviceRuntime runtime(1, QStringLiteral("device-1"), script, nullptr, nullptr, &eventBus);
    QElapsedTimer elapsed;
    elapsed.start();

    runtime.start();

    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::WaitingManual, 400);
    QVERIFY2(elapsed.elapsed() >= 50, "事件等待在 timeoutMs 前提前结束。");
}

void ScriptRuntimeTest::pausedEventWaitTimesOutAfterResume()
{
    TeamEventBus eventBus;
    TaskScript script = makeScript(QStringLiteral("paused-timeout"), 1);
    script.steps[0].waitEvent.name = QStringLiteral("memberEnteredBattle");
    script.steps[0].waitEvent.timeoutMs = 60;
    DeviceRuntime runtime(1, QStringLiteral("device-1"), script, nullptr, nullptr, &eventBus);

    runtime.start();
    QTest::qWait(20);
    runtime.pause();
    QTest::qWait(80);
    QCOMPARE(runtime.taskState(), TaskState::Paused);

    runtime.resume();

    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::WaitingManual, 300);
}

void ScriptRuntimeTest::deviceSerialHotUpdatesAfterConfigure()
{
    TeamConfig team;
    TeamMemberSpec member;
    member.deviceSlot = 1;
    member.script = QStringLiteral("member-script");
    team.members.append(member);

    TaskScript script = makeScript(QStringLiteral("hot-update"), 1);
    script.steps[0].recognize.type = RecognitionType::FindMultiColor;
    script.steps[0].recognize.firstColor = QStringLiteral("FFFFFF");
    QMap<QString, TaskScript> scripts;
    scripts.insert(member.script, script);

    TeamRuntime runtime;
    runtime.configure(team, scripts);
    runtime.setDeviceSerial(1, QStringLiteral("hot-device"));
    QSignalSpy logSpy(&runtime, &TeamRuntime::teamLogRequested);

    runtime.startAll();

    QTRY_VERIFY_WITH_TIMEOUT(spyContains(logSpy, QStringLiteral("设备：hot-device")), 300);
}

void ScriptRuntimeTest::configureDuringRecognitionReturnsImmediatelyAndRetiresSafely()
{
    const QString serial = QStringLiteral("configure-recognition-device");
    FrameSnapshotStore::instance().updateFrame(serial, QImage(2, 2, QImage::Format_RGB888));
    BlockingVisionEngine visionEngine;
    TeamRuntime runtime(&visionEngine, nullptr);
    TeamConfig team;
    TeamMemberSpec member;
    member.deviceSlot = 1;
    member.script = QStringLiteral("member-script");
    team.members.append(member);
    TaskScript script = makeScript(QStringLiteral("configure-recognition"), 1);
    script.steps[0].recognize.type = RecognitionType::FindPic;
    QMap<QString, TaskScript> scripts;
    scripts.insert(member.script, script);
    runtime.setDeviceSerial(1, serial);
    runtime.configure(team, scripts);
    QSignalSpy stateSpy(&runtime, &TeamRuntime::stateChanged);

    runtime.startAll();
    QTRY_VERIFY_WITH_TIMEOUT(visionEngine.recognitionStarted.available() > 0, 500);
    visionEngine.recognitionStarted.acquire();
    QPointer<DeviceRuntime> oldRuntime = runtime.findChild<DeviceRuntime *>();
    QVERIFY(!oldRuntime.isNull());
    std::thread releaser([&visionEngine]() {
        QThread::msleep(300);
        visionEngine.allowCompletion.release();
    });
    QElapsedTimer elapsed;
    elapsed.start();

    runtime.configure(TeamConfig(), {});
    const qint64 configureElapsed = elapsed.elapsed();
    releaser.join();

    QVERIFY2(configureElapsed < 100, "configure 同步等待了旧运行时的识别任务。");
    const qsizetype stateCountAfterConfigure = stateSpy.count();
    QTRY_VERIFY_WITH_TIMEOUT(oldRuntime.isNull(), 500);
    QCOMPARE(stateSpy.count(), stateCountAfterConfigure);
}

void ScriptRuntimeTest::actionDelayDoesNotBlockEventLoop()
{
    TeamEventBus eventBus;
    ActionRouter actionRouter;
    TaskScript script = makeScript(QStringLiteral("delay"), 1);
    ActionSpec action;
    action.type = ActionType::Wait;
    action.durationMs = 0;
    action.delayAfterMs = 120;
    script.steps[0].onFound.actions.append(action);
    DeviceRuntime runtime(1, QStringLiteral("device-1"), script, nullptr, &actionRouter, &eventBus);
    int heartbeatCount = 0;
    QTimer heartbeat;
    heartbeat.setInterval(10);
    connect(&heartbeat, &QTimer::timeout, this, [&heartbeatCount]() {
        ++heartbeatCount;
    });
    heartbeat.start();

    runtime.start();

    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Completed, 400);
    QVERIFY2(heartbeatCount >= 5, "delayAfterMs 阻塞了运行时所属事件循环。");
}

void ScriptRuntimeTest::actionExecutesOnRouterObjectThread()
{
    QThread actionThread;
    actionThread.start();
    auto *actionRouter = new ActionRouter;
    actionRouter->moveToThread(&actionThread);
    QThread *executionThread = nullptr;
    connect(actionRouter, &ActionRouter::actionLogRequested, actionRouter, [&executionThread]() {
        executionThread = QThread::currentThread();
    }, Qt::DirectConnection);

    ActionRequest request;
    request.action.type = ActionType::Wait;
    request.action.executor = ActionExecutorType::Adb;
    const ActionResult result = actionRouter->execute(request);

    QMetaObject::invokeMethod(actionRouter, [actionRouter]() {
        delete actionRouter;
    }, Qt::BlockingQueuedConnection);
    actionThread.quit();
    QVERIFY(actionThread.wait(1000));
    QVERIFY(result.success);
    QCOMPARE(executionThread, &actionThread);
}

void ScriptRuntimeTest::adbActionExecutesOnDeviceObjectThread()
{
    const QString serial = QStringLiteral("thread-device");
    FrameSnapshotStore::instance().updateFrame(serial, QImage(20, 20, QImage::Format_RGB888));
    QThread deviceThread;
    deviceThread.start();
    auto *device = new ThreadRecordingDevice;
    device->moveToThread(&deviceThread);
    ActionRouter actionRouter([device](const QString &requestedSerial) {
        return requestedSerial == QStringLiteral("thread-device")
            ? QPointer<qsc::IDevice>(device)
            : QPointer<qsc::IDevice>();
    });
    ActionRequest request;
    request.serial = serial;
    request.action.type = ActionType::Click;
    request.action.executor = ActionExecutorType::Adb;
    request.action.to = QPoint(4, 6);

    const ActionResult result = actionRouter.execute(request);

    QVERIFY2(result.success, qPrintable(result.message));
    const QList<QThread *> eventThreads = device->mouseEventThreads();
    QCOMPARE(eventThreads.size(), 2);
    for (QThread *eventThread : eventThreads) {
        QCOMPARE(eventThread, &deviceThread);
    }
    QMetaObject::invokeMethod(device, [device]() {
        delete device;
    }, Qt::BlockingQueuedConnection);
    deviceThread.quit();
    QVERIFY(deviceThread.wait(1000));
}

void ScriptRuntimeTest::adbSwipeAsyncDoesNotBlockEventLoop()
{
    ThreadRecordingDevice device;
    const QString serial = device.getSerial();
    QImage frame(100, 200, QImage::Format_RGB888);
    frame.fill(Qt::black);
    FrameSnapshotStore::instance().updateFrame(serial, frame);
    ActionRouter router([&device, &serial](const QString &requestedSerial) {
        return requestedSerial == serial ? QPointer<qsc::IDevice>(&device)
                                         : QPointer<qsc::IDevice>();
    });
    ActionRequest request;
    request.serial = serial;
    request.action.type = ActionType::Swipe;
    request.action.from = QPoint(10, 20);
    request.action.to = QPoint(80, 160);
    request.action.durationMs = 200;
    bool completed = false;
    ActionResult completionResult;
    QElapsedTimer elapsed;
    elapsed.start();

    router.executeAsync(request, this, [&](const ActionResult &result) {
        completionResult = result;
        completed = true;
    });

    QVERIFY2(elapsed.elapsed() < 50, "异步滑动调用阻塞了事件循环。");
    QTRY_VERIFY_WITH_TIMEOUT(completed, 1000);
    QVERIFY(completionResult.success);
    QVERIFY2(elapsed.elapsed() >= 150, "滑动时长未按异步定时序列执行。");
}

void ScriptRuntimeTest::pauseAndStopCancelScheduledProgress()
{
    TeamEventBus eventBus;
    ActionRouter actionRouter;
    TaskScript script = makeScript(QStringLiteral("cancel"), 1);
    ActionSpec action;
    action.type = ActionType::Wait;
    action.durationMs = 0;
    action.delayAfterMs = 120;
    script.steps[0].onFound.actions.append(action);
    DeviceRuntime runtime(1, QStringLiteral("device-1"), script, nullptr, &actionRouter, &eventBus);

    runtime.start();
    QTimer::singleShot(20, &runtime, &DeviceRuntime::pause);
    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Paused, 100);
    QTest::qWait(150);
    QCOMPARE(runtime.taskState(), TaskState::Paused);
    QCOMPARE(runtime.currentStepId(), QStringLiteral("step-1"));

    runtime.resume();
    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Completed, 300);

    runtime.start();
    QTimer::singleShot(20, &runtime, &DeviceRuntime::stop);
    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Idle, 100);
    QTest::qWait(150);
    QCOMPARE(runtime.taskState(), TaskState::Idle);
}

void ScriptRuntimeTest::stopDuringRecognitionDiscardsLateCallback()
{
    const QString serial = QStringLiteral("stop-recognition-device");
    FrameSnapshotStore::instance().updateFrame(serial, QImage(2, 2, QImage::Format_RGB888));
    BlockingVisionEngine visionEngine;
    TeamEventBus eventBus;
    TaskScript script = makeScript(QStringLiteral("stop-recognition"), 1);
    script.steps[0].recognize.type = RecognitionType::FindPic;
    DeviceRuntime runtime(1, serial, script, &visionEngine, nullptr, &eventBus);
    QSignalSpy stateSpy(&runtime, &DeviceRuntime::stateChanged);

    runtime.start();
    QTRY_VERIFY_WITH_TIMEOUT(visionEngine.recognitionStarted.available() > 0, 500);
    visionEngine.recognitionStarted.acquire();
    runtime.stop();
    const qsizetype stateCountAfterStop = stateSpy.count();
    visionEngine.allowCompletion.release();

    QTest::qWait(100);
    QCOMPARE(runtime.taskState(), TaskState::Idle);
    QCOMPARE(stateSpy.count(), stateCountAfterStop);
}

void ScriptRuntimeTest::destructionDuringRecognitionWaitsWithoutLateCallback()
{
    const QString serial = QStringLiteral("destroy-recognition-device");
    FrameSnapshotStore::instance().updateFrame(serial, QImage(2, 2, QImage::Format_RGB888));
    BlockingVisionEngine visionEngine;
    TeamEventBus eventBus;
    TaskScript script = makeScript(QStringLiteral("destroy-recognition"), 1);
    script.steps[0].recognize.type = RecognitionType::FindPic;
    auto *runtime = new DeviceRuntime(1, serial, script, &visionEngine, nullptr, &eventBus);
    QPointer<DeviceRuntime> runtimeGuard(runtime);

    runtime->start();
    QTRY_VERIFY_WITH_TIMEOUT(visionEngine.recognitionStarted.available() > 0, 500);
    visionEngine.recognitionStarted.acquire();
    std::thread releaser([&visionEngine]() {
        QThread::msleep(50);
        visionEngine.allowCompletion.release();
    });
    QElapsedTimer elapsed;
    elapsed.start();

    delete runtime;
    releaser.join();

    QVERIFY(runtimeGuard.isNull());
    QVERIFY2(elapsed.elapsed() < 1000, "运行时析构在识别任务结束后仍未返回。");
    QCoreApplication::processEvents();
}

void ScriptRuntimeTest::slowRecognitionDoesNotBlockEventLoop()
{
    QFETCH(RecognitionType, recognitionType);
    const QString serial = QStringLiteral("slow-device");
    FrameSnapshotStore::instance().updateFrame(serial, QImage(2, 2, QImage::Format_RGB888));
    SlowVisionEngine visionEngine;
    TeamEventBus eventBus;
    TaskScript script = makeScript(QStringLiteral("slow-recognition"), 1);
    script.steps[0].recognize.type = recognitionType;
    DeviceRuntime runtime(1, serial, script, &visionEngine, nullptr, &eventBus);
    int heartbeatCount = 0;
    QTimer heartbeat;
    heartbeat.setInterval(10);
    connect(&heartbeat, &QTimer::timeout, this, [&heartbeatCount]() {
        ++heartbeatCount;
    });
    heartbeat.start();

    runtime.start();

    QTRY_COMPARE_WITH_TIMEOUT(runtime.taskState(), TaskState::Completed, 500);
    QVERIFY2(heartbeatCount >= 5, "FindPic/OCR 识别占用了运行时所属事件循环。");
}

void ScriptRuntimeTest::slowRecognitionDoesNotBlockEventLoop_data()
{
    QTest::addColumn<RecognitionType>("recognitionType");
    QTest::newRow("FindPic") << RecognitionType::FindPic;
    QTest::newRow("OCR") << RecognitionType::Ocr;
}

void ScriptRuntimeTest::ocrWorkerFailuresAreObservable()
{
    const QString python = QStandardPaths::findExecutable(QStringLiteral("python"));
    if (python.isEmpty()) {
        QSKIP("当前环境未找到 python，跳过 OCR worker 进程错误分类测试。");
    }

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    auto writeWorker = [&directory](const QString &name, const QByteArray &body) {
        const QString path = directory.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return QString();
        }
        file.write(body);
        file.close();
        return path;
    };

    OcrWorkerClient client;
    client.setTimeoutMs(60);
    const QImage image(2, 2, QImage::Format_RGB888);
    RecognitionSpec spec;
    spec.type = RecognitionType::Ocr;

    const QString missingWorker = directory.filePath(QStringLiteral("missing-worker.exe"));
    client.setWorkerProgram(missingWorker);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^OCR worker 启动失败，worker：.*missing-worker\\.exe")));
    QVERIFY(!client.recognize(image, spec).found);

    const QString timeoutWorker = writeWorker(QStringLiteral("timeout.py"), "import time\ntime.sleep(1)\n");
    QVERIFY(!timeoutWorker.isEmpty());
    client.setWorkerProgram(timeoutWorker);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^OCR worker 执行超时，worker：.*timeout\\.py")));
    QVERIFY(!client.recognize(image, spec).found);

    const QString nonzeroWorker = writeWorker(QStringLiteral("nonzero.py"), "import sys\nsys.exit(7)\n");
    QVERIFY(!nonzeroWorker.isEmpty());
    client.setWorkerProgram(nonzeroWorker);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^OCR worker 非零退出，worker：.*nonzero\\.py，退出码：7")));
    QVERIFY(!client.recognize(image, spec).found);

    const QString invalidJsonWorker = writeWorker(QStringLiteral("invalid_json.py"), "print('not-json')\n");
    QVERIFY(!invalidJsonWorker.isEmpty());
    client.setWorkerProgram(invalidJsonWorker);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^OCR worker JSON 解析失败，worker：.*invalid_json\\.py")));
    QVERIFY(!client.recognize(image, spec).found);
}

void ScriptRuntimeTest::ocrWorkerCrashIsDistinguishedFromNonzeroExit()
{
    if (QStandardPaths::findExecutable(QStringLiteral("python")).isEmpty()) {
        QSKIP("当前环境未找到 python，跳过 OCR worker 崩溃分类测试。");
    }

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    auto writeWorker = [&directory](const QString &name, const QByteArray &body) {
        const QString path = directory.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return QString();
        }
        file.write(body);
        file.close();
        return path;
    };

    OcrWorkerClient client;
    client.setTimeoutMs(1000);
    QImage image(2, 2, QImage::Format_RGB888);
    image.fill(Qt::black);
    RecognitionSpec spec;
    spec.type = RecognitionType::Ocr;

    const QString crashWorker = writeWorker(QStringLiteral("crash.py"), "import os\nos.abort()\n");
    QVERIFY(!crashWorker.isEmpty());
    client.setWorkerProgram(crashWorker);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^OCR worker 异常崩溃，worker：.*crash\\.py")));
    QVERIFY(!client.recognize(image, spec).found);

    const QString abnormalWorker = writeWorker(QStringLiteral("abnormal.py"), "import sys\nsys.exit(9)\n");
    QVERIFY(!abnormalWorker.isEmpty());
    client.setWorkerProgram(abnormalWorker);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^OCR worker 非零退出，worker：.*abnormal\\.py，退出码：9")));
    QVERIFY(!client.recognize(image, spec).found);
}

void ScriptRuntimeTest::ocrFailureReachesTeamLog_data()
{
    QTest::addColumn<QString>("workerName");
    QTest::addColumn<QByteArray>("workerBody");
    QTest::addColumn<int>("timeoutMs");
    QTest::addColumn<QString>("expectedLog");

    QTest::newRow("启动失败")
        << QStringLiteral("missing-worker.exe") << QByteArray() << 100
        << QStringLiteral("OCR worker 启动失败");
    QTest::newRow("超时")
        << QStringLiteral("timeout.py") << QByteArray("import time\ntime.sleep(1)\n") << 60
        << QStringLiteral("OCR worker 执行超时");
    QTest::newRow("崩溃")
        << QStringLiteral("crash.py") << QByteArray("import os\nos.abort()\n") << 1000
        << QStringLiteral("OCR worker 异常崩溃");
    QTest::newRow("非零退出")
        << QStringLiteral("nonzero.py") << QByteArray("import sys\nsys.exit(7)\n") << 1000
        << QStringLiteral("OCR worker 非零退出");
    QTest::newRow("JSON 错误")
        << QStringLiteral("invalid-json.py") << QByteArray("print('not-json')\n") << 1000
        << QStringLiteral("OCR worker JSON 解析失败");
}

void ScriptRuntimeTest::ocrFailureReachesTeamLog()
{
    QFETCH(QString, workerName);
    QFETCH(QByteArray, workerBody);
    QFETCH(int, timeoutMs);
    QFETCH(QString, expectedLog);
    if (workerName.endsWith(QStringLiteral(".py"))
        && QStandardPaths::findExecutable(QStringLiteral("python")).isEmpty()) {
        QSKIP("当前环境未找到 python，跳过 OCR worker 日志链路测试。");
    }

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString workerPath = directory.filePath(workerName);
    if (!workerBody.isEmpty()) {
        QFile worker(workerPath);
        QVERIFY(worker.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(worker.write(workerBody), workerBody.size());
        worker.close();
    }

    OcrWorkerClient ocrClient;
    ocrClient.setWorkerProgram(workerPath);
    ocrClient.setTimeoutMs(timeoutMs);
    VisionEngine visionEngine(&ocrClient);
    TeamRuntime runtime(&visionEngine, nullptr);
    const QString serial = QStringLiteral("ocr-log-device");
    QImage frame(4, 4, QImage::Format_RGB888);
    frame.fill(Qt::black);
    FrameSnapshotStore::instance().updateFrame(serial, frame);
    TeamConfig team;
    TeamMemberSpec member;
    member.deviceSlot = 1;
    member.script = QStringLiteral("ocr-log-script");
    team.members.append(member);
    TaskScript script = makeScript(QStringLiteral("ocr-log"), 1);
    script.steps[0].recognize.type = RecognitionType::Ocr;
    QMap<QString, TaskScript> scripts;
    scripts.insert(member.script, script);
    runtime.setDeviceSerial(1, serial);
    runtime.configure(team, scripts);
    QSignalSpy teamLogSpy(&runtime, &TeamRuntime::teamLogRequested);

    runtime.startAll();

    QTRY_VERIFY_WITH_TIMEOUT(spyContains(teamLogSpy, expectedLog), 2000);
}

void ScriptRuntimeTest::teamStatusSummaryReflectsRuntimeStateAndRecognition()
{
    FixedResultVisionEngine visionEngine;
    TeamRuntime runtime(&visionEngine, nullptr);
    TeamConfig team;
    TeamMemberSpec member;
    member.deviceSlot = 1;
    member.teamRole = QStringLiteral("队长");
    member.script = QStringLiteral("status-script");
    team.members.append(member);
    TaskScript script = makeScript(QStringLiteral("status"), 1);
    script.steps[0].recognize.type = RecognitionType::FindPic;
    script.steps[0].onFound.setState.roleState = QStringLiteral("moving");
    QMap<QString, TaskScript> scripts;
    scripts.insert(member.script, script);

    runtime.setDeviceSerial(1, QStringLiteral("device-status"));
    runtime.configure(team, scripts);

    QCOMPARE(runtime.runtimeCount(), 1);
    QCOMPARE(runtime.aggregateState(), TaskState::Idle);
    QVERIFY(runtime.deviceStatusText().contains(QStringLiteral("手机 1")));
    QVERIFY(runtime.deviceStatusText().contains(QStringLiteral("device-status")));

    runtime.startAll();

    QTRY_COMPARE_WITH_TIMEOUT(runtime.aggregateState(), TaskState::Completed, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(runtime.deviceStatusText().contains(QStringLiteral("moving")), 1000);
    QVERIFY(runtime.deviceStatusText().contains(QStringLiteral("findPic")));
    QVERIFY(runtime.deviceStatusText().contains(QStringLiteral("0.88")));
    QVERIFY(runtime.deviceStatusText().contains(QStringLiteral("12,34")));
}

void ScriptRuntimeTest::controllerRejectsStartBeforeTeamIsLoaded()
{
    GameScriptController controller;

    controller.start();

    QCOMPARE(controller.statusText(), QStringLiteral("未加载任务方案"));
    QCOMPARE(controller.deviceStatusText(), QStringLiteral("尚未创建手机运行时。"));
    QVERIFY(controller.logText().contains(QStringLiteral("请先选择并加载任务方案")));
}

void ScriptRuntimeTest::controllerDiscoversSelectsAndLoadsTaskPlan()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeControllerTestFile(project.filePath(QStringLiteral("teams/梦幻西游/演示.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "demo",
                              "name": "演示任务",
                              "game": "梦幻西游",
                              "mode": "leaderFollower",
                              "members": [
                                { "deviceSlot": 1, "teamRole": "leader", "script": "演示.json" }
                              ]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("scripts/梦幻西游/演示.json")),
                            QByteArrayLiteral(R"({
                              "schemaVersion": 1,
                              "scriptId": "demo-script",
                              "game": "梦幻西游",
                              "task": "演示任务",
                              "name": "演示",
                              "steps": [{ "id": "wait" }]
                            })"));

    GameScriptController controller(project.path(), nullptr);

    QCOMPARE(controller.taskOptions().size(), 1);
    QCOMPARE(controller.selectedTaskIndex(), 0);
    QVERIFY(controller.selectedTaskSummary().contains(QStringLiteral("演示.json")));
    QVERIFY(!controller.taskLoaded());

    controller.loadSelectedTask();

    QVERIFY(controller.taskLoaded());
    QCOMPARE(controller.currentTaskName(), QStringLiteral("演示任务"));
    QVERIFY(controller.statusText().contains(QStringLiteral("已加载")));
    QVERIFY(controller.logText().contains(QStringLiteral("演示任务")));
}

void ScriptRuntimeTest::controllerClearsLoadedStateWhenSelectedPlanFails()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeControllerTestFile(project.filePath(QStringLiteral("teams/梦幻西游/缺失.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "missing",
                              "name": "缺失任务",
                              "game": "梦幻西游",
                              "mode": "leaderFollower",
                              "members": [
                                { "deviceSlot": 1, "teamRole": "leader", "script": "缺失.json" }
                              ]
                            })"));

    GameScriptController controller(project.path(), nullptr);
    controller.loadSelectedTask();

    QVERIFY(!controller.taskLoaded());
    QCOMPARE(controller.currentTaskName(), QString());
    QVERIFY(controller.statusText().contains(QStringLiteral("加载失败")));
    QVERIFY(controller.logText().contains(QStringLiteral("缺失.json")));
}

void ScriptRuntimeTest::controllerRefreshPreservesSelectedTaskByPath()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeControllerTestFile(project.filePath(QStringLiteral("teams/梦幻西游/B任务.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "task-b",
                              "name": "B任务",
                              "game": "梦幻西游",
                              "mode": "leaderFollower",
                              "members": [
                                { "deviceSlot": 1, "teamRole": "leader", "script": "通用.json" }
                              ]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("teams/梦幻西游/C任务.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "task-c",
                              "name": "C任务",
                              "game": "梦幻西游",
                              "mode": "leaderFollower",
                              "members": [
                                { "deviceSlot": 1, "teamRole": "leader", "script": "通用.json" }
                              ]
                            })"));

    GameScriptController controller(project.path(), nullptr);
    controller.setSelectedTaskIndex(1);
    const QString selectedPath =
        controller.taskOptions().at(1).toMap().value(QStringLiteral("teamPath")).toString();

    writeControllerTestFile(project.filePath(QStringLiteral("teams/梦幻西游/A任务.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "task-a",
                              "name": "A任务",
                              "game": "梦幻西游",
                              "mode": "leaderFollower",
                              "members": [
                                { "deviceSlot": 1, "teamRole": "leader", "script": "通用.json" }
                              ]
                            })"));
    controller.refreshTaskOptions();

    QCOMPARE(controller.taskOptions().size(), 3);
    QCOMPARE(controller.taskOptions()
                 .at(controller.selectedTaskIndex())
                 .toMap()
                 .value(QStringLiteral("teamPath"))
                 .toString(),
             selectedPath);
}

void ScriptRuntimeTest::controllerSelectionDoesNotReplaceLoadedTaskUntilLoad()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeControllerTestFile(project.filePath(QStringLiteral("scripts/梦幻西游/通用.json")),
                            QByteArrayLiteral(R"({
                              "schemaVersion": 1,
                              "scriptId": "shared-script",
                              "game": "梦幻西游",
                              "task": "通用",
                              "name": "通用",
                              "steps": [{ "id": "wait" }]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("teams/梦幻西游/A任务.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "task-a",
                              "name": "A任务",
                              "game": "梦幻西游",
                              "mode": "leaderFollower",
                              "members": [
                                { "deviceSlot": 1, "teamRole": "leader", "script": "通用.json" }
                              ]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("teams/梦幻西游/B任务.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "task-b",
                              "name": "B任务",
                              "game": "梦幻西游",
                              "mode": "leaderFollower",
                              "members": [
                                { "deviceSlot": 1, "teamRole": "leader", "script": "通用.json" }
                              ]
                            })"));

    GameScriptController controller(project.path(), nullptr);
    controller.loadSelectedTask();
    QCOMPARE(controller.currentTaskName(), QStringLiteral("A任务"));

    controller.setSelectedTaskIndex(1);

    QVERIFY(controller.taskLoaded());
    QCOMPARE(controller.currentTaskName(), QStringLiteral("A任务"));
    QVERIFY(controller.selectedTaskSummary().contains(QStringLiteral("通用.json")));

    controller.loadSelectedTask();
    QCOMPARE(controller.currentTaskName(), QStringLiteral("B任务"));
}

QTEST_GUILESS_MAIN(ScriptRuntimeTest)

#include "tst_scriptruntime.moc"
