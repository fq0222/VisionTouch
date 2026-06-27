#pragma once

#include "../model/scriptmodels.h"

#include "QtScrcpyCore.h"

#include <QEvent>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QQueue>
#include <QSize>
#include <QString>

#include <functional>

namespace vt::script {

using DeviceResolver = std::function<QPointer<qsc::IDevice>(const QString &serial)>;

struct ActionRequest {
    int deviceSlot = 1;
    QString serial;
    ActionSpec action;
    RecognitionResult lastResult;
};

struct ActionResult {
    bool success = false;
    QString message;
};

using ActionCompletion = std::function<void(const ActionResult &result)>;

class IActionExecutor
{
public:
    virtual ~IActionExecutor() = default;
    virtual ActionResult execute(const ActionRequest &request) = 0;
};

class AdbTouchExecutor final : public IActionExecutor
{
    friend class ActionRouter;

public:
    explicit AdbTouchExecutor(DeviceResolver deviceResolver);
    ActionResult execute(const ActionRequest &request) override;

private:
    ActionResult executeOnDevice(qsc::IDevice *device,
                                 const ActionRequest &request,
                                 const QSize &frameSize) const;
    static QPoint resolvePoint(const ActionSpec &action, const RecognitionResult &result);
    static void sendPointer(qsc::IDevice *device, QEvent::Type type, const QPoint &point, const QSize &frameSize);

    DeviceResolver m_deviceResolver;
};

class RobotArmExecutor final : public IActionExecutor
{
public:
    ActionResult execute(const ActionRequest &request) override;
};

class ActionRouter : public QObject
{
    Q_OBJECT

public:
    explicit ActionRouter(QObject *parent = nullptr);
    /**
     * @brief 使用指定设备解析器创建动作路由。
     * @param deviceResolver 根据序列号返回弱设备引用，主要用于宿主适配和设备线程测试。
     * @param parent Qt 父对象。
     */
    explicit ActionRouter(DeviceResolver deviceResolver, QObject *parent = nullptr);
    /**
     * @brief 在动作路由所属线程分发动作，并在目标设备所属线程执行 ADB 输入。
     * @param request 动作请求及设备、识别结果上下文。
     * @return 动作执行结果；目标线程无法接收调用时返回中文失败原因。
     *
     * 调用方可位于任意线程。跨线程调用会同步派发到本对象线程，避免 QtScrcpy
     * 设备对象及其输入通道被非所属线程直接访问。
     */
    ActionResult execute(const ActionRequest &request);
    /**
     * @brief 异步执行动作并将结果投递回指定上下文线程。
     * @param request 动作请求。
     * @param completionContext 完成回调所属 QObject；对象销毁后自动放弃回调。
     * @param completion 完成回调。
     *
     * 点击、双击和滑动使用目标设备线程上的定时事件序列，不阻塞 QML 或设备事件循环。
     */
    void executeAsync(const ActionRequest &request,
                      QObject *completionContext,
                      ActionCompletion completion);

signals:
    void actionLogRequested(const QString &message);

private:
    AdbTouchExecutor m_adbExecutor;
    RobotArmExecutor m_robotArmExecutor;
};

} // namespace vt::script
