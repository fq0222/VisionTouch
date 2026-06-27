# 任务方案选择器 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 为脚本控制面板增加可刷新的任务方案选择器，让用户在启动前选择任务、预览手机脚本分配，并明确看到当前已加载任务。

**Architecture:** 新增独立 `TaskCatalog` 负责扫描 `teams/**/*.json`、解析任务方案和加载成员脚本；`GameScriptController` 只负责把目录数据转换为 QML 属性并管理选择、加载和运行状态。QML 使用下拉框选择任务方案，展示所选方案摘要和当前已加载任务，所有运行按钮由真实加载状态控制。

**Tech Stack:** Qt 6.11、C++17、QML/Qt Quick Controls、QDirIterator、QVariantList、QJsonDocument、QtTest、CMake/CTest、PowerShell。

**Design:** `docs/superpowers/specs/2026-06-27-task-plan-selector-design.md`

---

## 约束

- 所有文件使用 UTF-8，新增文档、关键注释和日志使用简体中文。
- 保持现有 Qt 6.11、MinGW、CMake Presets 和 QML 风格。
- 不切换分支，不执行 `git commit` 或 `git push`。
- 本计划只实现“选择任务方案并统一分配手机脚本”，不实现可视化 JSON 编辑器。
- 任务方案来自 `teams/`，成员脚本来自 `scripts/{game}/`。
- 每个生产代码改动必须先有能够正确失败的测试。

## 文件结构

- Create: `desktop/visiontouch/src/script/catalog/taskcatalog.h`
  定义任务方案选项、已加载任务包和目录发现/脚本加载接口。
- Create: `desktop/visiontouch/src/script/catalog/taskcatalog.cpp`
  递归扫描 `teams/`、生成预览摘要，并加载全部成员脚本。
- Create: `desktop/visiontouch/tests/tst_taskcatalog.cpp`
  覆盖目录扫描、排序、无效配置跳过、脚本去重和缺失脚本失败。
- Modify: `desktop/visiontouch/src/script/gamescriptcontroller.h/.cpp`
  暴露任务选项、选择、摘要、当前任务和加载状态，移除硬编码任务加载。
- Modify: `desktop/visiontouch/tests/tst_scriptruntime.cpp`
  覆盖控制器刷新、选择、加载、失败清理和未加载禁止启动。
- Modify: `desktop/visiontouch/qml/Main.qml`
  增加任务方案下拉框、刷新按钮、加载按钮、当前任务和成员脚本摘要。
- Modify: `desktop/visiontouch/CMakeLists.txt`
  编译 `TaskCatalog`，新增 `VisionTouchTaskCatalogTests` 测试目标。
- Modify: `tests/script_framework/test_script_framework_structure.ps1`
  检查任务目录模块、QML 控件和控制器属性。
- Modify: `docs/game-script-editing-guide.md`
  补充任务方案刷新、选择、加载和启动流程。

## Task 1: TaskCatalog 任务方案发现

**Files:**
- Create: `desktop/visiontouch/src/script/catalog/taskcatalog.h`
- Create: `desktop/visiontouch/src/script/catalog/taskcatalog.cpp`
- Create: `desktop/visiontouch/tests/tst_taskcatalog.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 新增目录发现失败测试**

创建 `desktop/visiontouch/tests/tst_taskcatalog.cpp`，先只包含发现测试：

```cpp
#include "../src/script/catalog/taskcatalog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using namespace vt::script;

namespace {

void writeUtf8File(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate),
             qPrintable(QStringLiteral("无法写入测试文件：%1").arg(path)));
    QCOMPARE(file.write(content), content.size());
}

QByteArray teamJson(const QByteArray &teamId,
                    const QByteArray &name,
                    const QByteArray &game,
                    const QByteArray &script)
{
    return QByteArrayLiteral(R"({
        "teamId": ")") + teamId + QByteArrayLiteral(R"(",
        "name": ")") + name + QByteArrayLiteral(R"(",
        "game": ")") + game + QByteArrayLiteral(R"(",
        "mode": "leaderFollower",
        "members": [
          { "deviceSlot": 1, "teamRole": "leader", "script": ")")
        + script + QByteArrayLiteral(R"(" }
        ]
    })");
}

class TaskCatalogTest final : public QObject
{
    Q_OBJECT

private slots:
    void discoversNestedTeamsAndSkipsInvalidFiles();
};

void TaskCatalogTest::discoversNestedTeamsAndSkipsInvalidFiles()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeUtf8File(project.filePath(QStringLiteral("teams/梦幻西游/抓鬼.json")),
                  teamJson("ghost", "五开抓鬼", "梦幻西游", "抓鬼_队长.json"));
    writeUtf8File(project.filePath(QStringLiteral("teams/原神/每日.json")),
                  teamJson("daily", "每日委托", "原神", "每日委托.json"));
    writeUtf8File(project.filePath(QStringLiteral("teams/坏配置.json")),
                  QByteArrayLiteral("{ invalid json"));

    TaskCatalog catalog(project.path());
    QStringList errors;
    const QList<TaskOption> options = catalog.discover(&errors);

    QCOMPARE(options.size(), 2);
    QCOMPARE(options.at(0).displayName, QStringLiteral("原神 / 每日委托"));
    QCOMPARE(options.at(1).displayName, QStringLiteral("梦幻西游 / 五开抓鬼"));
    QVERIFY(options.at(1).summary.contains(QStringLiteral("手机 1")));
    QVERIFY(options.at(1).summary.contains(QStringLiteral("抓鬼_队长.json")));
    QCOMPARE(errors.size(), 1);
    QVERIFY(errors.constFirst().contains(QStringLiteral("坏配置.json")));
}

QTEST_GUILESS_MAIN(TaskCatalogTest)

#include "tst_taskcatalog.moc"
```

- [ ] **Step 2: 在 CMake 中增加尚不存在的测试目标**

在 `desktop/visiontouch/CMakeLists.txt` 的 `if(BUILD_TESTING)` 中加入：

```cmake
qt_add_executable(VisionTouchTaskCatalogTests
    tests/tst_taskcatalog.cpp
    src/script/catalog/taskcatalog.cpp
    src/script/catalog/taskcatalog.h
    src/script/model/scriptjsonloader.cpp
    src/script/model/scriptjsonloader.h
    src/script/model/scriptmodels.cpp
    src/script/model/scriptmodels.h
)

target_link_libraries(VisionTouchTaskCatalogTests
    PRIVATE
        Qt6::Test
        Qt6::Core
)

set_target_properties(VisionTouchTaskCatalogTests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    WIN32_EXECUTABLE FALSE
)

add_test(NAME VisionTouchTaskCatalogTests COMMAND VisionTouchTaskCatalogTests)
```

- [ ] **Step 3: 运行配置并确认红测**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
```

Expected: FAIL，提示缺少 `src/script/catalog/taskcatalog.cpp` 或 `taskcatalog.h`。

- [ ] **Step 4: 定义 TaskCatalog 接口**

创建 `desktop/visiontouch/src/script/catalog/taskcatalog.h`：

```cpp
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
 * @brief 发现任务方案并加载方案引用的脚本文件。
 */
class TaskCatalog
{
public:
    explicit TaskCatalog(QString projectRoot);

    QString projectRoot() const;
    QList<TaskOption> discover(QStringList *errors = nullptr) const;
    LoadedTaskPlan load(const TaskOption &option) const;

private:
    static QString buildSummary(const TeamConfig &team);

    QString m_projectRoot;
    ScriptJsonLoader m_loader;
};

} // namespace vt::script
```

- [ ] **Step 5: 实现递归发现和稳定排序**

创建 `desktop/visiontouch/src/script/catalog/taskcatalog.cpp`：

```cpp
#include "taskcatalog.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace vt::script {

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

    std::sort(options.begin(), options.end(), [](const TaskOption &left, const TaskOption &right) {
        const int nameCompare =
            left.displayName.compare(right.displayName, Qt::CaseSensitive);
        return nameCompare == 0 ? left.teamPath < right.teamPath : nameCompare < 0;
    });
    return options;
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
```

- [ ] **Step 6: 运行专项测试并确认通过**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug --target VisionTouchTaskCatalogTests
E:\Program\QTCore\Tools\CMake_64\bin\ctest.exe --preset qt-mingw-debug -R VisionTouchTaskCatalogTests --output-on-failure
```

Expected: `VisionTouchTaskCatalogTests` PASS。

- [ ] **Step 7: 检查本任务状态**

Run:

```powershell
git status --short
```

Expected: 只新增 TaskCatalog、测试和对应 CMake 改动；不要 commit。

## Task 2: TaskCatalog 成员脚本加载

**Files:**
- Modify: `desktop/visiontouch/tests/tst_taskcatalog.cpp`
- Modify: `desktop/visiontouch/src/script/catalog/taskcatalog.cpp`

- [ ] **Step 1: 写入成功加载和缺失脚本测试**

在 `TaskCatalogTest` 声明中加入：

```cpp
void loadsEveryUniqueMemberScript();
void rejectsPlanWhenAnyMemberScriptIsMissing();
```

加入测试实现：

```cpp
void TaskCatalogTest::loadsEveryUniqueMemberScript()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeUtf8File(project.filePath(QStringLiteral("teams/梦幻西游/任务.json")),
                  QByteArrayLiteral(R"({
                    "teamId": "demo",
                    "name": "演示任务",
                    "game": "梦幻西游",
                    "mode": "leaderFollower",
                    "members": [
                      { "deviceSlot": 1, "teamRole": "leader", "script": "公共脚本.json" },
                      { "deviceSlot": 2, "teamRole": "member", "script": "公共脚本.json" }
                    ]
                  })"));
    writeUtf8File(project.filePath(QStringLiteral("scripts/梦幻西游/公共脚本.json")),
                  QByteArrayLiteral(R"({
                    "schemaVersion": 1,
                    "scriptId": "common",
                    "game": "梦幻西游",
                    "task": "演示任务",
                    "name": "公共脚本",
                    "steps": [{ "id": "wait" }]
                  })"));

    TaskCatalog catalog(project.path());
    const QList<TaskOption> options = catalog.discover();
    QCOMPARE(options.size(), 1);

    const LoadedTaskPlan plan = catalog.load(options.constFirst());

    QCOMPARE(plan.scriptsByName.size(), 1);
    QVERIFY(plan.scriptsByName.contains(QStringLiteral("公共脚本.json")));
    QCOMPARE(plan.scriptsByName.value(QStringLiteral("公共脚本.json")).scriptId,
             QStringLiteral("common"));
}

void TaskCatalogTest::rejectsPlanWhenAnyMemberScriptIsMissing()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeUtf8File(project.filePath(QStringLiteral("teams/梦幻西游/缺失.json")),
                  teamJson("missing", "缺失脚本", "梦幻西游", "不存在.json"));

    TaskCatalog catalog(project.path());
    const QList<TaskOption> options = catalog.discover();
    QCOMPARE(options.size(), 1);

    bool thrown = false;
    try {
        catalog.load(options.constFirst());
    } catch (const std::runtime_error &error) {
        thrown = true;
        QVERIFY(QString::fromUtf8(error.what()).contains(QStringLiteral("不存在.json")));
        QVERIFY(QString::fromUtf8(error.what()).contains(QStringLiteral("手机槽位：1")));
    }
    QVERIFY(thrown);
}
```

- [ ] **Step 2: 运行测试并确认红测**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug --target VisionTouchTaskCatalogTests
E:\Program\QTCore\Tools\CMake_64\bin\ctest.exe --preset qt-mingw-debug -R VisionTouchTaskCatalogTests --output-on-failure
```

Expected: FAIL，`TaskCatalog::load()` 当前返回空 `scriptsByName` 或链接阶段缺少实现。

- [ ] **Step 3: 实现全部成员脚本加载**

在 `taskcatalog.cpp` 中加入：

```cpp
LoadedTaskPlan TaskCatalog::load(const TaskOption &option) const
{
    LoadedTaskPlan plan;
    plan.option = option;
    const QDir scriptsDir(
        QDir(m_projectRoot).filePath(QStringLiteral("scripts/%1").arg(option.team.game)));

    for (const TeamMemberSpec &member : option.team.members) {
        if (plan.scriptsByName.contains(member.script)) {
            continue;
        }

        const QString scriptPath = QFileInfo(scriptsDir.filePath(member.script)).absoluteFilePath();
        if (!QFileInfo::exists(scriptPath)) {
            throw std::runtime_error(
                QStringLiteral("成员脚本不存在，手机槽位：%1，脚本：%2，路径：%3")
                    .arg(member.deviceSlot)
                    .arg(member.script, scriptPath)
                    .toUtf8()
                    .constData());
        }
        plan.scriptsByName.insert(member.script, m_loader.loadTaskScript(scriptPath));
    }

    if (plan.scriptsByName.isEmpty()) {
        throw std::runtime_error(
            QStringLiteral("任务方案没有可加载的成员脚本：%1")
                .arg(option.teamPath)
                .toUtf8()
                .constData());
    }
    return plan;
}
```

- [ ] **Step 4: 重新运行专项测试**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug --target VisionTouchTaskCatalogTests
E:\Program\QTCore\Tools\CMake_64\bin\ctest.exe --preset qt-mingw-debug -R VisionTouchTaskCatalogTests --output-on-failure
```

Expected: PASS，三个 TaskCatalog 测试全部通过。

## Task 3: GameScriptController 任务选择与加载状态

**Files:**
- Modify: `desktop/visiontouch/src/script/gamescriptcontroller.h`
- Modify: `desktop/visiontouch/src/script/gamescriptcontroller.cpp`
- Modify: `desktop/visiontouch/tests/tst_scriptruntime.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 将 TaskCatalog 加入生产和运行时测试目标**

在 `VisionTouch` 和 `VisionTouchRuntimeTests` 的源文件列表中都加入：

```cmake
src/script/catalog/taskcatalog.cpp
src/script/catalog/taskcatalog.h
```

- [ ] **Step 2: 新增控制器失败测试**

在 `ScriptRuntimeTest` 声明中加入：

```cpp
void controllerDiscoversSelectsAndLoadsTaskPlan();
void controllerClearsLoadedStateWhenSelectedPlanFails();
```

在测试文件的辅助区增加：

```cpp
#include <QDir>
#include <QFileInfo>

void writeControllerTestFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
}
```

加入成功用例：

```cpp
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
```

加入失败清理用例：

```cpp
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
```

- [ ] **Step 3: 运行控制器测试并确认编译失败**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug --target VisionTouchRuntimeTests
```

Expected: FAIL，提示缺少 `taskOptions()`、`selectedTaskIndex()`、`loadSelectedTask()` 等接口。

- [ ] **Step 4: 扩展控制器头文件**

在 `gamescriptcontroller.h` 中：

```cpp
#include "catalog/taskcatalog.h"

#include <QVariantList>
```

删除不再需要的：

```cpp
#include "model/scriptjsonloader.h"
```

新增属性：

```cpp
Q_PROPERTY(QVariantList taskOptions READ taskOptions NOTIFY taskOptionsChanged)
Q_PROPERTY(int selectedTaskIndex READ selectedTaskIndex WRITE setSelectedTaskIndex NOTIFY selectedTaskIndexChanged)
Q_PROPERTY(QString selectedTaskSummary READ selectedTaskSummary NOTIFY selectedTaskSummaryChanged)
Q_PROPERTY(QString currentTaskName READ currentTaskName NOTIFY currentTaskNameChanged)
Q_PROPERTY(bool taskLoaded READ taskLoaded NOTIFY taskLoadedChanged)
```

新增接口：

```cpp
explicit GameScriptController(const QString &projectRoot, QObject *parent);

QVariantList taskOptions() const;
int selectedTaskIndex() const;
void setSelectedTaskIndex(int index);
QString selectedTaskSummary() const;
QString currentTaskName() const;
bool taskLoaded() const;

Q_INVOKABLE void refreshTaskOptions();
Q_INVOKABLE void loadSelectedTask();
```

删除：

```cpp
Q_INVOKABLE void loadDefaultTeam();
```

新增信号：

```cpp
void taskOptionsChanged();
void selectedTaskIndexChanged();
void selectedTaskSummaryChanged();
void currentTaskNameChanged();
void taskLoadedChanged();
```

新增成员：

```cpp
void clearLoadedTask(const QString &statusText);

QString m_statusText;
QStringList m_logs;
vt::script::TeamRuntime m_teamRuntime;
vt::script::TaskCatalog m_taskCatalog;
QList<vt::script::TaskOption> m_taskOptionModels;
QVariantList m_taskOptions;
int m_selectedTaskIndex = -1;
QString m_currentTaskName;
bool m_teamLoaded = false;
```

删除原控制器成员 `vt::script::ScriptJsonLoader m_loader`，脚本和队伍 JSON 统一由
`TaskCatalog` 内部加载。

- [ ] **Step 5: 实现项目根目录定位和构造**

将原 `resolveProjectFile()` 替换为：

```cpp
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
```

构造函数使用委托构造：

```cpp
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
    connect(&m_teamRuntime,
            &vt::script::TeamRuntime::teamLogRequested,
            this,
            &GameScriptController::appendLog);
    connect(&m_teamRuntime,
            &vt::script::TeamRuntime::stateChanged,
            this,
            &GameScriptController::updateStatusFromRuntime);
    refreshTaskOptions();
}
```

- [ ] **Step 6: 实现刷新、选择和 QML 数据转换**

```cpp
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
```

同时实现简单 getter：

```cpp
QVariantList GameScriptController::taskOptions() const { return m_taskOptions; }
int GameScriptController::selectedTaskIndex() const { return m_selectedTaskIndex; }
QString GameScriptController::currentTaskName() const { return m_currentTaskName; }
bool GameScriptController::taskLoaded() const { return m_teamLoaded; }
```

- [ ] **Step 7: 实现加载选中任务**

```cpp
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

        const bool wasLoaded = m_teamLoaded;
        m_teamLoaded = true;
        m_currentTaskName = plan.option.team.name;
        if (!wasLoaded) {
            emit taskLoadedChanged();
        }
        emit currentTaskNameChanged();
        emit deviceStatusTextChanged();
        setStatusText(QStringLiteral("任务已加载：%1").arg(m_currentTaskName));
        appendLog(QStringLiteral("任务方案已加载：%1；成员脚本：\n%2")
                      .arg(m_currentTaskName, plan.option.summary));
    } catch (const std::exception &error) {
        clearLoadedTask(QStringLiteral("任务方案加载失败"));
        appendLog(QStringLiteral("任务方案加载失败：%1")
                      .arg(QString::fromUtf8(error.what())));
    }
}

void GameScriptController::clearLoadedTask(const QString &statusText)
{
    m_teamRuntime.configure(vt::script::TeamConfig(),
                            QMap<QString, vt::script::TaskScript>());
    const bool wasLoaded = m_teamLoaded;
    m_teamLoaded = false;
    m_currentTaskName.clear();
    if (wasLoaded) {
        emit taskLoadedChanged();
    }
    emit currentTaskNameChanged();
    emit deviceStatusTextChanged();
    setStatusText(statusText);
}
```

- [ ] **Step 8: 调整启动日志**

将启动日志改为：

```cpp
appendLog(QStringLiteral("任务启动命令已下发，当前任务：%1。").arg(m_currentTaskName));
```

未加载时状态改为：

```cpp
setStatusText(QStringLiteral("未加载任务方案"));
appendLog(QStringLiteral("任务无法启动：请先选择并加载任务方案。"));
```

- [ ] **Step 9: 运行运行时测试**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug --target VisionTouchRuntimeTests
E:\Program\QTCore\Tools\CMake_64\bin\ctest.exe --preset qt-mingw-debug -R VisionTouchRuntimeTests --output-on-failure
```

Expected: PASS，包括现有运行时测试和两个新控制器测试。

## Task 4: QML 任务方案选择器

**Files:**
- Modify: `desktop/visiontouch/qml/Main.qml`
- Modify: `tests/script_framework/test_script_framework_structure.ps1`

- [ ] **Step 1: 扩展结构检查并确认红测**

在 `$mainQml` 断言后加入：

```powershell
Assert-PathExists 'desktop\visiontouch\src\script\catalog\taskcatalog.h' 'Missing task catalog.'
Assert-Contains $desktopCmake 'script/catalog/taskcatalog\.cpp' 'CMake must compile the task catalog.'
Assert-Contains $mainQml 'taskOptions' 'QML must bind the discovered task options.'
Assert-Contains $mainQml 'selectedTaskIndex' 'QML must bind the selected task index.'
Assert-Contains $mainQml 'selectedTaskSummary' 'QML must show the selected task summary.'
Assert-Contains $mainQml 'currentTaskName' 'QML must show the loaded task name.'
Assert-Contains $mainQml 'loadSelectedTask' 'QML must load the selected task.'
Assert-Contains $mainQml 'refreshTaskOptions' 'QML must refresh task discovery.'
Assert-Contains $mainQml 'taskLoaded' 'QML must disable run controls until a task is loaded.'
```

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，第一条错误是 `QML must bind the discovered task options.`。

- [ ] **Step 2: 将脚本控制区改为任务选择布局**

在“脚本控制”标题下加入任务选择行：

```qml
RowLayout {
    Layout.fillWidth: true
    spacing: window.compactHorizontalSpacing

    ComboBox {
        id: taskPlanCombo

        Layout.fillWidth: true
        Layout.minimumHeight: window.compactControlHeight
        Layout.preferredHeight: window.compactControlHeight
        model: gameScriptController.taskOptions
        textRole: "displayName"
        currentIndex: gameScriptController.selectedTaskIndex
        enabled: count > 0
        font.pixelSize: window.compactControlFontSize
        onActivated: gameScriptController.selectedTaskIndex = currentIndex

        ToolTip.visible: hovered
        ToolTip.text: qsTr("选择要加载的任务方案")
    }

    ToolButton {
        Layout.preferredWidth: window.compactControlHeight
        Layout.preferredHeight: window.compactControlHeight
        text: "\u27F3"
        font.pixelSize: 14
        onClicked: gameScriptController.refreshTaskOptions()

        ToolTip.visible: hovered
        ToolTip.text: qsTr("刷新任务方案")
    }
}
```

- [ ] **Step 3: 替换控制按钮**

将原四列按钮布局改为：

```qml
GridLayout {
    Layout.fillWidth: true
    columns: 4
    columnSpacing: window.compactHorizontalSpacing
    rowSpacing: window.compactVerticalSpacing

    CompactButton {
        Layout.fillWidth: true
        text: qsTr("加载任务")
        enabled: gameScriptController.selectedTaskIndex >= 0
        onClicked: gameScriptController.loadSelectedTask()
    }

    CompactButton {
        Layout.fillWidth: true
        text: qsTr("启动")
        enabled: gameScriptController.taskLoaded
        onClicked: gameScriptController.start()
    }

    CompactButton {
        Layout.fillWidth: true
        text: qsTr("暂停")
        enabled: gameScriptController.taskLoaded
        onClicked: gameScriptController.pause()
    }

    CompactButton {
        Layout.fillWidth: true
        text: qsTr("停止")
        enabled: gameScriptController.taskLoaded
        onClicked: gameScriptController.stop()
    }
}
```

- [ ] **Step 4: 展示当前任务和选择摘要**

在按钮下加入：

```qml
Label {
    Layout.fillWidth: true
    text: gameScriptController.currentTaskName.length > 0
          ? qsTr("当前任务：%1").arg(gameScriptController.currentTaskName)
          : qsTr("当前任务：未加载")
    color: gameScriptController.taskLoaded ? "#166534" : "#6b7280"
    font.pixelSize: 12
    font.bold: gameScriptController.taskLoaded
    elide: Text.ElideRight
}

Label {
    Layout.fillWidth: true
    text: gameScriptController.selectedTaskSummary
    color: "#374151"
    font.pixelSize: 11
    wrapMode: Text.WordWrap
}

Label {
    Layout.fillWidth: true
    Layout.fillHeight: true
    text: gameScriptController.statusText
    color: "#374151"
    font.pixelSize: 12
    wrapMode: Text.WordWrap
    verticalAlignment: Text.AlignTop
}
```

要求：

- 不新增嵌套卡片。
- 控件高度沿用现有紧凑尺寸。
- 摘要过长时由面板自然换行，不覆盖下方状态。
- 刷新按钮必须有 Tooltip。

- [ ] **Step 5: 运行结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: `Game script framework structure check passed.`

- [ ] **Step 6: 编译 QML**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug --target VisionTouch
```

Expected: PASS，QML cache 生成和 `VisionTouch.exe` 链接成功。

## Task 5: 文档与错误场景验收

**Files:**
- Modify: `docs/game-script-editing-guide.md`
- Modify: `desktop/visiontouch/tests/tst_scriptruntime.cpp`

- [ ] **Step 1: 增加刷新后保留选择测试**

在 `ScriptRuntimeTest` 声明中加入：

```cpp
void controllerRefreshPreservesSelectedTaskByPath();
void controllerSelectionDoesNotReplaceLoadedTaskUntilLoad();
```

测试两个方案，先选第二个，再刷新：

```cpp
void ScriptRuntimeTest::controllerRefreshPreservesSelectedTaskByPath()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeControllerTestFile(project.filePath(QStringLiteral("teams/游戏/A.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "a", "name": "任务 A", "game": "游戏",
                              "mode": "single",
                              "members": [{ "deviceSlot": 1, "teamRole": "leader", "script": "A.json" }]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("teams/游戏/B.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "b", "name": "任务 B", "game": "游戏",
                              "mode": "single",
                              "members": [{ "deviceSlot": 1, "teamRole": "leader", "script": "B.json" }]
                            })"));

    GameScriptController controller(project.path(), nullptr);
    QCOMPARE(controller.taskOptions().size(), 2);
    controller.setSelectedTaskIndex(1);
    const QString summaryBefore = controller.selectedTaskSummary();

    controller.refreshTaskOptions();

    QCOMPARE(controller.selectedTaskIndex(), 1);
    QCOMPARE(controller.selectedTaskSummary(), summaryBefore);
}
```

再加入“选择与已加载任务分离”测试：

```cpp
void ScriptRuntimeTest::controllerSelectionDoesNotReplaceLoadedTaskUntilLoad()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeControllerTestFile(project.filePath(QStringLiteral("teams/游戏/A.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "a", "name": "任务 A", "game": "游戏",
                              "mode": "single",
                              "members": [{ "deviceSlot": 1, "teamRole": "leader", "script": "A.json" }]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("teams/游戏/B.json")),
                            QByteArrayLiteral(R"({
                              "teamId": "b", "name": "任务 B", "game": "游戏",
                              "mode": "single",
                              "members": [{ "deviceSlot": 1, "teamRole": "leader", "script": "B.json" }]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("scripts/游戏/A.json")),
                            QByteArrayLiteral(R"({
                              "schemaVersion": 1, "scriptId": "a", "game": "游戏",
                              "task": "任务 A", "name": "A",
                              "steps": [{ "id": "wait" }]
                            })"));
    writeControllerTestFile(project.filePath(QStringLiteral("scripts/游戏/B.json")),
                            QByteArrayLiteral(R"({
                              "schemaVersion": 1, "scriptId": "b", "game": "游戏",
                              "task": "任务 B", "name": "B",
                              "steps": [{ "id": "wait" }]
                            })"));

    GameScriptController controller(project.path(), nullptr);
    controller.loadSelectedTask();
    QCOMPARE(controller.currentTaskName(), QStringLiteral("任务 A"));
    QVERIFY(controller.taskLoaded());

    controller.setSelectedTaskIndex(1);

    QCOMPARE(controller.currentTaskName(), QStringLiteral("任务 A"));
    QVERIFY(controller.selectedTaskSummary().contains(QStringLiteral("任务 B")));
    QVERIFY(controller.taskLoaded());
}
```

- [ ] **Step 2: 运行红测**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug --target VisionTouchRuntimeTests
E:\Program\QTCore\Tools\CMake_64\bin\ctest.exe --preset qt-mingw-debug -R VisionTouchRuntimeTests --output-on-failure
```

Expected: 如果刷新按路径保留选择尚未正确实现则 FAIL；修正 `refreshTaskOptions()` 后 PASS。

- [ ] **Step 3: 补充脚本编辑指南的界面操作**

在 `docs/game-script-editing-guide.md` 的“推荐编辑流程”后加入：

```markdown
## 在界面中选择新任务

1. 将任务脚本保存到 `scripts/{游戏名称}/`。
2. 将任务方案保存到 `teams/{游戏名称}/`。
3. 打开 VisionTouch 的“脚本控制”区域。
4. 点击任务方案右侧的刷新按钮。
5. 在下拉框中选择任务。
6. 核对手机槽位、角色和脚本分配摘要。
7. 点击“加载任务”。
8. 确认界面显示“当前任务：任务名称”后再点击“启动”。

仅修改脚本内容但没有修改任务方案时，也应先停止任务并重新点击“加载任务”，确保运行时读取最新 JSON。
```

- [ ] **Step 4: 验证文档和工作区**

Run:

```powershell
git diff --check
git status --short
```

Expected: 无空白错误；只包含任务方案选择器、既有游戏脚本框架和相关文档改动。

## Task 6: 完整验证

**Files:**
- No production file changes.

- [ ] **Step 1: CMake 配置**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
```

Expected: 输出包含：

```text
Build files have been written to: F:/web-project/VisionTouch/out/build/qt-mingw-debug
```

- [ ] **Step 2: 完整构建**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug
```

Expected: `VisionTouch.exe` 和全部测试目标构建成功。

- [ ] **Step 3: 运行全部 CTest**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\ctest.exe --preset qt-mingw-debug --output-on-failure
```

Expected: `VisionTouchRuntimeTests`、`VisionTouchFrameCollectorTests`、`VisionTouchScriptLoaderTests`、`VisionTouchTaskCatalogTests` 全部通过。

- [ ] **Step 4: 运行结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected:

```text
Game script framework structure check passed.
```

- [ ] **Step 5: 无设备启动冒烟**

Run:

```powershell
$process = Start-Process `
    -FilePath 'out\build\qt-mingw-debug\desktop\visiontouch\VisionTouch.exe' `
    -WorkingDirectory (Get-Location).Path `
    -WindowStyle Hidden `
    -PassThru
Start-Sleep -Seconds 3
$process.Refresh()
if ($process.HasExited) {
    throw "VisionTouch 启动后提前退出，退出码：$($process.ExitCode)"
}
Stop-Process -Id $process.Id
$process.WaitForExit()
```

Expected: 进程 3 秒后仍运行，随后被测试脚本正常清理。

- [ ] **Step 6: 人工界面验收**

检查：

1. 下拉框显示 `梦幻西游 / 五开抓鬼`。
2. 摘要显示手机 1 队长脚本和手机 2 队员脚本。
3. 未加载前“启动/暂停/停止”不可用。
4. 点击“加载任务”后显示 `当前任务：五开抓鬼`。
5. 加载后“启动”可用。
6. 新增一个有效 `teams/**/*.json` 后点击刷新，新任务出现在下拉框。
7. 无效任务 JSON 不进入下拉框，运行日志包含文件路径和错误信息。

- [ ] **Step 7: 最终状态检查**

Run:

```powershell
git diff --check
git status --short
```

Expected: 只保留本任务和之前游戏脚本框架相关改动。不要执行 commit 或 push，等待用户审核。

## 计划自检

- 任务方案发现、排序、错误跳过由 Task 1 覆盖。
- 成员脚本去重加载和缺失失败由 Task 2 覆盖。
- QML 属性、选择、加载、当前任务和失败清理由 Task 3 覆盖。
- 下拉框、刷新、按钮状态和摘要展示由 Task 4 覆盖。
- 刷新保留选择和用户编辑文档由 Task 5 覆盖。
- 配置、构建、全部测试、结构检查和启动冒烟由 Task 6 覆盖。
- 计划不包含 commit、push、分支切换或可视化 JSON 编辑器。
