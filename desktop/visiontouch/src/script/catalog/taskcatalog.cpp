#include "taskcatalog.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <utility>

namespace vt::script {
namespace {

std::runtime_error makeLoadError(const QString &message)
{
    return std::runtime_error(message.toUtf8().constData());
}

bool isPathInside(const QString &path, const QString &root)
{
    const QString normalizedPath = QDir::fromNativeSeparators(QDir::cleanPath(path));
    QString normalizedRoot = QDir::fromNativeSeparators(QDir::cleanPath(root));
    if (!normalizedRoot.endsWith(QLatin1Char('/'))) {
        normalizedRoot.append(QLatin1Char('/'));
    }
#ifdef Q_OS_WIN
    return normalizedPath.startsWith(normalizedRoot, Qt::CaseInsensitive);
#else
    return normalizedPath.startsWith(normalizedRoot, Qt::CaseSensitive);
#endif
}

} // namespace

TaskCatalog::TaskCatalog(QString projectRoot)
    : m_projectRoot(QDir(std::move(projectRoot)).absolutePath())
{
}

QString TaskCatalog::projectRoot() const
{
    return m_projectRoot;
}

QList<TaskOption> TaskCatalog::discover(QStringList *errors) const
{
    QList<TaskOption> options;
    const QString teamsRoot = QDir(m_projectRoot).filePath(QStringLiteral("teams"));
    if (!QDir(teamsRoot).exists()) {
        if (errors != nullptr) {
            errors->append(QStringLiteral("任务方案目录不存在：%1").arg(teamsRoot));
        }
        return options;
    }

    QDirIterator iterator(teamsRoot,
                          QStringList {QStringLiteral("*.json")},
                          QDir::Files,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = QFileInfo(iterator.next()).absoluteFilePath();
        try {
            const TeamConfig team = m_loader.loadTeamConfig(path);
            TaskOption option;
            option.displayName = QStringLiteral("%1 / %2").arg(team.game, team.name);
            option.teamPath = path;
            option.team = team;
            option.summary = buildSummary(team);
            options.append(option);
        } catch (const std::exception &error) {
            if (errors != nullptr) {
                errors->append(QStringLiteral("任务方案解析失败：%1，错误：%2")
                                   .arg(path, QString::fromUtf8(error.what())));
            }
        }
    }

    std::sort(options.begin(), options.end(), [](const TaskOption &left,
                                                 const TaskOption &right) {
        const int nameCompare =
            QString::compare(left.displayName, right.displayName, Qt::CaseSensitive);
        if (nameCompare != 0) {
            return nameCompare < 0;
        }
        return QString::compare(left.teamPath, right.teamPath, Qt::CaseSensitive) < 0;
    });
    return options;
}

LoadedTaskPlan TaskCatalog::load(const TaskOption &option) const
{
    LoadedTaskPlan plan;
    plan.option = option;

    const QString scriptsRoot =
        QFileInfo(QDir(m_projectRoot).filePath(QStringLiteral("scripts"))).absoluteFilePath();
    const QString gameRoot =
        QFileInfo(QDir(scriptsRoot).filePath(option.team.game)).absoluteFilePath();

    for (const TeamMemberSpec &member : option.team.members) {
        if (QFileInfo(member.script).isAbsolute()) {
            throw makeLoadError(
                QStringLiteral("成员脚本路径不安全：%1，手机槽位 %2，不允许使用绝对路径。")
                    .arg(member.script)
                    .arg(member.deviceSlot));
        }

        const QString scriptPath =
            QFileInfo(QDir(gameRoot).filePath(member.script)).absoluteFilePath();
        if (!isPathInside(gameRoot, scriptsRoot)
            || !isPathInside(scriptPath, gameRoot)) {
            throw makeLoadError(
                QStringLiteral("成员脚本路径越界：%1，手机槽位 %2，解析路径：%3")
                    .arg(member.script)
                    .arg(member.deviceSlot)
                    .arg(scriptPath));
        }

        if (plan.scriptsByName.contains(member.script)) {
            continue;
        }

        try {
            plan.scriptsByName.insert(member.script, m_loader.loadTaskScript(scriptPath));
        } catch (const std::exception &error) {
            throw makeLoadError(
                QStringLiteral("成员脚本加载失败：%1，手机槽位 %2，绝对路径：%3，错误：%4")
                    .arg(member.script)
                    .arg(member.deviceSlot)
                    .arg(scriptPath, QString::fromUtf8(error.what())));
        }
    }

    if (plan.scriptsByName.isEmpty()) {
        throw makeLoadError(
            QStringLiteral("任务方案没有任何可加载脚本：%1").arg(option.teamPath));
    }
    return plan;
}

QString TaskCatalog::buildSummary(const TeamConfig &team)
{
    QStringList lines {
        QStringLiteral("游戏：%1").arg(team.game),
        QStringLiteral("任务：%1").arg(team.name),
    };
    for (const TeamMemberSpec &member : team.members) {
        lines.append(QStringLiteral("手机 %1：%2 → %3")
                         .arg(member.deviceSlot)
                         .arg(member.teamRole, member.script));
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace vt::script
