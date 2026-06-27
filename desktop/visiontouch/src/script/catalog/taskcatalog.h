#pragma once

#include "../model/scriptjsonloader.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace vt::script {

/**
 * @brief 可供界面选择的任务方案。
 */
struct TaskOption {
    QString displayName;
    QString teamPath;
    TeamConfig team;
    QString summary;
};

/**
 * @brief 已完成成员脚本校验的任务执行包。
 */
struct LoadedTaskPlan {
    TaskOption option;
    QMap<QString, TaskScript> scriptsByName;
};

/**
 * @brief 从项目 teams 目录发现任务方案并加载方案引用的脚本。
 */
class TaskCatalog
{
public:
    /**
     * @brief 创建任务方案目录。
     * @param projectRoot 包含 teams 目录的项目根目录。
     */
    explicit TaskCatalog(QString projectRoot);

    /**
     * @brief 返回规范化后的项目根目录。
     * @return 项目根目录的绝对路径。
     */
    QString projectRoot() const;

    /**
     * @brief 递归发现 teams 目录中的 JSON 队伍配置。
     * @param errors 可选的错误列表；目录缺失或单个配置解析失败时追加中文说明。
     * @return 成功解析并按显示名称、配置路径稳定排序的任务方案。
     */
    QList<TaskOption> discover(QStringList *errors = nullptr) const;

    /**
     * @brief 创建所选任务的执行包。
     * @param option 用户选择的任务方案。
     * @return 包含所选方案及按成员脚本文件名去重后的脚本映射。
     * @throws std::runtime_error 成员脚本缺失、解析失败、路径越界或方案没有脚本时抛出。
     */
    LoadedTaskPlan load(const TaskOption &option) const;

private:
    static QString buildSummary(const TeamConfig &team);

    QString m_projectRoot;
    ScriptJsonLoader m_loader;
};

} // namespace vt::script
