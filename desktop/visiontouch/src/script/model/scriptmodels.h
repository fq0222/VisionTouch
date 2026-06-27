#pragma once

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>

namespace vt::script {

/**
 * @brief 识别步骤支持的输入类型。
 *
 * 枚举值保持英文，便于与 JSON 配置、脚本计划和后续运行时状态机稳定映射。
 */
enum class RecognitionType { None, FindPic, FindMultiColor, Ocr };

/**
 * @brief 脚本动作类型。
 *
 * 运行时会根据动作类型和执行器类型决定使用 ADB 还是机械臂下发控制命令。
 */
enum class ActionType { Click, DoubleClick, Swipe, Wait };

/**
 * @brief 动作执行通道。
 */
enum class ActionExecutorType { Adb, RobotArm };

/**
 * @brief 任务运行状态。
 */
enum class TaskState { Idle, Running, Paused, WaitingManual, Completed, Failed };

/**
 * @brief 步骤失败后的默认处理策略。
 */
struct FailurePolicy {
    int retry = 1;
    int intervalMs = 500;
    QString thenType = "manualIntervention";
    QString message = "当前步骤识别失败，请人工处理。";
};

/**
 * @brief 多点找色的相对偏移颜色。
 */
struct OffsetColor {
    int dx = 0;
    int dy = 0;
    QString color;
};

/**
 * @brief 单个步骤的识别配置。
 */
struct RecognitionSpec {
    RecognitionType type = RecognitionType::None;
    QRect region;
    QString templatePath;
    int direction = 0;
    double similarity = 0.9;
    QString firstColor;
    QList<OffsetColor> offsetColors;
    QString contains;
    double minConfidence = 0.75;
};

/**
 * @brief 识别成功后执行的动作。
 */
struct ActionSpec {
    ActionType type = ActionType::Click;
    ActionExecutorType executor = ActionExecutorType::Adb;
    QString targetRef = QStringLiteral("$result.center");
    QPoint from = QPoint(-1, -1);
    QPoint to = QPoint(-1, -1);
    int durationMs = 300;
    int delayAfterMs = 0;
};

/**
 * @brief 步骤完成时写入运行时状态的补丁。
 */
struct StatePatch {
    QString roleState;
    bool hasTaskCompleted = false;
    bool taskCompleted = false;
    QMap<QString, QString> vars;
};

/**
 * @brief 步骤分支，描述动作、状态修改和下一步骤。
 */
struct StepBranch {
    QList<ActionSpec> actions;
    StatePatch setState;
    QString next;
};

/**
 * @brief 等待队伍事件的配置。
 */
struct WaitEventSpec {
    QString name;
    int timeoutMs = 0;
};

/**
 * @brief 发布队伍事件的配置。
 */
struct EmitEventSpec {
    QString name;
    QJsonObject payload;
};

/**
 * @brief 脚本步骤定义。
 */
struct ScriptStep {
    QString id;
    QString label;
    RecognitionSpec recognize;
    WaitEventSpec waitEvent;
    EmitEventSpec emitEvent;
    StepBranch onFound;
    FailurePolicy failurePolicy;
    bool hasCustomFailurePolicy = false;
};

/**
 * @brief 脚本支持的分辨率信息。
 */
struct ResolutionSpec {
    QStringList supported;
    QString defaultName = "1080p";
};

/**
 * @brief 单设备任务脚本。
 */
struct TaskScript {
    int schemaVersion = 1;
    QString scriptId;
    QString game;
    QString task;
    QString name;
    ResolutionSpec resolution;
    FailurePolicy defaultFailure;
    QStringList roleStates;
    QStringList taskStates;
    QStringList customRoleStates;
    QList<ScriptStep> steps;
};

/**
 * @brief 队伍中的单个设备配置。
 */
struct TeamMemberSpec {
    int deviceSlot = 1;
    QString teamRole;
    QString script;
};

/**
 * @brief 多设备队伍配置。
 */
struct TeamConfig {
    QString teamId;
    QString name;
    QString game;
    QString mode;
    QList<TeamMemberSpec> members;
    QString waitingManualScope = "device";
};

/**
 * @brief 识别引擎返回的结果。
 */
struct RecognitionResult {
    bool found = false;
    RecognitionType type = RecognitionType::None;
    QPoint point = QPoint(-1, -1);
    QPoint center = QPoint(-1, -1);
    double score = 0.0;
    int costMs = 0;
    QString text;
    QJsonObject raw;
};

QString recognitionTypeName(RecognitionType type);
QString taskStateName(TaskState state);

} // namespace vt::script
