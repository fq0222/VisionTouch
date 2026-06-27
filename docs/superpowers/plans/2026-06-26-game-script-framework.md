# 游戏脚本框架 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在 VisionTouch 中实现完整游戏脚本框架第一版，支持五手机运行时、JSON 任务脚本、队伍配置、区域找图、多点找色、PaddleOCR 外部进程、ADB 动作路由和状态面板。

**Architecture:** 新增 `desktop/visiontouch/src/script/` 作为脚本框架模块，按模型、加载器、帧缓存、识别、动作、运行时、队伍和 QML 门面拆分。识别输入来自 QtScrcpy 帧回调，脚本动作统一进入 `ActionRouter`，每台手机由独立 `DeviceRuntime` 推进，队伍通信只通过 `TeamEventBus` 传递状态事件。

**Tech Stack:** Qt 6.11、C++17、QML/Qt Quick、CMake、QtScrcpyCore、QImage、QJsonDocument/QJsonObject、QThread/QTimer、QProcess、PowerShell 结构检查、PaddleOCR 外部进程。

---

## 约束和交付边界

- 本计划遵守仓库 `AGENTS.md`：所有读写使用 UTF-8，文档、注释、日志使用简体中文。
- 实施阶段不主动 `git commit` 或 `git push`。每个任务末尾只检查 `git status --short`，等待用户明确说“提交代码”。
- 第一版不做可视化脚本编辑器 UI。
- 第一版机械臂只定义执行器接口和不可用提示，不接真实串口协议。
- 第一版 OCR 使用外部进程协议和可运行的模拟 worker；真实 PaddleOCR 运行环境接入放在 OCR 任务中完成。
- 计划中所有坐标均为设备原始帧坐标，不使用 QML 显示坐标。

## 文件结构

- Create: `tests/script_framework/test_script_framework_structure.ps1`
  结构检查脚本，验证模块文件、CMake 接入、QML 入口、样例 JSON 和关键实现模式。
- Modify: `desktop/visiontouch/CMakeLists.txt`
  添加脚本框架 C++ 源文件，补充 `Qt6::Concurrent` 仅在需要时加入；第一版优先用 `QThread` 和 `QTimer`。
- Modify: `desktop/visiontouch/src/main.cpp`
  注册 `GameScriptController` QML 类型。
- Create: `desktop/visiontouch/src/script/model/scriptmodels.h/.cpp`
  定义脚本、步骤、识别、动作、失败策略、队伍、状态、结果等基础模型。
- Create: `desktop/visiontouch/src/script/model/scriptjsonloader.h/.cpp`
  读取任务脚本 JSON、队伍配置 JSON，并做字段校验和相似度归一化。
- Create: `desktop/visiontouch/src/script/frame/framesnapshotstore.h/.cpp`
  保存每台设备最近一帧 RGB 图像、帧尺寸、更新时间和线程安全快照。
- Modify: `desktop/visiontouch/src/screencast/screencastitem.h/.cpp`
  将 YUV 转 RGB 的结果同步写入 `FrameSnapshotStore`，保留原有 UI 绘制行为。
- Create: `desktop/visiontouch/src/script/vision/visionengine.h/.cpp`
  实现 `FindPic`、`FindMultiColor` 和 OCR 调用入口。
- Create: `desktop/visiontouch/src/script/ocr/ocrworkerclient.h/.cpp`
  用 `QProcess` 调用外部 OCR worker，处理超时、崩溃和 JSON 返回。
- Create: `tools/ocr_worker/mock_paddleocr_worker.py`
  第一版可运行的 OCR 模拟 worker，用于本地验证协议。
- Create: `desktop/visiontouch/src/script/action/actionrouter.h/.cpp`
  定义动作执行接口、ADB 执行器、机械臂不可用执行器和动作队列。
- Create: `desktop/visiontouch/src/script/runtime/deviceruntime.h/.cpp`
  每台手机独立脚本运行时，负责步骤推进、失败重试、状态更新和动作调用。
- Create: `desktop/visiontouch/src/script/runtime/teameventbus.h/.cpp`
  队伍事件发布、订阅、等待和超时。
- Create: `desktop/visiontouch/src/script/runtime/teamruntime.h/.cpp`
  根据队伍配置创建多个 `DeviceRuntime`，管理启动、暂停、停止和状态聚合。
- Create: `desktop/visiontouch/src/script/gamescriptcontroller.h/.cpp`
  QML 门面，暴露脚本/队伍加载、启动停止、状态文本和运行日志。
- Modify: `desktop/visiontouch/qml/Main.qml`
  左下接入脚本/队伍控制，右下接入每台手机状态和最近识别结果。
- Create: `scripts/梦幻西游/抓鬼_队长.json`
  第一份样例任务脚本，覆盖 `FindPic`、失败重试和点击动作。
- Create: `scripts/梦幻西游/战斗辅助_队员.json`
  队员辅助样例脚本，覆盖等待队伍事件和战斗状态识别。
- Create: `teams/梦幻西游/五开抓鬼.json`
  样例队伍配置。
- Create: `assets/梦幻西游/1080p/抓鬼/.gitkeep`、`assets/梦幻西游/720p/抓鬼/.gitkeep`
  保留资源目录结构，真实图片素材由后续任务补充。

## Task 1: 结构检查脚本

**Files:**
- Create: `tests/script_framework/test_script_framework_structure.ps1`

- [ ] **Step 1: 新增结构检查脚本**

写入以下 PowerShell 脚本，所有读取使用 UTF-8：

```powershell
param(
    [string]$ProjectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
)

$ErrorActionPreference = 'Stop'

function Read-Utf8File {
    param([Parameter(Mandatory = $true)][string]$Path)
    return Get-Content -LiteralPath (Join-Path $ProjectRoot $Path) -Raw -Encoding UTF8
}

function Assert-Contains {
    param(
        [Parameter(Mandatory = $true)][string]$Text,
        [Parameter(Mandatory = $true)][string]$Pattern,
        [Parameter(Mandatory = $true)][string]$Message
    )
    if ($Text -notmatch $Pattern) {
        throw $Message
    }
}

function Assert-PathExists {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Message
    )
    if (-not (Test-Path -LiteralPath (Join-Path $ProjectRoot $Path))) {
        throw $Message
    }
}

$desktopCmake = Read-Utf8File 'desktop\visiontouch\CMakeLists.txt'
$mainCpp = Read-Utf8File 'desktop\visiontouch\src\main.cpp'
$mainQml = Read-Utf8File 'desktop\visiontouch\qml\Main.qml'

Assert-PathExists 'desktop\visiontouch\src\script\model\scriptmodels.h' 'Missing script model header.'
Assert-PathExists 'desktop\visiontouch\src\script\model\scriptjsonloader.h' 'Missing script JSON loader.'
Assert-PathExists 'desktop\visiontouch\src\script\frame\framesnapshotstore.h' 'Missing frame snapshot store.'
Assert-PathExists 'desktop\visiontouch\src\script\vision\visionengine.h' 'Missing vision engine.'
Assert-PathExists 'desktop\visiontouch\src\script\ocr\ocrworkerclient.h' 'Missing OCR worker client.'
Assert-PathExists 'desktop\visiontouch\src\script\action\actionrouter.h' 'Missing action router.'
Assert-PathExists 'desktop\visiontouch\src\script\runtime\deviceruntime.h' 'Missing device runtime.'
Assert-PathExists 'desktop\visiontouch\src\script\runtime\teameventbus.h' 'Missing team event bus.'
Assert-PathExists 'desktop\visiontouch\src\script\runtime\teamruntime.h' 'Missing team runtime.'
Assert-PathExists 'desktop\visiontouch\src\script\gamescriptcontroller.h' 'Missing game script controller.'
Assert-PathExists 'tools\ocr_worker\mock_paddleocr_worker.py' 'Missing OCR mock worker.'
Assert-PathExists 'scripts\梦幻西游\抓鬼_队长.json' 'Missing leader script sample.'
Assert-PathExists 'scripts\梦幻西游\战斗辅助_队员.json' 'Missing member script sample.'
Assert-PathExists 'teams\梦幻西游\五开抓鬼.json' 'Missing team configuration sample.'

Assert-Contains $desktopCmake 'script/model/scriptmodels\.cpp' 'CMake must compile script models.'
Assert-Contains $desktopCmake 'script/model/scriptjsonloader\.cpp' 'CMake must compile JSON loader.'
Assert-Contains $desktopCmake 'script/frame/framesnapshotstore\.cpp' 'CMake must compile frame snapshot store.'
Assert-Contains $desktopCmake 'script/vision/visionengine\.cpp' 'CMake must compile vision engine.'
Assert-Contains $desktopCmake 'script/ocr/ocrworkerclient\.cpp' 'CMake must compile OCR client.'
Assert-Contains $desktopCmake 'script/action/actionrouter\.cpp' 'CMake must compile action router.'
Assert-Contains $desktopCmake 'script/runtime/deviceruntime\.cpp' 'CMake must compile device runtime.'
Assert-Contains $desktopCmake 'script/runtime/teameventbus\.cpp' 'CMake must compile team event bus.'
Assert-Contains $desktopCmake 'script/runtime/teamruntime\.cpp' 'CMake must compile team runtime.'
Assert-Contains $desktopCmake 'script/gamescriptcontroller\.cpp' 'CMake must compile game script controller.'
Assert-Contains $mainCpp 'qmlRegisterType<GameScriptController>' 'main.cpp must register GameScriptController.'
Assert-Contains $mainQml 'GameScriptController' 'QML must instantiate GameScriptController.'
Assert-Contains $mainQml '脚本控制' 'QML must expose a script control panel.'
Assert-Contains $mainQml '角色状态' 'QML must expose role state text.'

$models = Read-Utf8File 'desktop\visiontouch\src\script\model\scriptmodels.h'
$loader = Read-Utf8File 'desktop\visiontouch\src\script\model\scriptjsonloader.cpp'
$vision = Read-Utf8File 'desktop\visiontouch\src\script\vision\visionengine.cpp'
$runtime = Read-Utf8File 'desktop\visiontouch\src\script\runtime\deviceruntime.cpp'
$events = Read-Utf8File 'desktop\visiontouch\src\script\runtime\teameventbus.cpp'

Assert-Contains $models 'FindPic' 'Models must include FindPic recognition type.'
Assert-Contains $models 'FindMultiColor' 'Models must include FindMultiColor recognition type.'
Assert-Contains $models 'Ocr' 'Models must include OCR recognition type.'
Assert-Contains $models 'manualIntervention' 'Models must include manual intervention failure behavior.'
Assert-Contains $loader 'offsetColorText' 'Loader must accept key-wizard compatible multi-color text.'
Assert-Contains $loader 'normalizeSimilarity' 'Loader must normalize similarity values.'
Assert-Contains $vision 'matchFindPic' 'VisionEngine must implement FindPic.'
Assert-Contains $vision 'matchFindMultiColor' 'VisionEngine must implement FindMultiColor.'
Assert-Contains $runtime 'retryAttempt' 'DeviceRuntime must retry a failed step once.'
Assert-Contains $runtime 'waitingManual' 'DeviceRuntime must enter waitingManual after repeated failure.'
Assert-Contains $events 'leaderEnteredBattle' 'TeamEventBus must include leaderEnteredBattle event.'
Assert-Contains $events 'waitingManual' 'TeamEventBus must include waitingManual event.'

Write-Host 'Game script framework structure check passed.'
```

- [ ] **Step 2: 运行结构检查并确认失败**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，第一条缺失文件错误应类似 `Missing script model header.`。

## Task 2: 基础模型和 JSON 加载器

**Files:**
- Create: `desktop/visiontouch/src/script/model/scriptmodels.h`
- Create: `desktop/visiontouch/src/script/model/scriptmodels.cpp`
- Create: `desktop/visiontouch/src/script/model/scriptjsonloader.h`
- Create: `desktop/visiontouch/src/script/model/scriptjsonloader.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`
- Create: `scripts/梦幻西游/抓鬼_队长.json`
- Create: `scripts/梦幻西游/战斗辅助_队员.json`
- Create: `teams/梦幻西游/五开抓鬼.json`
- Create: `assets/梦幻西游/1080p/抓鬼/.gitkeep`
- Create: `assets/梦幻西游/720p/抓鬼/.gitkeep`

- [ ] **Step 1: 定义脚本模型**

`scriptmodels.h` 定义以下类型和字段，枚举使用英文值，日志和注释使用中文：

```cpp
#pragma once

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>

namespace vt::script {

enum class RecognitionType {
    None,
    FindPic,
    FindMultiColor,
    Ocr,
};

enum class ActionType {
    Click,
    DoubleClick,
    Swipe,
    Wait,
};

enum class ActionExecutorType {
    Adb,
    RobotArm,
};

enum class TaskState {
    Idle,
    Running,
    Paused,
    WaitingManual,
    Completed,
    Failed,
};

struct FailurePolicy {
    int retry = 1;
    int intervalMs = 500;
    QString thenType = QStringLiteral("manualIntervention");
    QString message = QStringLiteral("当前步骤识别失败，请人工处理。");
};

struct OffsetColor {
    int dx = 0;
    int dy = 0;
    QString color;
};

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

struct ActionSpec {
    ActionType type = ActionType::Click;
    ActionExecutorType executor = ActionExecutorType::Adb;
    QString targetRef = QStringLiteral("$result.center");
    QPoint from;
    QPoint to;
    int durationMs = 300;
    int delayAfterMs = 0;
};

struct StatePatch {
    QString roleState;
    bool hasTaskCompleted = false;
    bool taskCompleted = false;
    QMap<QString, QString> vars;
};

struct StepBranch {
    QList<ActionSpec> actions;
    StatePatch setState;
    QString next;
};

struct WaitEventSpec {
    QString name;
    int timeoutMs = 0;
};

struct EmitEventSpec {
    QString name;
    QJsonObject payload;
};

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

struct ResolutionSpec {
    QStringList supported;
    QString defaultName = QStringLiteral("1080p");
};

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

struct TeamMemberSpec {
    int deviceSlot = 1;
    QString teamRole;
    QString script;
};

struct TeamConfig {
    QString teamId;
    QString name;
    QString game;
    QString mode;
    QList<TeamMemberSpec> members;
    QString waitingManualScope = QStringLiteral("device");
};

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
```

- [ ] **Step 2: 实现枚举名称函数**

`scriptmodels.cpp`：

```cpp
#include "scriptmodels.h"

namespace vt::script {

QString recognitionTypeName(RecognitionType type)
{
    switch (type) {
    case RecognitionType::FindPic:
        return QStringLiteral("findPic");
    case RecognitionType::FindMultiColor:
        return QStringLiteral("findMultiColor");
    case RecognitionType::Ocr:
        return QStringLiteral("ocr");
    case RecognitionType::None:
        return QStringLiteral("none");
    }
    return QStringLiteral("none");
}

QString taskStateName(TaskState state)
{
    switch (state) {
    case TaskState::Idle:
        return QStringLiteral("idle");
    case TaskState::Running:
        return QStringLiteral("running");
    case TaskState::Paused:
        return QStringLiteral("paused");
    case TaskState::WaitingManual:
        return QStringLiteral("waitingManual");
    case TaskState::Completed:
        return QStringLiteral("completed");
    case TaskState::Failed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("unknown");
}

} // namespace vt::script
```

- [ ] **Step 3: 定义 JSON 加载器接口**

`scriptjsonloader.h`：

```cpp
#pragma once

#include "scriptmodels.h"

#include <QString>

namespace vt::script {

class ScriptJsonLoader
{
public:
    TaskScript loadTaskScript(const QString &path) const;
    TeamConfig loadTeamConfig(const QString &path) const;

private:
    static QJsonObject readObjectFile(const QString &path);
    static double normalizeSimilarity(double value);
    static QRect parseRegion(const QJsonArray &array, const QString &fieldName);
    static QPoint parsePoint(const QJsonArray &array, const QString &fieldName);
    static RecognitionType parseRecognitionType(const QString &value);
    static ActionType parseActionType(const QString &value);
    static ActionExecutorType parseExecutorType(const QString &value);
    static QList<OffsetColor> parseOffsetColorText(const QString &value);
    static FailurePolicy parseFailurePolicy(const QJsonObject &object, const FailurePolicy &fallback);
};

} // namespace vt::script
```

- [ ] **Step 4: 实现 JSON 加载器关键行为**

`scriptjsonloader.cpp` 必须包含：

```cpp
double ScriptJsonLoader::normalizeSimilarity(double value)
{
    if (value > 1.0) {
        return qBound(0.0, value / 100.0, 1.0);
    }
    return qBound(0.0, value, 1.0);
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
```

同时实现 `loadTaskScript()` 和 `loadTeamConfig()`，要求：

- `schemaVersion` 只接受 `1`。
- 脚本必须有 `scriptId`、`game`、`task`、`name`。
- `resolution.default` 为空时使用 `1080p`。
- `defaultFailure.retry` 默认 `1`，`intervalMs` 默认 `500`。
- 步骤 `id` 不允许为空且不允许重复。
- `recognize.type` 支持 `findPic`、`findMultiColor`、`ocr`。
- `offsetColorText` 和 `offsetColors` 都支持，内部统一写入 `offsetColors`。
- 队伍成员 `deviceSlot` 范围是 `1` 到 `5`。

- [ ] **Step 5: 接入 CMake**

在 `desktop/visiontouch/CMakeLists.txt` 的 `qt_add_executable(VisionTouch` 中加入：

```cmake
    src/script/model/scriptmodels.cpp
    src/script/model/scriptmodels.h
    src/script/model/scriptjsonloader.cpp
    src/script/model/scriptjsonloader.h
```

- [ ] **Step 6: 新增样例 JSON 和资源目录**

`scripts/梦幻西游/抓鬼_队长.json`：

```json
{
  "schemaVersion": 1,
  "scriptId": "mhxy_catch_ghost_leader",
  "game": "梦幻西游",
  "task": "抓鬼",
  "name": "抓鬼_队长",
  "resolution": {
    "supported": ["1080p", "720p"],
    "default": "1080p"
  },
  "defaultFailure": {
    "retry": 1,
    "intervalMs": 500,
    "then": {
      "type": "manualIntervention",
      "message": "当前步骤识别失败，请人工处理。"
    }
  },
  "stateDefinitions": {
    "roleState": ["unknown", "idle", "moving", "dialog", "inBattle", "teamFollowing", "waiting"],
    "taskState": ["idle", "running", "paused", "waitingManual", "completed", "failed"]
  },
  "customRoleStates": ["catchGhostFindingNpc"],
  "steps": [
    {
      "id": "find_task_button",
      "label": "寻找任务按钮",
      "recognize": {
        "type": "findPic",
        "region": [0, 0, 1080, 2400],
        "template": "assets/梦幻西游/1080p/抓鬼/task_button.bmp",
        "direction": 0,
        "similarity": 0.9
      },
      "onFound": {
        "actions": [
          {
            "type": "click",
            "target": "$result.center",
            "executor": "adb",
            "delayAfterMs": 300
          }
        ],
        "setState": {
          "roleState": "moving",
          "taskCompleted": false
        },
        "next": "publish_battle"
      }
    },
    {
      "id": "publish_battle",
      "label": "发布进入战斗事件",
      "emitEvent": {
        "name": "leaderEnteredBattle",
        "payload": {
          "source": "$device.slot"
        }
      }
    }
  ]
}
```

`scripts/梦幻西游/战斗辅助_队员.json`：

```json
{
  "schemaVersion": 1,
  "scriptId": "mhxy_battle_assist_member",
  "game": "梦幻西游",
  "task": "战斗辅助",
  "name": "战斗辅助_队员",
  "resolution": {
    "supported": ["1080p", "720p"],
    "default": "1080p"
  },
  "defaultFailure": {
    "retry": 1,
    "intervalMs": 500,
    "then": {
      "type": "manualIntervention",
      "message": "队员辅助识别失败，请人工处理。"
    }
  },
  "steps": [
    {
      "id": "wait_leader_battle",
      "label": "等待队长进入战斗",
      "waitEvent": {
        "name": "leaderEnteredBattle",
        "timeoutMs": 300000
      },
      "onFound": {
        "next": "detect_battle_ui"
      }
    },
    {
      "id": "detect_battle_ui",
      "label": "检测战斗界面",
      "recognize": {
        "type": "findMultiColor",
        "region": [0, 0, 1080, 2400],
        "firstColor": "FFFFFF",
        "offsetColorText": "2|0|FFFFFF,-6|1|FFFFFF",
        "similarity": 0.95
      },
      "onFound": {
        "setState": {
          "roleState": "inBattle",
          "taskCompleted": false
        }
      }
    }
  ]
}
```

`teams/梦幻西游/五开抓鬼.json`：

```json
{
  "teamId": "mhxy_catch_ghost_team_1",
  "name": "五开抓鬼",
  "game": "梦幻西游",
  "mode": "leaderFollower",
  "members": [
    {
      "deviceSlot": 1,
      "teamRole": "leader",
      "script": "抓鬼_队长.json"
    },
    {
      "deviceSlot": 2,
      "teamRole": "member",
      "script": "战斗辅助_队员.json"
    }
  ],
  "failurePolicy": {
    "waitingManualScope": "device"
  }
}
```

- [ ] **Step 7: 运行结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少后续模块，例如 `Missing frame snapshot store.`。

## Task 3: 帧缓存和投屏帧接入

**Files:**
- Create: `desktop/visiontouch/src/script/frame/framesnapshotstore.h`
- Create: `desktop/visiontouch/src/script/frame/framesnapshotstore.cpp`
- Modify: `desktop/visiontouch/src/screencast/screencastitem.h`
- Modify: `desktop/visiontouch/src/screencast/screencastitem.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 实现 FrameSnapshotStore**

`framesnapshotstore.h`：

```cpp
#pragma once

#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QString>

namespace vt::script {

struct FrameSnapshot {
    QString serial;
    QImage image;
    QSize frameSize;
    QDateTime updatedAt;

    bool isValid() const
    {
        return !serial.isEmpty() && !image.isNull() && frameSize.isValid();
    }
};

class FrameSnapshotStore : public QObject
{
    Q_OBJECT

public:
    static FrameSnapshotStore &instance();

    void updateFrame(const QString &serial, const QImage &image);
    FrameSnapshot snapshot(const QString &serial) const;

signals:
    void frameUpdated(const QString &serial, const QSize &frameSize);

private:
    explicit FrameSnapshotStore(QObject *parent = nullptr);

    mutable QMutex m_mutex;
    QHash<QString, FrameSnapshot> m_snapshots;
};

} // namespace vt::script
```

`framesnapshotstore.cpp`：

```cpp
#include "framesnapshotstore.h"

#include <QMutexLocker>

namespace vt::script {

FrameSnapshotStore &FrameSnapshotStore::instance()
{
    static FrameSnapshotStore store;
    return store;
}

FrameSnapshotStore::FrameSnapshotStore(QObject *parent)
    : QObject(parent)
{
}

void FrameSnapshotStore::updateFrame(const QString &serial, const QImage &image)
{
    if (serial.trimmed().isEmpty() || image.isNull()) {
        return;
    }

    const QImage copy = image.convertToFormat(QImage::Format_RGB888);
    const QSize size = copy.size();
    {
        QMutexLocker locker(&m_mutex);
        FrameSnapshot snapshot;
        snapshot.serial = serial;
        snapshot.image = copy;
        snapshot.frameSize = size;
        snapshot.updatedAt = QDateTime::currentDateTime();
        m_snapshots.insert(serial, snapshot);
    }
    emit frameUpdated(serial, size);
}

FrameSnapshot FrameSnapshotStore::snapshot(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_snapshots.value(serial);
}

} // namespace vt::script
```

- [ ] **Step 2: 接入 ScreenCastItem 帧回调**

在 `screencastitem.cpp` 增加 include：

```cpp
#include "../script/frame/framesnapshotstore.h"
```

在 `ScreenCastItem::onFrame()` 成功生成 `image` 后、加锁更新 `m_frame` 前或后加入：

```cpp
vt::script::FrameSnapshotStore::instance().updateFrame(m_serial, image);
```

要求：当 `m_serial` 为空时 `FrameSnapshotStore` 自行忽略，不影响空状态绘制。

- [ ] **Step 3: 接入 CMake**

在 `qt_add_executable` 添加：

```cmake
    src/script/frame/framesnapshotstore.cpp
    src/script/frame/framesnapshotstore.h
```

- [ ] **Step 4: 运行结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少识别、OCR、动作或运行时模块。

## Task 4: 识别引擎 FindPic 和 FindMultiColor

**Files:**
- Create: `desktop/visiontouch/src/script/vision/visionengine.h`
- Create: `desktop/visiontouch/src/script/vision/visionengine.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 定义 VisionEngine 接口**

`visionengine.h`：

```cpp
#pragma once

#include "../frame/framesnapshotstore.h"
#include "../model/scriptmodels.h"

#include <QImage>
#include <QObject>

namespace vt::script {

class OcrWorkerClient;

class VisionEngine : public QObject
{
    Q_OBJECT

public:
    explicit VisionEngine(OcrWorkerClient *ocrClient, QObject *parent = nullptr);

    RecognitionResult recognize(const FrameSnapshot &snapshot, const RecognitionSpec &spec);
    RecognitionResult matchFindPic(const QImage &frame, const RecognitionSpec &spec);
    RecognitionResult matchFindMultiColor(const QImage &frame, const RecognitionSpec &spec);

private:
    static QColor parseColor(const QString &hexColor);
    static bool colorSimilar(const QColor &actual, const QColor &expected, double similarity);
    static QList<QPoint> orderedScanPoints(const QRect &region, int direction);

    OcrWorkerClient *m_ocrClient = nullptr;
};

} // namespace vt::script
```

- [ ] **Step 2: 实现 FindPic**

`matchFindPic()` 第一版用 `QImage` 像素扫描实现，要求：

- 读取模板路径失败时返回 `found=false`。
- 支持 alpha 通道，模板 alpha 为 0 的像素跳过。
- `direction` 控制扫描顺序。
- 分数为匹配像素比例，达到 `similarity` 返回。
- 返回 `point` 为模板左上角，`center` 为模板中心。

核心代码块：

```cpp
RecognitionResult VisionEngine::matchFindPic(const QImage &frame, const RecognitionSpec &spec)
{
    QElapsedTimer timer;
    timer.start();

    RecognitionResult result;
    result.type = RecognitionType::FindPic;

    const QImage source = frame.convertToFormat(QImage::Format_RGBA8888);
    const QImage templ = QImage(spec.templatePath).convertToFormat(QImage::Format_RGBA8888);
    if (source.isNull() || templ.isNull()) {
        result.costMs = static_cast<int>(timer.elapsed());
        return result;
    }

    const QRect region = spec.region.intersected(source.rect());
    const int maxX = region.right() - templ.width() + 1;
    const int maxY = region.bottom() - templ.height() + 1;
    if (maxX < region.left() || maxY < region.top()) {
        result.costMs = static_cast<int>(timer.elapsed());
        return result;
    }

    QRect scanRegion(region.left(), region.top(), maxX - region.left() + 1, maxY - region.top() + 1);
    for (const QPoint &origin : orderedScanPoints(scanRegion, spec.direction)) {
        int checked = 0;
        int matched = 0;
        for (int y = 0; y < templ.height(); ++y) {
            for (int x = 0; x < templ.width(); ++x) {
                const QColor expected = templ.pixelColor(x, y);
                if (expected.alpha() == 0) {
                    continue;
                }
                ++checked;
                if (colorSimilar(source.pixelColor(origin.x() + x, origin.y() + y), expected, spec.similarity)) {
                    ++matched;
                }
            }
        }
        const double score = checked == 0 ? 0.0 : static_cast<double>(matched) / checked;
        if (score >= spec.similarity) {
            result.found = true;
            result.point = origin;
            result.center = QPoint(origin.x() + templ.width() / 2, origin.y() + templ.height() / 2);
            result.score = score;
            result.costMs = static_cast<int>(timer.elapsed());
            return result;
        }
    }

    result.costMs = static_cast<int>(timer.elapsed());
    return result;
}
```

- [ ] **Step 3: 实现 FindMultiColor**

`matchFindMultiColor()` 要求：

- 在区域内扫描锚点。
- 锚点颜色匹配 `firstColor`。
- 所有偏移点都在帧内且颜色匹配。
- 返回锚点坐标。

核心逻辑：

```cpp
RecognitionResult VisionEngine::matchFindMultiColor(const QImage &frame, const RecognitionSpec &spec)
{
    QElapsedTimer timer;
    timer.start();

    RecognitionResult result;
    result.type = RecognitionType::FindMultiColor;
    const QImage source = frame.convertToFormat(QImage::Format_RGB888);
    const QRect region = spec.region.intersected(source.rect());
    const QColor firstColor = parseColor(spec.firstColor);

    for (int y = region.top(); y <= region.bottom(); ++y) {
        for (int x = region.left(); x <= region.right(); ++x) {
            const QPoint anchor(x, y);
            if (!colorSimilar(source.pixelColor(anchor), firstColor, spec.similarity)) {
                continue;
            }

            bool allMatched = true;
            for (const OffsetColor &offset : spec.offsetColors) {
                const QPoint point(anchor.x() + offset.dx, anchor.y() + offset.dy);
                if (!source.rect().contains(point) || !colorSimilar(source.pixelColor(point), parseColor(offset.color), spec.similarity)) {
                    allMatched = false;
                    break;
                }
            }

            if (allMatched) {
                result.found = true;
                result.point = anchor;
                result.center = anchor;
                result.score = 1.0;
                result.costMs = static_cast<int>(timer.elapsed());
                return result;
            }
        }
    }

    result.costMs = static_cast<int>(timer.elapsed());
    return result;
}
```

- [ ] **Step 4: 实现颜色相似度**

`colorSimilar()` 使用 RGB 每通道容差：

```cpp
bool VisionEngine::colorSimilar(const QColor &actual, const QColor &expected, double similarity)
{
    const int tolerance = qRound((1.0 - qBound(0.0, similarity, 1.0)) * 255.0);
    return qAbs(actual.red() - expected.red()) <= tolerance
        && qAbs(actual.green() - expected.green()) <= tolerance
        && qAbs(actual.blue() - expected.blue()) <= tolerance;
}
```

- [ ] **Step 5: 接入 CMake 并运行结构检查**

加入：

```cmake
    src/script/vision/visionengine.cpp
    src/script/vision/visionengine.h
```

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少 OCR、动作或运行时模块。

## Task 5: OCR Worker 客户端和模拟 Worker

**Files:**
- Create: `desktop/visiontouch/src/script/ocr/ocrworkerclient.h`
- Create: `desktop/visiontouch/src/script/ocr/ocrworkerclient.cpp`
- Create: `tools/ocr_worker/mock_paddleocr_worker.py`
- Modify: `desktop/visiontouch/src/script/vision/visionengine.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 定义 OCR 客户端**

`ocrworkerclient.h`：

```cpp
#pragma once

#include "../model/scriptmodels.h"

#include <QImage>
#include <QObject>
#include <QString>

namespace vt::script {

class OcrWorkerClient : public QObject
{
    Q_OBJECT

public:
    explicit OcrWorkerClient(QObject *parent = nullptr);

    void setWorkerProgram(const QString &program);
    void setTimeoutMs(int timeoutMs);
    RecognitionResult recognize(const QImage &image, const RecognitionSpec &spec);

private:
    QString m_workerProgram;
    int m_timeoutMs = 5000;
};

} // namespace vt::script
```

- [ ] **Step 2: 实现 QProcess 调用**

`ocrworkerclient.cpp` 要求：

- 将裁剪图保存到 `QTemporaryFile`。
- 启动 worker：`python mock_paddleocr_worker.py <imagePath>` 或配置的 worker 程序。
- 超时后 kill worker，返回 `found=false`。
- 解析 stdout JSON：`text`、`score`、`boxes`。
- `contains` 非空时，只有文本包含目标字符串才算 found。

关键返回解析：

```cpp
RecognitionResult result;
result.type = RecognitionType::Ocr;
const QJsonDocument document = QJsonDocument::fromJson(process.readAllStandardOutput(), &error);
if (error.error != QJsonParseError::NoError || !document.isObject()) {
    return result;
}

const QJsonObject object = document.object();
result.text = object.value(QStringLiteral("text")).toString();
result.score = object.value(QStringLiteral("score")).toDouble();
result.raw = object;
result.found = result.score >= spec.minConfidence
    && (spec.contains.isEmpty() || result.text.contains(spec.contains));
```

- [ ] **Step 3: 新增模拟 worker**

`tools/ocr_worker/mock_paddleocr_worker.py`：

```python
import json
import sys


def main() -> int:
    image_path = sys.argv[1] if len(sys.argv) > 1 else ""
    payload = {
        "image": image_path,
        "text": "钟馗让你前往测试坐标",
        "score": 0.91,
        "boxes": []
    }
    print(json.dumps(payload, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

- [ ] **Step 4: VisionEngine 接入 OCR**

`VisionEngine::recognize()`：

```cpp
RecognitionResult VisionEngine::recognize(const FrameSnapshot &snapshot, const RecognitionSpec &spec)
{
    if (!snapshot.isValid()) {
        RecognitionResult result;
        result.type = spec.type;
        return result;
    }

    switch (spec.type) {
    case RecognitionType::FindPic:
        return matchFindPic(snapshot.image, spec);
    case RecognitionType::FindMultiColor:
        return matchFindMultiColor(snapshot.image, spec);
    case RecognitionType::Ocr:
        if (m_ocrClient) {
            const QRect region = spec.region.intersected(snapshot.image.rect());
            return m_ocrClient->recognize(snapshot.image.copy(region), spec);
        }
        break;
    case RecognitionType::None:
        break;
    }

    RecognitionResult result;
    result.type = spec.type;
    return result;
}
```

- [ ] **Step 5: 接入 CMake 和结构检查**

加入：

```cmake
    src/script/ocr/ocrworkerclient.cpp
    src/script/ocr/ocrworkerclient.h
```

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少动作或运行时模块。

## Task 6: 动作路由和 ADB 执行器

**Files:**
- Create: `desktop/visiontouch/src/script/action/actionrouter.h`
- Create: `desktop/visiontouch/src/script/action/actionrouter.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 定义动作路由接口**

`actionrouter.h`：

```cpp
#pragma once

#include "../model/scriptmodels.h"

#include "QtScrcpyCore.h"

#include <QObject>
#include <QQueue>
#include <QString>

namespace vt::script {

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

class IActionExecutor
{
public:
    virtual ~IActionExecutor() = default;
    virtual ActionResult execute(const ActionRequest &request) = 0;
};

class AdbTouchExecutor final : public IActionExecutor
{
public:
    ActionResult execute(const ActionRequest &request) override;

private:
    static QPoint resolvePoint(const ActionSpec &action, const RecognitionResult &result);
    static void sendPointer(qsc::IDevice *device, QEvent::Type type, const QPoint &point, const QSize &frameSize);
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
    ActionResult execute(const ActionRequest &request);

signals:
    void actionLogRequested(const QString &message);

private:
    AdbTouchExecutor m_adbExecutor;
    RobotArmExecutor m_robotArmExecutor;
};

} // namespace vt::script
```

- [ ] **Step 2: 实现 ADB 点击/双击/滑动/等待**

`AdbTouchExecutor::execute()` 要求：

- 通过 `qsc::IDeviceManage::getInstance().getDevice(serial)` 获取设备。
- 没有设备对象时返回失败。
- 点击和双击发送 press/release。
- 滑动发送 press、若干 move、release。
- 等待动作使用 `QThread::msleep()`。
- `RobotArmExecutor` 返回失败消息 `机械臂执行器尚未配置。`。

发送触控事件的 frameSize 使用 `QRect(point, frameSize)` 语义要求的设备尺寸；如果没有帧尺寸，第一版从 `FrameSnapshotStore` 查询当前 serial 的尺寸。

- [ ] **Step 3: 接入 CMake 和结构检查**

加入：

```cmake
    src/script/action/actionrouter.cpp
    src/script/action/actionrouter.h
```

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少运行时和 QML 门面。

## Task 7: 队伍事件总线

**Files:**
- Create: `desktop/visiontouch/src/script/runtime/teameventbus.h`
- Create: `desktop/visiontouch/src/script/runtime/teameventbus.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 定义队伍事件**

`teameventbus.h`：

```cpp
#pragma once

#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>

namespace vt::script {

struct TeamEvent {
    QString name;
    int sourceDeviceSlot = 0;
    QJsonObject payload;
};

class TeamEventBus : public QObject
{
    Q_OBJECT

public:
    explicit TeamEventBus(QObject *parent = nullptr);

    bool isSupportedEvent(const QString &name) const;
    void publish(const TeamEvent &event);
    bool hasEvent(const QString &name) const;
    void clear();

signals:
    void eventPublished(const vt::script::TeamEvent &event);
    void eventLogRequested(const QString &message);

private:
    QSet<QString> m_supportedEvents;
    QSet<QString> m_seenEvents;
    mutable QMutex m_mutex;
};

} // namespace vt::script
```

- [ ] **Step 2: 实现事件支持列表**

`teameventbus.cpp` 构造函数：

```cpp
TeamEventBus::TeamEventBus(QObject *parent)
    : QObject(parent)
    , m_supportedEvents({
          QStringLiteral("leaderEnteredBattle"),
          QStringLiteral("memberEnteredBattle"),
          QStringLiteral("battleEnded"),
          QStringLiteral("memberLost"),
          QStringLiteral("taskCompleted"),
          QStringLiteral("waitingManual"),
      })
{
}
```

`publish()` 不支持的事件写日志并忽略；支持的事件加入 `m_seenEvents` 并发出 `eventPublished`。

- [ ] **Step 3: 接入 CMake 和结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少 `DeviceRuntime`、`TeamRuntime` 或 QML 门面。

## Task 8: DeviceRuntime 脚本运行器

**Files:**
- Create: `desktop/visiontouch/src/script/runtime/deviceruntime.h`
- Create: `desktop/visiontouch/src/script/runtime/deviceruntime.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 定义 DeviceRuntime**

`deviceruntime.h`：

```cpp
#pragma once

#include "../action/actionrouter.h"
#include "../frame/framesnapshotstore.h"
#include "../model/scriptmodels.h"
#include "../vision/visionengine.h"
#include "teameventbus.h"

#include <QObject>
#include <QString>

namespace vt::script {

class DeviceRuntime : public QObject
{
    Q_OBJECT

public:
    DeviceRuntime(int deviceSlot,
                  QString serial,
                  TaskScript script,
                  VisionEngine *visionEngine,
                  ActionRouter *actionRouter,
                  TeamEventBus *eventBus,
                  QObject *parent = nullptr);

    int deviceSlot() const;
    QString currentStepId() const;
    QString roleState() const;
    TaskState taskState() const;

public slots:
    void start();
    void pause();
    void resume();
    void stop();
    void runOneStep();

signals:
    void runtimeLogRequested(const QString &message);
    void stateChanged();

private:
    const ScriptStep *currentStep() const;
    int nextStepIndex(const ScriptStep &step, const QString &explicitNext) const;
    void enterWaitingManual(const ScriptStep &step, const RecognitionResult &result);
    bool executeActions(const QList<ActionSpec> &actions, const RecognitionResult &result);

    int m_deviceSlot = 1;
    QString m_serial;
    TaskScript m_script;
    VisionEngine *m_visionEngine = nullptr;
    ActionRouter *m_actionRouter = nullptr;
    TeamEventBus *m_eventBus = nullptr;
    int m_stepIndex = 0;
    int m_retryAttempt = 0;
    QString m_roleState = QStringLiteral("unknown");
    TaskState m_taskState = TaskState::Idle;
    RecognitionResult m_lastResult;
};

} // namespace vt::script
```

- [ ] **Step 2: 实现失败重试语义**

`runOneStep()` 行为：

- `TaskState` 不是 `Running` 时立即返回。
- 如果步骤有 `waitEvent`，事件已出现则进入下一步，未出现则保持当前步骤。
- 如果步骤有 `recognize`，从 `FrameSnapshotStore` 取当前 serial 快照并调用 `VisionEngine`。
- 识别成功：`m_retryAttempt = 0`，执行动作、状态更新、事件发布、跳转。
- 识别失败且 `m_retryAttempt < failure.retry`：递增 `m_retryAttempt`，记录 `retryAttempt` 日志，保持当前步骤。
- 识别失败且已重试：进入 `waitingManual`，发布 `waitingManual` 事件。

失败分支必须包含：

```cpp
if (m_retryAttempt < policy.retry) {
    ++m_retryAttempt;
    emit runtimeLogRequested(QStringLiteral("步骤识别失败，准备重试当前步骤，设备槽位：%1，步骤：%2，retryAttempt：%3")
                                 .arg(m_deviceSlot)
                                 .arg(step.id)
                                 .arg(m_retryAttempt));
    return;
}

enterWaitingManual(step, result);
```

- [ ] **Step 3: 实现动作执行**

`executeActions()` 对每个动作调用 `ActionRouter`。任何动作失败时进入 `waitingManual`，日志包含设备槽位、动作类型和失败原因。

- [ ] **Step 4: 接入 CMake 和结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少 `TeamRuntime` 或 QML 门面。

## Task 9: TeamRuntime 队伍编排

**Files:**
- Create: `desktop/visiontouch/src/script/runtime/teamruntime.h`
- Create: `desktop/visiontouch/src/script/runtime/teamruntime.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 定义 TeamRuntime**

`teamruntime.h`：

```cpp
#pragma once

#include "../action/actionrouter.h"
#include "../model/scriptmodels.h"
#include "../vision/visionengine.h"
#include "deviceruntime.h"
#include "teameventbus.h"

#include <QObject>
#include <QScopedPointer>
#include <QVector>

namespace vt::script {

class TeamRuntime : public QObject
{
    Q_OBJECT

public:
    explicit TeamRuntime(QObject *parent = nullptr);

    void configure(const TeamConfig &teamConfig, const QMap<QString, TaskScript> &scriptsByName);
    void setDeviceSerial(int deviceSlot, const QString &serial);

public slots:
    void startAll();
    void pauseAll();
    void stopAll();

signals:
    void teamLogRequested(const QString &message);
    void stateChanged();

private:
    TeamConfig m_teamConfig;
    QMap<int, QString> m_serialBySlot;
    TeamEventBus m_eventBus;
    ActionRouter m_actionRouter;
    OcrWorkerClient m_ocrClient;
    VisionEngine m_visionEngine;
    QVector<QScopedPointer<DeviceRuntime>> m_runtimes;
};

} // namespace vt::script
```

- [ ] **Step 2: 实现配置创建运行时**

`configure()` 要求：

- 清理旧 `DeviceRuntime`。
- 按 `TeamConfig.members` 查找脚本。
- 每个成员创建一个 `DeviceRuntime`。
- 将运行时日志转发为队伍日志。
- 如果脚本缺失，写日志并跳过该成员。

- [ ] **Step 3: start/pause/stop 全队**

`startAll()` 逐个启动 runtime。`waitingManualScope` 第一版只记录配置，不自动全队暂停。

- [ ] **Step 4: 接入 CMake 和结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，缺少 `GameScriptController` 或 QML 面板。

## Task 10: GameScriptController QML 门面

**Files:**
- Create: `desktop/visiontouch/src/script/gamescriptcontroller.h`
- Create: `desktop/visiontouch/src/script/gamescriptcontroller.cpp`
- Modify: `desktop/visiontouch/src/main.cpp`
- Modify: `desktop/visiontouch/CMakeLists.txt`

- [ ] **Step 1: 定义 QML 控制器**

`gamescriptcontroller.h`：

```cpp
#pragma once

#include "model/scriptjsonloader.h"
#include "runtime/teamruntime.h"

#include <QObject>
#include <QString>
#include <QStringList>

class GameScriptController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logTextChanged)

public:
    explicit GameScriptController(QObject *parent = nullptr);

    QString statusText() const;
    QString logText() const;

    Q_INVOKABLE void loadDefaultTeam();
    Q_INVOKABLE void start();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setDeviceSerial(int deviceSlot, const QString &serial);

signals:
    void statusTextChanged();
    void logTextChanged();

private:
    void setStatusText(const QString &statusText);
    void appendLog(const QString &message);

    QString m_statusText;
    QStringList m_logs;
    vt::script::ScriptJsonLoader m_loader;
    vt::script::TeamRuntime m_teamRuntime;
};
```

- [ ] **Step 2: 实现默认加载**

`loadDefaultTeam()` 从以下路径加载：

- `teams/梦幻西游/五开抓鬼.json`
- `scripts/梦幻西游/抓鬼_队长.json`
- `scripts/梦幻西游/战斗辅助_队员.json`

加载成功日志：`脚本队伍配置已加载：五开抓鬼`。加载失败日志包含异常信息。

- [ ] **Step 3: 注册 QML 类型**

`main.cpp` 增加 include：

```cpp
#include "script/gamescriptcontroller.h"
```

注册：

```cpp
qmlRegisterType<GameScriptController>("VisionTouch.Script", 1, 0, "GameScriptController");
```

- [ ] **Step 4: 接入 CMake 和结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: FAIL，QML 还未接入脚本控制面板。

## Task 11: QML 脚本控制和状态面板

**Files:**
- Modify: `desktop/visiontouch/qml/Main.qml`

- [ ] **Step 1: 增加 import 和控制器实例**

在 QML 顶部增加：

```qml
import VisionTouch.Script
```

在 `ApplicationWindow` 内增加：

```qml
GameScriptController {
    id: gameScriptController
}
```

- [ ] **Step 2: 左下区域改为脚本控制**

把左下预留区域改为包含：

- 标题 `脚本控制`
- `加载队伍` 按钮调用 `gameScriptController.loadDefaultTeam()`
- `启动` 按钮调用 `gameScriptController.start()`
- `暂停` 按钮调用 `gameScriptController.pause()`
- `停止` 按钮调用 `gameScriptController.stop()`
- 状态文本绑定 `gameScriptController.statusText`

- [ ] **Step 3: 右下区域改为识别和角色状态**

把右下预留区域改为包含：

- 标题 `角色状态`
- 队伍/脚本日志 `TextArea`
- 文本绑定 `gameScriptController.logText`
- 保留 `selectByMouse: true`，便于复制日志。

- [ ] **Step 4: 结构检查通过**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: PASS，输出：

```text
Game script framework structure check passed.
```

## Task 12: 构建验证和状态检查

**Files:**
- No production file changes in this task.

- [ ] **Step 1: 运行 CMake 配置**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
```

Expected: 配置成功，输出包含 `Build files have been written to`。

- [ ] **Step 2: 运行 CMake 构建**

Run:

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug
```

Expected: 构建成功，`VisionTouch.exe` 目标生成。

- [ ] **Step 3: 运行结构检查**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

Expected: PASS。

- [ ] **Step 4: 检查工作区状态**

Run:

```powershell
git status --short
```

Expected: 只包含本脚本框架相关文件改动。不要执行 commit 或 push，等待用户审核。

## Task 13: 可选人工冒烟验证

**Files:**
- No production file changes in this task.

- [ ] **Step 1: 启动程序**

Run:

```powershell
out\build\qt-mingw-debug\desktop\visiontouch\VisionTouch.exe
```

Expected: 主窗口打开，左下显示 `脚本控制`，右下显示 `角色状态`。

- [ ] **Step 2: 加载队伍**

点击 `加载队伍`。

Expected: 状态显示队伍配置已加载，日志出现 `脚本队伍配置已加载：五开抓鬼`。

- [ ] **Step 3: 未连接设备时启动**

点击 `启动`。

Expected: 不崩溃。日志提示没有设备帧或设备对象不可用，相关手机进入等待人工处理或保持可解释状态。

- [ ] **Step 4: 有设备投屏时启动**

连接一台设备并等待画面出现后点击 `启动`。

Expected: `FrameSnapshotStore` 已接收帧；如果样例图片不存在，`FindPic` 失败后重试 1 次，再进入人工处理，日志包含步骤 ID 和设备槽位。

## 计划自检

- 设计文档中的 JSON 脚本、队伍配置、失败策略、状态模型、队伍事件、PaddleOCR 外部进程、动作能力、五手机运行时和 QML 状态面板均有对应任务。
- 计划没有要求主动 commit 或 push，符合项目协作规则。
- 第一版不实现可视化脚本编辑器，不实现真实机械臂串口协议。
- `FindPic` 和 `FindMultiColor` 第一版使用 Qt/C++ 原生实现，后续性能不足时再引入 OpenCV 或优化扫描算法。
- OCR 先通过 `QProcess` 协议跑通，真实 PaddleOCR worker 可以替换模拟 worker，不改变 C++ 主程序接口。
