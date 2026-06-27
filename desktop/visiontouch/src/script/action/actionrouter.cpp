#include "actionrouter.h"

#include "../frame/framesnapshotstore.h"

#include <QDebug>
#include <QMetaObject>
#include <QMouseEvent>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <memory>
#include <utility>
#include <vector>

namespace vt::script {
namespace {

struct GestureStep {
    QEvent::Type type = QEvent::None;
    QPoint point;
    int delayBeforeMs = 0;
};

class AsyncGestureState final : public std::enable_shared_from_this<AsyncGestureState>
{
public:
    QPointer<qsc::IDevice> device;
    QSize frameSize;
    std::vector<GestureStep> steps;
    std::function<void(qsc::IDevice *, const GestureStep &, const QSize &)> send;
    std::function<void()> succeed;
    std::function<void()> fail;
    int index = 0;

    void advance()
    {
        if (device.isNull()) {
            fail();
            return;
        }
        if (index >= static_cast<int>(steps.size())) {
            succeed();
            return;
        }

        const GestureStep step = steps.at(static_cast<std::size_t>(index));
        const std::shared_ptr<AsyncGestureState> self = shared_from_this();
        QTimer::singleShot(qMax(0, step.delayBeforeMs), device.data(), [self, step]() {
            if (self->device.isNull()) {
                self->fail();
                return;
            }
            self->send(self->device.data(), step, self->frameSize);
            ++self->index;
            self->advance();
        });
    }
};

QString actionTypeName(ActionType type)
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

bool isValidPoint(const QPoint &point)
{
    return point.x() >= 0 && point.y() >= 0;
}

void sleepIfPositive(int milliseconds)
{
    if (milliseconds > 0) {
        QThread::msleep(static_cast<unsigned long>(milliseconds));
    }
}

} // namespace

AdbTouchExecutor::AdbTouchExecutor(DeviceResolver deviceResolver)
    : m_deviceResolver(std::move(deviceResolver))
{
}

ActionResult AdbTouchExecutor::execute(const ActionRequest &request)
{
    const ActionSpec &action = request.action;
    const QString actionName = actionTypeName(action.type);

    if (action.type == ActionType::Wait) {
        return {true, QStringLiteral("等待动作已完成，耗时：%1ms。").arg(qMax(0, action.durationMs))};
    }

    if (request.serial.isEmpty()) {
        return {false, QStringLiteral("%1动作下发失败：设备序列号为空。").arg(actionName)};
    }

    const QPointer<qsc::IDevice> device = m_deviceResolver ? m_deviceResolver(request.serial)
                                                          : QPointer<qsc::IDevice>();
    if (device.isNull()) {
        return {false, QStringLiteral("%1动作下发失败：找不到设备对象，设备：%2。").arg(actionName, request.serial)};
    }

    const FrameSnapshot snapshot = FrameSnapshotStore::instance().snapshot(request.serial);
    const QSize frameSize = snapshot.frameSize;
    if (!frameSize.isValid()) {
        return {false, QStringLiteral("%1动作下发失败：尚未获取有效画面尺寸，设备：%2。").arg(actionName, request.serial)};
    }

    QThread *deviceThread = device->thread();
    if (deviceThread == nullptr) {
        return {false, QStringLiteral("%1动作下发失败：设备所属线程不可用，设备：%2。").arg(actionName, request.serial)};
    }
    if (QThread::currentThread() == deviceThread) {
        return executeOnDevice(device.data(), request, frameSize);
    }
    if (!deviceThread->isRunning()) {
        return {false, QStringLiteral("%1动作下发失败：设备所属线程未运行，设备：%2。").arg(actionName, request.serial)};
    }

    ActionResult result {
        false,
        QStringLiteral("%1动作下发失败：设备在线程切换期间已销毁，设备：%2。").arg(actionName, request.serial),
    };
    const bool invoked = QMetaObject::invokeMethod(device.data(),
                                                   [this, device, request, frameSize, &result]() {
                                                       if (!device.isNull()) {
                                                           result = executeOnDevice(device.data(), request, frameSize);
                                                       }
                                                   },
                                                   Qt::BlockingQueuedConnection);
    if (!invoked) {
        return {false, QStringLiteral("%1动作下发失败：无法切换到设备所属线程，设备：%2。").arg(actionName, request.serial)};
    }
    return result;
}

ActionResult AdbTouchExecutor::executeOnDevice(qsc::IDevice *device,
                                               const ActionRequest &request,
                                               const QSize &frameSize) const
{
    const ActionSpec &action = request.action;
    const QString actionName = actionTypeName(action.type);
    if (device == nullptr) {
        return {false, QStringLiteral("%1动作下发失败：设备对象已销毁，设备：%2。").arg(actionName, request.serial)};
    }

    if (action.type == ActionType::Click || action.type == ActionType::DoubleClick) {
        const QPoint point = resolvePoint(action, request.lastResult);
        if (!isValidPoint(point)) {
            return {false, QStringLiteral("%1动作下发失败：目标坐标无效，设备：%2。").arg(actionName, request.serial)};
        }

        const int clickCount = action.type == ActionType::DoubleClick ? 2 : 1;
        for (int i = 0; i < clickCount; ++i) {
            sendPointer(device, QEvent::MouseButtonPress, point, frameSize);
            QThread::msleep(30);
            sendPointer(device, QEvent::MouseButtonRelease, point, frameSize);
            if (i + 1 < clickCount) {
                QThread::msleep(80);
            }
        }
        return {true,
                QStringLiteral("%1动作已下发，设备：%2，坐标：%3,%4。")
                    .arg(actionName, request.serial)
                    .arg(point.x())
                    .arg(point.y())};
    }

    if (action.type == ActionType::Swipe) {
        const QPoint from = action.from;
        const QPoint to = action.to;
        if (!isValidPoint(from) || !isValidPoint(to)) {
            return {false, QStringLiteral("滑动动作下发失败：起止坐标无效，设备：%1。").arg(request.serial)};
        }

        constexpr int moveSteps = 9;
        const int durationMs = qMax(0, action.durationMs);
        const int intervalMs = moveSteps > 0 ? durationMs / (moveSteps + 1) : 0;
        sendPointer(device, QEvent::MouseButtonPress, from, frameSize);
        sleepIfPositive(intervalMs);
        for (int step = 1; step <= moveSteps; ++step) {
            const double ratio = static_cast<double>(step) / static_cast<double>(moveSteps + 1);
            const QPoint point(qRound(from.x() + (to.x() - from.x()) * ratio),
                               qRound(from.y() + (to.y() - from.y()) * ratio));
            sendPointer(device, QEvent::MouseMove, point, frameSize);
            sleepIfPositive(intervalMs);
        }
        sendPointer(device, QEvent::MouseButtonRelease, to, frameSize);
        return {true,
                QStringLiteral("滑动动作已下发，设备：%1，起点：%2,%3，终点：%4,%5。")
                    .arg(request.serial)
                    .arg(from.x())
                    .arg(from.y())
                    .arg(to.x())
                    .arg(to.y())};
    }

    return {false, QStringLiteral("%1动作下发失败：暂不支持该动作类型，设备：%2。").arg(actionName, request.serial)};
}

QPoint AdbTouchExecutor::resolvePoint(const ActionSpec &action, const RecognitionResult &result)
{
    if (action.targetRef == QStringLiteral("$result.center") && isValidPoint(result.center)) {
        return result.center;
    }
    if (isValidPoint(action.to)) {
        return action.to;
    }
    return action.from;
}

void AdbTouchExecutor::sendPointer(qsc::IDevice *device,
                                   QEvent::Type type,
                                   const QPoint &point,
                                   const QSize &frameSize)
{
    Qt::MouseButton button = Qt::NoButton;
    Qt::MouseButtons buttons = Qt::NoButton;
    if (type == QEvent::MouseButtonPress) {
        button = Qt::LeftButton;
        buttons = Qt::LeftButton;
    } else if (type == QEvent::MouseMove) {
        buttons = Qt::LeftButton;
    } else if (type == QEvent::MouseButtonRelease) {
        button = Qt::LeftButton;
    }

    const QPointF position(point);
    QMouseEvent event(type, position, position, position, button, buttons, Qt::NoModifier);
    device->mouseEvent(&event, frameSize, frameSize);
}

ActionResult RobotArmExecutor::execute(const ActionRequest &request)
{
    Q_UNUSED(request)
    return {false, QStringLiteral("机械臂执行器尚未配置。")};
}

ActionRouter::ActionRouter(QObject *parent)
    : ActionRouter([](const QString &serial) {
        return qsc::IDeviceManage::getInstance().getDevice(serial);
    },
                   parent)
{
}

ActionRouter::ActionRouter(DeviceResolver deviceResolver, QObject *parent)
    : QObject(parent)
    , m_adbExecutor(std::move(deviceResolver))
{
}

ActionResult ActionRouter::execute(const ActionRequest &request)
{
    if (QThread::currentThread() != thread()) {
        ActionResult result;
        const bool invoked = QMetaObject::invokeMethod(this, [this, request, &result]() {
            result = execute(request);
        }, Qt::BlockingQueuedConnection);
        if (!invoked) {
            result = {false, QStringLiteral("动作执行失败：无法切换到动作路由所属线程。")};
            qWarning().noquote() << QStringLiteral("动作线程派发失败，设备槽位：%1，设备：%2。")
                                        .arg(request.deviceSlot)
                                        .arg(request.serial.isEmpty() ? QStringLiteral("未绑定") : request.serial);
        }
        return result;
    }

    ActionResult result;
    switch (request.action.executor) {
    case ActionExecutorType::Adb:
        result = m_adbExecutor.execute(request);
        break;
    case ActionExecutorType::RobotArm:
        result = m_robotArmExecutor.execute(request);
        break;
    }

    const QString status = result.success ? QStringLiteral("成功") : QStringLiteral("失败");
    emit actionLogRequested(QStringLiteral("动作执行%1：%2").arg(status, result.message));
    return result;
}

void ActionRouter::executeAsync(const ActionRequest &request,
                                QObject *completionContext,
                                ActionCompletion completion)
{
    if (QThread::currentThread() != thread()) {
        const QPointer<ActionRouter> router(this);
        const QPointer<QObject> context(completionContext);
        QMetaObject::invokeMethod(this, [router, request, context, completion = std::move(completion)]() mutable {
            if (!router.isNull()) {
                router->executeAsync(request, context.data(), std::move(completion));
            }
        }, Qt::QueuedConnection);
        return;
    }

    const QPointer<ActionRouter> router(this);
    const QPointer<QObject> context(completionContext);
    const auto finished = std::make_shared<std::atomic_bool>(false);
    const auto finish = [router, context, completion = std::move(completion), finished](ActionResult result) {
        if (finished->exchange(true) || router.isNull()) {
            return;
        }
        QMetaObject::invokeMethod(router.data(), [router, context, completion, result]() mutable {
            if (router.isNull()) {
                return;
            }
            emit router->actionLogRequested(
                QStringLiteral("动作执行%1：%2")
                    .arg(result.success ? QStringLiteral("成功") : QStringLiteral("失败"),
                         result.message));
            if (!context.isNull() && completion) {
                QMetaObject::invokeMethod(context.data(), [completion, result]() mutable {
                    completion(result);
                }, Qt::QueuedConnection);
            }
        }, Qt::QueuedConnection);
    };

    if (request.action.executor == ActionExecutorType::RobotArm) {
        finish(m_robotArmExecutor.execute(request));
        return;
    }
    if (request.action.type == ActionType::Wait) {
        finish({true, QStringLiteral("等待动作已进入异步计时。")});
        return;
    }
    if (request.serial.isEmpty()) {
        finish({false, QStringLiteral("动作下发失败：设备序列号为空。")});
        return;
    }

    const QPointer<qsc::IDevice> device = m_adbExecutor.m_deviceResolver
        ? m_adbExecutor.m_deviceResolver(request.serial)
        : QPointer<qsc::IDevice>();
    if (device.isNull()) {
        finish({false, QStringLiteral("动作下发失败：找不到设备对象，设备：%1。").arg(request.serial)});
        return;
    }

    const QSize frameSize = FrameSnapshotStore::instance().snapshot(request.serial).frameSize;
    if (!frameSize.isValid()) {
        finish({false, QStringLiteral("动作下发失败：尚未获取有效画面尺寸，设备：%1。").arg(request.serial)});
        return;
    }
    QThread *deviceThread = device->thread();
    if (deviceThread == nullptr || !deviceThread->isRunning()) {
        finish({false, QStringLiteral("动作下发失败：设备所属线程未运行，设备：%1。").arg(request.serial)});
        return;
    }

    auto state = std::make_shared<AsyncGestureState>();
    state->device = device;
    state->frameSize = frameSize;
    state->send = [](qsc::IDevice *target, const GestureStep &step, const QSize &size) {
        AdbTouchExecutor::sendPointer(target, step.type, step.point, size);
    };
    const QString actionName = actionTypeName(request.action.type);
    state->succeed = [finish, actionName, request]() mutable {
        finish({true, QStringLiteral("%1动作已下发，设备：%2。").arg(actionName, request.serial)});
    };
    state->fail = [finish, actionName, request]() mutable {
        finish({false,
                QStringLiteral("%1动作下发失败：设备在手势执行期间已断开，设备：%2。")
                    .arg(actionName, request.serial)});
    };

    if (request.action.type == ActionType::Click
        || request.action.type == ActionType::DoubleClick) {
        const QPoint point = AdbTouchExecutor::resolvePoint(request.action, request.lastResult);
        if (!isValidPoint(point)) {
            finish({false, QStringLiteral("%1动作下发失败：目标坐标无效，设备：%2。")
                               .arg(actionName, request.serial)});
            return;
        }
        const int clickCount = request.action.type == ActionType::DoubleClick ? 2 : 1;
        for (int index = 0; index < clickCount; ++index) {
            state->steps.push_back(
                {QEvent::MouseButtonPress, point, index == 0 ? 0 : 80});
            state->steps.push_back({QEvent::MouseButtonRelease, point, 30});
        }
    } else if (request.action.type == ActionType::Swipe) {
        if (!isValidPoint(request.action.from) || !isValidPoint(request.action.to)) {
            finish({false, QStringLiteral("滑动动作下发失败：起止坐标无效，设备：%1。").arg(request.serial)});
            return;
        }
        constexpr int moveSteps = 9;
        const int intervalMs = qMax(0, request.action.durationMs) / (moveSteps + 1);
        state->steps.push_back({QEvent::MouseButtonPress, request.action.from, 0});
        for (int step = 1; step <= moveSteps; ++step) {
            const double ratio = static_cast<double>(step) / static_cast<double>(moveSteps + 1);
            const QPoint point(
                qRound(request.action.from.x()
                       + (request.action.to.x() - request.action.from.x()) * ratio),
                qRound(request.action.from.y()
                       + (request.action.to.y() - request.action.from.y()) * ratio));
            state->steps.push_back({QEvent::MouseMove, point, intervalMs});
        }
        state->steps.push_back({QEvent::MouseButtonRelease, request.action.to, intervalMs});
    } else {
        finish({false, QStringLiteral("动作下发失败：暂不支持该动作类型。")});
        return;
    }

    const std::weak_ptr<AsyncGestureState> weakState(state);
    QObject::connect(device.data(), &QObject::destroyed, this, [weakState]() {
        if (const std::shared_ptr<AsyncGestureState> locked = weakState.lock()) {
            locked->device.clear();
            locked->fail();
        }
    }, Qt::DirectConnection);
    state->advance();
}

} // namespace vt::script
