#pragma once

#include "scriptmodels.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QPoint>
#include <QRect>
#include <QString>

namespace vt::script {

/**
 * @brief 从 JSON 文件加载脚本和队伍配置。
 *
 * 加载器只做结构校验、字段默认值补齐和兼容格式归一化；设备控制、识别执行和事件分发
 * 留给后续运行时模块处理。解析失败会抛出 std::runtime_error，错误消息包含路径或字段上下文。
 */
class ScriptJsonLoader
{
public:
    TaskScript loadTaskScript(const QString &path) const;
    TeamConfig loadTeamConfig(const QString &path) const;

private:
    static QJsonObject readObjectFile(const QString &path);
    static double normalizeSimilarity(double value);
    static QRect parseRegion(const QJsonValue &value, const QString &field);
    static QPoint parsePoint(const QJsonValue &value, const QString &field);
    static RecognitionType parseRecognitionType(const QString &value, const QString &field);
    static ActionType parseActionType(const QString &value, const QString &field);
    static ActionExecutorType parseExecutorType(const QString &value, const QString &field);
    static QList<OffsetColor> parseOffsetColorText(const QString &value);
    static FailurePolicy parseFailurePolicy(const QJsonObject &object, const FailurePolicy &fallback);
};

} // namespace vt::script
