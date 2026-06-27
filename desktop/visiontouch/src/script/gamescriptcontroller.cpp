#include "gamescriptcontroller.h"

#include <QCoreApplication>
#include <QDir>
#include <QMap>
#include <QVariantMap>

#include <exception>
#include <stdexcept>
#include <utility>

namespace {

constexpr int MaxLogLineCount = 200;

QString resolveProjectRoot()
{
    QDir current(QDir::current());
    while (true) {
        if (current.exists(QStringLiteral("teams"))
            && current.exists(QStringLiteral("scripts"))) {
            return current.absolutePath();
        }
        if (!current.cdUp()) {
            break;
        }
    }

    QDir applicationDir(QCoreApplication::applicationDirPath());
    while (true) {
        if (applicationDir.exists(QStringLiteral("teams"))
            && applicationDir.exists(QStringLiteral("scripts"))) {
            return applicationDir.absolutePath();
        }
        if (!applicationDir.cdUp()) {
            break;
        }
    }
    return QDir::currentPath();
}

} // namespace

GameScriptController::GameScriptController(QObject *parent)
    : GameScriptController(resolveProjectRoot(), parent)
{
}

GameScriptController::GameScriptController(const QString &projectRoot, QObject *parent)
    : QObject(parent)
    , m_statusText(QStringLiteral("未加载任务方案"))
    , m_teamRuntime(this)
    , m_taskCatalog(projectRoot)
{
    connect(&m_teamRuntime, &vt::script::TeamRuntime::teamLogRequested, this, &GameScriptController::appendLog);
    connect(&m_teamRuntime,
            &vt::script::TeamRuntime::stateChanged,
            this,
            &GameScriptController::updateStatusFromRuntime);
    refreshTaskOptions();
}

QString GameScriptController::statusText() const
{
    return m_statusText;
}

QString GameScriptController::logText() const
{
    return m_logs.join(QLatin1Char('\n'));
}

QString GameScriptController::deviceStatusText() const
{
    return m_teamRuntime.deviceStatusText();
}

QVariantList GameScriptController::taskOptions() const
{
    return m_taskOptions;
}

int GameScriptController::selectedTaskIndex() const
{
    return m_selectedTaskIndex;
}

void GameScriptController::setSelectedTaskIndex(int index)
{
    const int normalized =
        index >= 0 && index < m_taskOptionModels.size() ? index : -1;
    if (m_selectedTaskIndex == normalized) {
        return;
    }
    m_selectedTaskIndex = normalized;
    emit selectedTaskIndexChanged();
    emit selectedTaskSummaryChanged();
}

QString GameScriptController::selectedTaskSummary() const
{
    return m_selectedTaskIndex >= 0 && m_selectedTaskIndex < m_taskOptionModels.size()
        ? m_taskOptionModels.at(m_selectedTaskIndex).summary
        : QStringLiteral("请选择任务方案。");
}

QString GameScriptController::currentTaskName() const
{
    return m_currentTaskName;
}

bool GameScriptController::taskLoaded() const
{
    return m_teamLoaded;
}

void GameScriptController::refreshTaskOptions()
{
    const QString selectedPath =
        m_selectedTaskIndex >= 0 && m_selectedTaskIndex < m_taskOptionModels.size()
        ? m_taskOptionModels.at(m_selectedTaskIndex).teamPath
        : QString();

    QStringList errors;
    m_taskOptionModels = m_taskCatalog.discover(&errors);
    m_taskOptions.clear();
    for (const vt::script::TaskOption &option : std::as_const(m_taskOptionModels)) {
        QVariantMap item;
        item.insert(QStringLiteral("displayName"), option.displayName);
        item.insert(QStringLiteral("teamPath"), option.teamPath);
        m_taskOptions.append(item);
    }

    int nextIndex = -1;
    for (int index = 0; index < m_taskOptionModels.size(); ++index) {
        if (m_taskOptionModels.at(index).teamPath == selectedPath) {
            nextIndex = index;
            break;
        }
    }
    if (nextIndex < 0 && !m_taskOptionModels.isEmpty()) {
        nextIndex = 0;
    }

    const bool selectionChanged = m_selectedTaskIndex != nextIndex;
    m_selectedTaskIndex = nextIndex;
    emit taskOptionsChanged();
    if (selectionChanged) {
        emit selectedTaskIndexChanged();
    }
    emit selectedTaskSummaryChanged();

    for (const QString &error : errors) {
        appendLog(error);
    }
    if (m_taskOptionModels.isEmpty() && !m_teamLoaded) {
        setStatusText(QStringLiteral("未发现任务方案"));
    }
}

void GameScriptController::loadSelectedTask()
{
    if (m_selectedTaskIndex < 0 || m_selectedTaskIndex >= m_taskOptionModels.size()) {
        clearLoadedTask(QStringLiteral("任务方案加载失败"));
        appendLog(QStringLiteral("任务方案加载失败：请先选择有效任务。"));
        return;
    }

    try {
        const vt::script::LoadedTaskPlan plan =
            m_taskCatalog.load(m_taskOptionModels.at(m_selectedTaskIndex));
        m_teamRuntime.configure(plan.option.team, plan.scriptsByName);
        if (m_teamRuntime.runtimeCount() == 0) {
            throw std::runtime_error("任务方案未创建任何设备运行时。");
        }

        const bool loadedChanged = !m_teamLoaded;
        const bool taskNameChanged = m_currentTaskName != plan.option.team.name;
        m_teamLoaded = true;
        m_currentTaskName = plan.option.team.name;
        if (loadedChanged) {
            emit taskLoadedChanged();
        }
        if (taskNameChanged) {
            emit currentTaskNameChanged();
        }
        setStatusText(QStringLiteral("任务已加载：%1").arg(m_currentTaskName));
        appendLog(QStringLiteral("任务方案已加载：%1；成员脚本：\n%2")
                      .arg(m_currentTaskName, plan.option.summary));
    } catch (const std::exception &error) {
        clearLoadedTask(QStringLiteral("任务方案加载失败"));
        appendLog(QStringLiteral("任务方案加载失败：%1")
                      .arg(QString::fromUtf8(error.what())));
    }
}

void GameScriptController::start()
{
    if (!m_teamLoaded || m_teamRuntime.runtimeCount() == 0) {
        setStatusText(QStringLiteral("未加载任务方案"));
        appendLog(QStringLiteral("任务无法启动：请先选择并加载任务方案。"));
        return;
    }
    m_teamRuntime.startAll();
    appendLog(QStringLiteral("任务启动命令已下发，当前任务：%1。").arg(m_currentTaskName));
}

void GameScriptController::pause()
{
    if (!m_teamLoaded || m_teamRuntime.runtimeCount() == 0) {
        appendLog(QStringLiteral("任务无法暂停：当前没有已加载运行时。"));
        return;
    }
    m_teamRuntime.pauseAll();
    appendLog(QStringLiteral("任务暂停命令已下发，当前任务：%1。").arg(m_currentTaskName));
}

void GameScriptController::stop()
{
    if (!m_teamLoaded || m_teamRuntime.runtimeCount() == 0) {
        appendLog(QStringLiteral("任务无法停止：当前没有已加载运行时。"));
        return;
    }
    m_teamRuntime.stopAll();
    setStatusText(QStringLiteral("脚本已停止"));
    appendLog(QStringLiteral("任务停止命令已下发，当前任务：%1。").arg(m_currentTaskName));
}

void GameScriptController::setDeviceSerial(int deviceSlot, const QString &serial)
{
    m_teamRuntime.setDeviceSerial(deviceSlot, serial);
    appendLog(QStringLiteral("脚本控制器已记录设备绑定，设备槽位：%1，设备：%2。")
                  .arg(deviceSlot)
                  .arg(serial.isEmpty() ? QStringLiteral("未绑定") : serial));
}

void GameScriptController::clearLoadedTask(const QString &statusText)
{
    m_teamRuntime.configure(vt::script::TeamConfig(),
                            QMap<QString, vt::script::TaskScript>());
    const bool loadedChanged = m_teamLoaded;
    const bool taskNameChanged = !m_currentTaskName.isEmpty();
    m_teamLoaded = false;
    m_currentTaskName.clear();
    if (loadedChanged) {
        emit taskLoadedChanged();
    }
    if (taskNameChanged) {
        emit currentTaskNameChanged();
    }
    setStatusText(statusText);
}

void GameScriptController::setStatusText(const QString &statusText)
{
    if (m_statusText == statusText) {
        return;
    }

    m_statusText = statusText;
    emit statusTextChanged();
}

void GameScriptController::appendLog(const QString &message)
{
    m_logs.append(message);
    while (m_logs.size() > MaxLogLineCount) {
        m_logs.removeFirst();
    }
    emit logTextChanged();
}

void GameScriptController::updateStatusFromRuntime()
{
    emit deviceStatusTextChanged();
    if (!m_teamLoaded) {
        return;
    }

    switch (m_teamRuntime.aggregateState()) {
    case vt::script::TaskState::Running:
        setStatusText(QStringLiteral("脚本运行中"));
        break;
    case vt::script::TaskState::Paused:
        setStatusText(QStringLiteral("脚本已暂停"));
        break;
    case vt::script::TaskState::WaitingManual:
        setStatusText(QStringLiteral("有手机等待人工处理"));
        break;
    case vt::script::TaskState::Completed:
        setStatusText(QStringLiteral("脚本已完成"));
        break;
    case vt::script::TaskState::Failed:
        setStatusText(QStringLiteral("脚本运行失败"));
        break;
    case vt::script::TaskState::Idle:
        setStatusText(QStringLiteral("任务已加载：%1").arg(m_currentTaskName));
        break;
    }
}
