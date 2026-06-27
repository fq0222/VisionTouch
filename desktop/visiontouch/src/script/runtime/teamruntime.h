#pragma once

#include "../action/actionrouter.h"
#include "../model/scriptmodels.h"
#include "../ocr/ocrworkerclient.h"
#include "../vision/visionengine.h"
#include "deviceruntime.h"
#include "teameventbus.h"

#include <QMap>
#include <QObject>

#include <deque>
#include <memory>

namespace vt::script {

/**
 * @brief 队伍级脚本运行编排器。
 *
 * TeamRuntime 按 TeamConfig 创建多个 DeviceRuntime，并共享队伍事件总线、动作路由和识别引擎。
 * 当前版本只负责全队启动、暂停和停止；waitingManualScope 仅记录配置，不自动联动暂停其他设备。
 */
class TeamRuntime : public QObject
{
    Q_OBJECT

public:
    explicit TeamRuntime(QObject *parent = nullptr);
    /**
     * @brief 使用外部识别引擎创建队伍运行时。
     * @param visionEngine 识别引擎，调用方必须保证其生命周期覆盖 TeamRuntime。
     * @param parent Qt 父对象。
     *
     * 该入口用于需要统一管理识别引擎生命周期的宿主及并发生命周期测试；
     * 传入空指针时回退到内置识别引擎。
     */
    TeamRuntime(VisionEngine *visionEngine, QObject *parent);
    ~TeamRuntime() override;

    /**
     * @brief 使用队伍配置重建设备运行时。
     * @param teamConfig 队伍成员、模式和人工等待作用域配置。
     * @param scriptsByName 已加载脚本映射，键为 TeamMemberSpec::script 指定的脚本名称。
     *
     * 调用会清理旧运行时并按成员列表重新创建；缺失脚本的成员会写入队伍日志并跳过。
     */
    void configure(const TeamConfig &teamConfig, const QMap<QString, TaskScript> &scriptsByName);
    /**
     * @brief 记录设备槽位绑定的真实设备序列号。
     * @param deviceSlot 队伍成员槽位。
     * @param serial 设备序列号；空值表示后续运行时无绑定设备。
     *
     * 已创建的 DeviceRuntime 会立即更新绑定；未创建的槽位在下一次 configure 时生效。
     */
    void setDeviceSerial(int deviceSlot, const QString &serial);
    /**
     * @brief 获取当前有效设备运行时数量。
     * @return 已成功匹配脚本并创建的运行时数量。
     */
    int runtimeCount() const;
    /**
     * @brief 汇总全队任务状态。
     * @return 按失败、人工等待、运行、暂停、完成、空闲优先级聚合的状态。
     */
    TaskState aggregateState() const;
    /**
     * @brief 生成逐手机状态和最近识别摘要。
     * @return 每台手机一行的中文可读文本。
     */
    QString deviceStatusText() const;

public slots:
    void startAll();
    void pauseAll();
    void stopAll();

signals:
    void teamLogRequested(const QString &message);
    void stateChanged();

private:
    void retireCurrentRuntimes();

    TeamConfig m_teamConfig;
    QMap<int, QString> m_serialBySlot;
    TeamEventBus m_eventBus;
    ActionRouter m_actionRouter;
    OcrWorkerClient m_ocrClient;
    VisionEngine m_defaultVisionEngine;
    VisionEngine *m_visionEngine = nullptr;
    std::deque<std::unique_ptr<DeviceRuntime>> m_runtimes;
};

} // namespace vt::script
