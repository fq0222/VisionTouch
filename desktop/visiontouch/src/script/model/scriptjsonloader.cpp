#include "scriptjsonloader.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QtGlobal>

#include <stdexcept>
#include <utility>

namespace vt::script {
namespace {

std::runtime_error makeError(const QString &message)
{
    return std::runtime_error(message.toUtf8().constData());
}

QString requireString(const QJsonObject &object, const QString &key, const QString &field)
{
    const QJsonValue value = object.value(key);
    if (!value.isString() || value.toString().trimmed().isEmpty()) {
        throw makeError(QStringLiteral("字段 %1 必须是非空字符串。").arg(field));
    }
    return value.toString().trimmed();
}

QString optionalString(const QJsonObject &object, const QString &key, const QString &fallback = QString())
{
    const QJsonValue value = object.value(key);
    if (!value.isString()) {
        return fallback;
    }
    return value.toString().trimmed();
}

int optionalInt(const QJsonObject &object, const QString &key, int fallback)
{
    const QJsonValue value = object.value(key);
    if (!value.isDouble()) {
        return fallback;
    }
    return value.toInt();
}

double optionalDouble(const QJsonObject &object, const QString &key, double fallback)
{
    const QJsonValue value = object.value(key);
    if (!value.isDouble()) {
        return fallback;
    }
    return value.toDouble();
}

QStringList parseStringList(const QJsonValue &value, const QString &field)
{
    if (value.isUndefined() || value.isNull()) {
        return {};
    }
    if (!value.isArray()) {
        throw makeError(QStringLiteral("字段 %1 必须是字符串数组。").arg(field));
    }

    QStringList result;
    const QJsonArray values = value.toArray();
    for (int i = 0; i < values.size(); ++i) {
        if (!values.at(i).isString()) {
            throw makeError(QStringLiteral("字段 %1[%2] 必须是字符串。").arg(field).arg(i));
        }
        result.append(values.at(i).toString());
    }
    return result;
}

StatePatch parseStatePatch(const QJsonObject &object, const QString &field)
{
    StatePatch patch;
    patch.roleState = optionalString(object, QStringLiteral("roleState"));
    if (object.contains(QStringLiteral("taskCompleted"))) {
        if (!object.value(QStringLiteral("taskCompleted")).isBool()) {
            throw makeError(QStringLiteral("字段 %1.taskCompleted 必须是布尔值。").arg(field));
        }
        patch.hasTaskCompleted = true;
        patch.taskCompleted = object.value(QStringLiteral("taskCompleted")).toBool();
    }

    const QJsonValue varsValue = object.value(QStringLiteral("vars"));
    if (varsValue.isUndefined() || varsValue.isNull()) {
        return patch;
    }
    if (!varsValue.isObject()) {
        throw makeError(QStringLiteral("字段 %1.vars 必须是对象。").arg(field));
    }

    const QJsonObject vars = varsValue.toObject();
    for (auto it = vars.constBegin(); it != vars.constEnd(); ++it) {
        if (!it.value().isString()) {
            throw makeError(QStringLiteral("字段 %1.vars.%2 必须是字符串。").arg(field, it.key()));
        }
        patch.vars.insert(it.key(), it.value().toString());
    }
    return patch;
}

} // namespace

TaskScript ScriptJsonLoader::loadTaskScript(const QString &path) const
{
    const QJsonObject root = readObjectFile(path);
    if (root.value(QStringLiteral("schemaVersion")).toInt() != 1) {
        throw makeError(QStringLiteral("脚本文件 %1 的 schemaVersion 只支持 1。").arg(path));
    }

    TaskScript script;
    script.schemaVersion = 1;
    script.scriptId = requireString(root, QStringLiteral("scriptId"), QStringLiteral("scriptId"));
    script.game = requireString(root, QStringLiteral("game"), QStringLiteral("game"));
    script.task = requireString(root, QStringLiteral("task"), QStringLiteral("task"));
    script.name = requireString(root, QStringLiteral("name"), QStringLiteral("name"));

    const QJsonObject resolution = root.value(QStringLiteral("resolution")).toObject();
    script.resolution.supported = parseStringList(resolution.value(QStringLiteral("supported")), QStringLiteral("resolution.supported"));
    script.resolution.defaultName = optionalString(resolution, QStringLiteral("default"), QStringLiteral("1080p"));
    if (script.resolution.defaultName.isEmpty()) {
        script.resolution.defaultName = QStringLiteral("1080p");
    }

    script.defaultFailure = parseFailurePolicy(root.value(QStringLiteral("defaultFailure")).toObject(), script.defaultFailure);

    const QJsonObject stateDefinitions = root.value(QStringLiteral("stateDefinitions")).toObject();
    script.roleStates = parseStringList(stateDefinitions.value(QStringLiteral("roleState")), QStringLiteral("stateDefinitions.roleState"));
    script.taskStates = parseStringList(stateDefinitions.value(QStringLiteral("taskState")), QStringLiteral("stateDefinitions.taskState"));
    script.customRoleStates = parseStringList(root.value(QStringLiteral("customRoleStates")), QStringLiteral("customRoleStates"));

    const QJsonValue stepsValue = root.value(QStringLiteral("steps"));
    if (!stepsValue.isArray()) {
        throw makeError(QStringLiteral("脚本文件 %1 缺少 steps 数组。").arg(path));
    }

    QSet<QString> stepIds;
    const QJsonArray steps = stepsValue.toArray();
    for (int i = 0; i < steps.size(); ++i) {
        if (!steps.at(i).isObject()) {
            throw makeError(QStringLiteral("脚本文件 %1 的 steps[%2] 必须是对象。").arg(path).arg(i));
        }
        const QJsonObject stepObject = steps.at(i).toObject();
        ScriptStep step;
        const QString field = QStringLiteral("steps[%1]").arg(i);
        step.id = requireString(stepObject, QStringLiteral("id"), field + QStringLiteral(".id"));
        if (stepIds.contains(step.id)) {
            throw makeError(QStringLiteral("脚本文件 %1 存在重复步骤 id：%2。").arg(path, step.id));
        }
        stepIds.insert(step.id);
        step.label = optionalString(stepObject, QStringLiteral("label"));

        const QJsonValue recognizeValue = stepObject.value(QStringLiteral("recognize"));
        if (recognizeValue.isObject()) {
            const QJsonObject recognize = recognizeValue.toObject();
            step.recognize.type = parseRecognitionType(requireString(recognize, QStringLiteral("type"), field + QStringLiteral(".recognize.type")),
                                                        field + QStringLiteral(".recognize.type"));
            step.recognize.region = parseRegion(recognize.value(QStringLiteral("region")), field + QStringLiteral(".recognize.region"));
            step.recognize.templatePath = optionalString(recognize, QStringLiteral("template"));
            step.recognize.direction = optionalInt(recognize, QStringLiteral("direction"), 0);
            step.recognize.similarity =
                normalizeSimilarity(optionalDouble(recognize,
                                                   QStringLiteral("similarity"),
                                                   step.recognize.similarity));
            step.recognize.firstColor = optionalString(recognize, QStringLiteral("firstColor")).toUpper();
            step.recognize.contains = optionalString(recognize, QStringLiteral("contains"));
            step.recognize.minConfidence =
                normalizeSimilarity(optionalDouble(recognize,
                                                   QStringLiteral("minConfidence"),
                                                   step.recognize.minConfidence));

            const QJsonValue offsetTextValue = recognize.value(QStringLiteral("offsetColorText"));
            if (offsetTextValue.isString()) {
                step.recognize.offsetColors.append(parseOffsetColorText(offsetTextValue.toString()));
            }

            const QJsonValue offsetColorsValue = recognize.value(QStringLiteral("offsetColors"));
            if (offsetColorsValue.isArray()) {
                const QJsonArray colors = offsetColorsValue.toArray();
                for (int j = 0; j < colors.size(); ++j) {
                    if (!colors.at(j).isObject()) {
                        throw makeError(QStringLiteral("字段 %1.recognize.offsetColors[%2] 必须是对象。").arg(field).arg(j));
                    }
                    const QJsonObject colorObject = colors.at(j).toObject();
                    OffsetColor color;
                    color.dx = optionalInt(colorObject, QStringLiteral("dx"), 0);
                    color.dy = optionalInt(colorObject, QStringLiteral("dy"), 0);
                    color.color = requireString(colorObject, QStringLiteral("color"), field + QStringLiteral(".recognize.offsetColors.color")).toUpper();
                    step.recognize.offsetColors.append(color);
                }
            }
        }

        const QJsonValue waitEventValue = stepObject.value(QStringLiteral("waitEvent"));
        if (waitEventValue.isObject()) {
            const QJsonObject waitEvent = waitEventValue.toObject();
            step.waitEvent.name = requireString(waitEvent, QStringLiteral("name"), field + QStringLiteral(".waitEvent.name"));
            step.waitEvent.timeoutMs = optionalInt(waitEvent, QStringLiteral("timeoutMs"), 0);
        }

        const QJsonValue emitEventValue = stepObject.value(QStringLiteral("emitEvent"));
        if (emitEventValue.isObject()) {
            const QJsonObject emitEvent = emitEventValue.toObject();
            step.emitEvent.name = requireString(emitEvent, QStringLiteral("name"), field + QStringLiteral(".emitEvent.name"));
            step.emitEvent.payload = emitEvent.value(QStringLiteral("payload")).toObject();
        }

        const QJsonValue onFoundValue = stepObject.value(QStringLiteral("onFound"));
        if (onFoundValue.isObject()) {
            const QJsonObject onFound = onFoundValue.toObject();
            const QJsonValue actionsValue = onFound.value(QStringLiteral("actions"));
            if (actionsValue.isArray()) {
                const QJsonArray actions = actionsValue.toArray();
                for (int j = 0; j < actions.size(); ++j) {
                    if (!actions.at(j).isObject()) {
                        throw makeError(QStringLiteral("字段 %1.onFound.actions[%2] 必须是对象。").arg(field).arg(j));
                    }
                    const QJsonObject actionObject = actions.at(j).toObject();
                    ActionSpec action;
                    action.type = parseActionType(requireString(actionObject, QStringLiteral("type"), field + QStringLiteral(".onFound.actions.type")),
                                                  field + QStringLiteral(".onFound.actions.type"));
                    action.executor = parseExecutorType(optionalString(actionObject, QStringLiteral("executor"), QStringLiteral("adb")),
                                                        field + QStringLiteral(".onFound.actions.executor"));
                    action.targetRef =
                        optionalString(actionObject, QStringLiteral("target"), action.targetRef);
                    if (actionObject.contains(QStringLiteral("from"))) {
                        action.from = parsePoint(actionObject.value(QStringLiteral("from")),
                                                 field + QStringLiteral(".onFound.actions.from"));
                    }
                    if (actionObject.contains(QStringLiteral("to"))) {
                        action.to = parsePoint(actionObject.value(QStringLiteral("to")),
                                               field + QStringLiteral(".onFound.actions.to"));
                    }
                    action.durationMs =
                        optionalInt(actionObject, QStringLiteral("durationMs"), action.durationMs);
                    action.delayAfterMs =
                        optionalInt(actionObject, QStringLiteral("delayAfterMs"), action.delayAfterMs);
                    if (action.type == ActionType::Swipe
                        && (!actionObject.contains(QStringLiteral("from"))
                            || !actionObject.contains(QStringLiteral("to")))) {
                        throw makeError(
                            QStringLiteral("字段 %1.onFound.actions[%2] 的滑动动作必须同时提供 from 和 to。")
                                .arg(field)
                                .arg(j));
                    }
                    step.onFound.actions.append(action);
                }
            }
            if (onFound.value(QStringLiteral("setState")).isObject()) {
                step.onFound.setState = parseStatePatch(onFound.value(QStringLiteral("setState")).toObject(), field + QStringLiteral(".onFound.setState"));
            }
            step.onFound.next = optionalString(onFound, QStringLiteral("next"));
        }

        const QJsonValue failurePolicyValue = stepObject.value(QStringLiteral("failurePolicy"));
        if (failurePolicyValue.isObject()) {
            step.failurePolicy = parseFailurePolicy(failurePolicyValue.toObject(), script.defaultFailure);
            step.hasCustomFailurePolicy = true;
        } else {
            step.failurePolicy = script.defaultFailure;
        }

        script.steps.append(step);
    }

    for (const ScriptStep &step : std::as_const(script.steps)) {
        if (!step.onFound.next.isEmpty() && !stepIds.contains(step.onFound.next)) {
            throw makeError(QStringLiteral("脚本文件 %1 的步骤 %2 指向不存在的下一步骤：%3。")
                                .arg(path, step.id, step.onFound.next));
        }
    }

    return script;
}

TeamConfig ScriptJsonLoader::loadTeamConfig(const QString &path) const
{
    const QJsonObject root = readObjectFile(path);

    TeamConfig team;
    team.teamId = requireString(root, QStringLiteral("teamId"), QStringLiteral("teamId"));
    team.name = requireString(root, QStringLiteral("name"), QStringLiteral("name"));
    team.game = requireString(root, QStringLiteral("game"), QStringLiteral("game"));
    team.mode = requireString(root, QStringLiteral("mode"), QStringLiteral("mode"));

    const QJsonValue membersValue = root.value(QStringLiteral("members"));
    if (!membersValue.isArray()) {
        throw makeError(QStringLiteral("队伍配置 %1 缺少 members 数组。").arg(path));
    }

    const QJsonArray members = membersValue.toArray();
    for (int i = 0; i < members.size(); ++i) {
        if (!members.at(i).isObject()) {
            throw makeError(QStringLiteral("队伍配置 %1 的 members[%2] 必须是对象。").arg(path).arg(i));
        }
        const QJsonObject memberObject = members.at(i).toObject();
        TeamMemberSpec member;
        member.deviceSlot = optionalInt(memberObject, QStringLiteral("deviceSlot"), 0);
        if (member.deviceSlot < 1 || member.deviceSlot > 5) {
            throw makeError(QStringLiteral("队伍配置 %1 的 members[%2].deviceSlot 必须在 1 到 5 之间。").arg(path).arg(i));
        }
        member.teamRole = requireString(memberObject, QStringLiteral("teamRole"), QStringLiteral("members.teamRole"));
        member.script = requireString(memberObject, QStringLiteral("script"), QStringLiteral("members.script"));
        team.members.append(member);
    }

    const QJsonObject failurePolicy = root.value(QStringLiteral("failurePolicy")).toObject();
    team.waitingManualScope = optionalString(failurePolicy, QStringLiteral("waitingManualScope"), QStringLiteral("device"));
    if (team.waitingManualScope.isEmpty()) {
        team.waitingManualScope = QStringLiteral("device");
    }

    return team;
}

QJsonObject ScriptJsonLoader::readObjectFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        throw makeError(QStringLiteral("无法读取 JSON 文件：%1，错误：%2").arg(path, file.errorString()));
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        throw makeError(QStringLiteral("JSON 文件 %1 解析失败：%2").arg(path, parseError.errorString()));
    }
    if (!document.isObject()) {
        throw makeError(QStringLiteral("JSON 文件 %1 根节点必须是对象。").arg(path));
    }
    return document.object();
}

double ScriptJsonLoader::normalizeSimilarity(double value)
{
    if (value > 1.0) {
        return qBound(0.0, value / 100.0, 1.0);
    }
    return qBound(0.0, value, 1.0);
}

QRect ScriptJsonLoader::parseRegion(const QJsonValue &value, const QString &field)
{
    if (value.isUndefined() || value.isNull()) {
        return {};
    }
    if (!value.isArray() || value.toArray().size() != 4) {
        throw makeError(QStringLiteral("字段 %1 必须是 [x, y, width, height] 数组。").arg(field));
    }
    const QJsonArray region = value.toArray();
    return QRect(region.at(0).toInt(), region.at(1).toInt(), region.at(2).toInt(), region.at(3).toInt());
}

QPoint ScriptJsonLoader::parsePoint(const QJsonValue &value, const QString &field)
{
    if (value.isUndefined() || value.isNull()) {
        return {};
    }
    if (!value.isArray() || value.toArray().size() != 2) {
        throw makeError(QStringLiteral("字段 %1 必须是 [x, y] 数组。").arg(field));
    }
    const QJsonArray point = value.toArray();
    return QPoint(point.at(0).toInt(), point.at(1).toInt());
}

RecognitionType ScriptJsonLoader::parseRecognitionType(const QString &value, const QString &field)
{
    if (value == QStringLiteral("findPic")) {
        return RecognitionType::FindPic;
    }
    if (value == QStringLiteral("findMultiColor")) {
        return RecognitionType::FindMultiColor;
    }
    if (value == QStringLiteral("ocr")) {
        return RecognitionType::Ocr;
    }
    throw makeError(QStringLiteral("字段 %1 的识别类型不支持：%2。").arg(field, value));
}

ActionType ScriptJsonLoader::parseActionType(const QString &value, const QString &field)
{
    if (value == QStringLiteral("click")) {
        return ActionType::Click;
    }
    if (value == QStringLiteral("doubleClick")) {
        return ActionType::DoubleClick;
    }
    if (value == QStringLiteral("swipe")) {
        return ActionType::Swipe;
    }
    if (value == QStringLiteral("wait")) {
        return ActionType::Wait;
    }
    throw makeError(QStringLiteral("字段 %1 的动作类型不支持：%2。").arg(field, value));
}

ActionExecutorType ScriptJsonLoader::parseExecutorType(const QString &value, const QString &field)
{
    if (value == QStringLiteral("adb")) {
        return ActionExecutorType::Adb;
    }
    if (value == QStringLiteral("robotArm")) {
        return ActionExecutorType::RobotArm;
    }
    throw makeError(QStringLiteral("字段 %1 的执行器类型不支持：%2。").arg(field, value));
}

QList<OffsetColor> ScriptJsonLoader::parseOffsetColorText(const QString &value)
{
    QList<OffsetColor> result;
    const QStringList items = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &item : items) {
        const QStringList parts = item.split(QLatin1Char('|'));
        if (parts.size() != 3) {
            throw std::runtime_error(QStringLiteral("多点找色偏移格式错误：%1").arg(item).toStdString());
        }
        OffsetColor color;
        color.dx = parts.at(0).toInt();
        color.dy = parts.at(1).toInt();
        color.color = parts.at(2).trimmed().toUpper();
        result.append(color);
    }
    return result;
}

FailurePolicy ScriptJsonLoader::parseFailurePolicy(const QJsonObject &object, const FailurePolicy &fallback)
{
    FailurePolicy policy = fallback;
    policy.retry = optionalInt(object, QStringLiteral("retry"), policy.retry);
    policy.intervalMs = optionalInt(object, QStringLiteral("intervalMs"), policy.intervalMs);

    const QJsonValue thenValue = object.value(QStringLiteral("then"));
    if (thenValue.isObject()) {
        const QJsonObject thenObject = thenValue.toObject();
        policy.thenType = optionalString(thenObject, QStringLiteral("type"), policy.thenType);
        policy.message = optionalString(thenObject, QStringLiteral("message"), policy.message);
    }

    return policy;
}

} // namespace vt::script
