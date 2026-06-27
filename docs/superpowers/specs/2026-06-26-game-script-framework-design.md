# 游戏脚本框架核心设计

## 目标

在 VisionTouch 已完成投屏和基础触控链路的基础上，新增游戏脚本框架。该框架承担“识别、决策、执行、状态管理”的核心职责：投屏帧作为软件的眼睛，脚本框架作为大脑和手脚。

第一版采用完整框架方案，但分阶段落地。框架从一开始支持五台手机独立运行、队伍编排、任务状态、角色状态、图像识别、OCR、动作路由和机械臂扩展；实现优先级上先落地 JSON 脚本加载、`FindPic`、`FindMultiColor`、PaddleOCR 外部进程、ADB 触控执行和运行状态展示。第一版不做可视化脚本编辑器，脚本文件先由人工编写。

## 已确认决策

- 脚本使用配置式 JSON，一个任务一个脚本文件。
- 脚本目录和资源目录分离，首批资源只验证 `1080p`，结构预留 `720p`。
- 默认步骤流转按数组顺序执行，需要分支或循环时使用 `next` 跳转。
- 步骤失败后重试当前步骤 1 次；仍失败则暂停当前手机脚本并提示人工处理。
- `FindPic`、`FindMultiColor` 和 OCR 的内部结果统一为结构化对象，不在 C++ 内部使用 `"x|y"` 字符串。
- `FindPic` 返回模板左上角 `point`、模板中心 `center`、匹配分数 `score`，脚本点击默认使用 `center`。
- `FindMultiColor` 返回第一点颜色位置 `point`，并让 `center` 等于 `point`，便于动作统一引用。
- 第一版动作支持点击、双击、滑动、等待。
- 第一版动作执行器落地 ADB/scrcpy 控制通道，机械臂执行器只定义接口和配置占位。
- OCR 采用 PaddleOCR 外部进程，不直接把 OCR 运行时链接进 Qt/C++ 主程序。
- 每台手机可以选择不同任务脚本；队伍配置单独成文件。
- 第一版队伍事件支持 `leaderEnteredBattle`、`memberEnteredBattle`、`battleEnded`、`memberLost`、`taskCompleted`、`waitingManual`。
- 状态模型采用内置基础枚举加任务自定义扩展。
- 第一版不包含可视化脚本编辑器 UI。
- 不主动提交或推送，完成后等待用户审核。

## 当前代码接入点

投屏帧当前由 `ScreenCastItem::onFrame()` 接收 QtScrcpyCore 的 YUV420 数据并转换为 `QImage`。脚本框架不能截图桌面窗口，而应复用 QtScrcpy 的真实帧管道。

当前点击控制由 `ScreenCastItem` 把 QML 坐标换算成投屏画面坐标后调用 `qsc::IDevice::mouseEvent()`，再由 QtScrcpyCore 写入 Android 控制通道。脚本动作也应进入同一条设备控制链路，但需要抽出通用动作路由，避免脚本代码直接依赖 QML 投屏组件。

当前界面已有 5 个手机配置 tab，但 C++ 层仍是一个 `ScreenCastController`、一个 `ScreenCastItem` 和一个活动投屏设备。脚本框架需要从底层按多设备运行时设计，后续投屏控制层也应逐步演进到多设备实例。

## 总体架构

```text
GameScriptManager
  ├─ ScriptRepository
  ├─ TeamRepository
  ├─ OcrWorkerClient
  ├─ ActionRouter
  │   ├─ AdbTouchExecutor
  │   └─ RobotArmExecutor
  └─ TeamRuntime
      ├─ TeamEventBus
      ├─ DeviceRuntime(slot 1)
      │   ├─ FrameSnapshotStore
      │   ├─ VisionEngine
      │   ├─ ScriptRunner
      │   └─ DeviceState
      ├─ DeviceRuntime(slot 2)
      └─ DeviceRuntime(slot 5)
```

`GameScriptManager` 是 QML 和业务框架的入口，负责加载脚本、加载队伍配置、创建运行时、启动和停止任务。

`DeviceRuntime` 是每台手机的独立运行单元，包含帧缓存、识别引擎、脚本线程、任务状态、角色状态和动作队列。五台手机并发运行时，每个 `DeviceRuntime` 独立推进，不因其他手机失败而停止。

`TeamRuntime` 管理一组设备运行时和队伍事件总线。队伍事件只传递状态事件，不直接操作其他手机，避免队长脚本和队员脚本互相锁死。

`ActionRouter` 是脚本动作和人工动作的统一入口。第一版由 `AdbTouchExecutor` 通过 QtScrcpyCore 下发点击、双击、滑动；后续新增 `RobotArmExecutor` 后，脚本只切换 `executor` 配置，不改变步骤语义。

`FrameSnapshotStore` 订阅 QtScrcpyCore 帧回调，保存每台设备最近一帧的 RGB 图像和原始尺寸。识别和 UI 都从这里读取快照，坐标统一使用设备原始帧坐标。

## 坐标和分辨率

脚本中的所有区域、坐标和识别结果都使用设备原始帧坐标。QML 显示区域、黑边、窗口缩放只影响人工鼠标事件，不影响脚本坐标。

第一版脚本结构支持 `1080p` 和 `720p` 两套资源，但首批只制作和验证 `1080p`。后续补齐 `720p` 时，脚本运行器不需要改动，只需要补素材和坐标配置。

脚本加载时需要检查当前设备投屏帧尺寸和脚本默认分辨率是否匹配。若明显不匹配，应暂停脚本并提示用户切换投屏分辨率或选择对应资源包。

## 脚本目录

```text
scripts/
  梦幻西游/
    抓鬼_队长.json
    战斗辅助_队员.json
    跑商.json
assets/
  梦幻西游/
    1080p/
      抓鬼/
        task_button.bmp
      战斗辅助/
    720p/
      抓鬼/
teams/
  梦幻西游/
    五开抓鬼.json
    跑商单开.json
```

脚本文件只描述任务流程。图片、颜色样本和 OCR 相关资源放在 `assets/`。队伍配置单独放在 `teams/`，使同一个任务脚本可以复用于单开、五开、队长模式和队员辅助模式。

## 任务脚本 JSON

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
  "customRoleStates": [
    "catchGhostFindingNpc",
    "catchGhostReturning",
    "catchGhostSubmitting"
  ],
  "steps": []
}
```

`defaultFailure` 是脚本级默认失败策略。单个步骤可以覆盖该策略，但第一版推荐先使用统一默认值，减少脚本复杂度。

## 步骤结构

普通步骤不写 `next` 时，默认进入数组中的下一个步骤。需要分支、等待事件或循环时再显式写 `next`。

```json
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
    "next": "wait_dialog"
  }
}
```

## 识别能力

### FindPic 区域找图

`FindPic` 参考按键精灵的区域找图语义，但内部返回结构化结果。查找区域使用左上角和右下角坐标，图片路径指向脚本资源目录，方向兼容以下含义：

- `0`：从左到右，从上到下。
- `1`：从左到右，从下到上。
- `2`：从右到左，从上到下。
- `3`：从右到左，从下到上。

相似度统一归一化为 `0.0` 到 `1.0`。如果脚本传入 `90` 这类整数，可在加载阶段转换为 `0.9` 并写入日志。

模板透明支持按资源能力处理：如果模板图片包含 alpha 通道，则透明像素不参与匹配；如果是普通 BMP，则按完整像素匹配。后续如果需要兼容指定透明色，可扩展 `transparentColor` 字段。

返回结果：

```json
{
  "found": true,
  "type": "findPic",
  "point": [100, 200],
  "center": [140, 230],
  "score": 0.94,
  "costMs": 12
}
```

失败结果：

```json
{
  "found": false,
  "type": "findPic",
  "point": [-1, -1],
  "center": [-1, -1],
  "score": 0.0,
  "costMs": 12
}
```

### FindMultiColor 区域多点找色

`FindMultiColor` 参考按键精灵的区域多点找色语义。第一点颜色作为锚点，其他颜色点以锚点为相对偏移。

```json
{
  "type": "findMultiColor",
  "region": [0, 0, 1080, 2400],
  "firstColor": "FFFFFF",
  "offsetColors": [
    { "dx": 2, "dy": 0, "color": "FFFFFF" },
    { "dx": -6, "dy": 1, "color": "FFFFFF" }
  ],
  "similarity": 0.95
}
```

为了兼容按键精灵格式，加载器可以接受字符串形式：

```json
"offsetColorText": "2|0|FFFFFF,-6|1|FFFFFF"
```

加载后应转换成结构化数组，后续引擎只处理结构化数据。

返回结果：

```json
{
  "found": true,
  "type": "findMultiColor",
  "point": [320, 540],
  "center": [320, 540],
  "score": 0.97,
  "costMs": 4
}
```

### OCR 文字识别

OCR 使用 PaddleOCR 外部进程。VisionTouch 主程序通过 `OcrWorkerClient` 启动、监控和调用 OCR Worker。识别时，主程序从 `FrameSnapshotStore` 取指定区域，裁剪为临时图片或内存数据，发送给 Worker；Worker 返回文本、置信度和文字框。

```json
{
  "type": "ocr",
  "region": [120, 300, 960, 520],
  "contains": "钟馗",
  "minConfidence": 0.75
}
```

返回结果：

```json
{
  "found": true,
  "type": "ocr",
  "text": "钟馗让你前往...",
  "point": [120, 300],
  "center": [540, 410],
  "score": 0.86,
  "boxes": [],
  "costMs": 88
}
```

OCR Worker 崩溃、超时或返回格式错误时，当前 OCR 步骤按识别失败处理，并写入脚本日志和界面提示，不应拖垮主程序或其他设备运行时。

## 动作能力

第一版动作包括：

- `click`：点击一个坐标点。
- `doubleClick`：在同一坐标点连续点击两次。
- `swipe`：从起点滑动到终点。
- `wait`：等待指定毫秒数。

动作示例：

```json
{
  "type": "click",
  "target": "$result.center",
  "executor": "adb",
  "delayAfterMs": 300
}
```

```json
{
  "type": "swipe",
  "from": [500, 1800],
  "to": [500, 900],
  "durationMs": 600,
  "executor": "adb",
  "delayAfterMs": 500
}
```

`executor` 第一版支持 `adb`。`robotArm` 只作为合法枚举和接口占位；用户选择机械臂执行但当前未配置机械臂时，动作应失败并提示控制模式不可用。

## 失败策略

每个识别步骤首次失败后，等待 `intervalMs` 并重试当前步骤 1 次。第二次仍失败时：

- 当前 `DeviceRuntime` 的脚本状态变为 `waitingManual`。
- 当前手机脚本线程暂停，不继续下发动作。
- 记录失败步骤、识别类型、区域、资源路径、最近一帧尺寸和耗时。
- UI 显示人工处理提示。
- `TeamEventBus` 发布 `waitingManual` 事件。
- 其他手机运行时继续执行，除非队伍配置要求遇到人工处理时全队暂停。

## 状态模型

`taskState` 表示脚本运行状态，内置值：

- `idle`
- `running`
- `paused`
- `waitingManual`
- `completed`
- `failed`

`roleState` 表示游戏角色状态，内置值：

- `unknown`
- `idle`
- `moving`
- `dialog`
- `inBattle`
- `teamFollowing`
- `waiting`

任务脚本可以通过 `customRoleStates` 扩展状态字符串。UI 对内置状态使用统一展示，对自定义状态按原文展示。

步骤可更新状态和变量：

```json
{
  "setState": {
    "roleState": "dialog",
    "taskCompleted": false,
    "vars.currentNpc": "$result.text"
  }
}
```

## 队伍配置

队伍配置独立于任务脚本，使同一个任务脚本可以被不同队伍模式复用。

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

支持的队伍模式：

- `independent`：每个角色独立跑自己的任务，例如每个角色单独跑商。
- `leaderFollower`：队长跑图、对话、交任务；队员跟随，只在战斗或异常状态时操作。
- `assistOnly`：设备不主动推进任务，只监听状态并执行辅助动作。

`waitingManualScope` 第一版默认是 `device`，表示某台手机等待人工处理时不自动暂停全队。后续可扩展 `team`，用于关键任务失败时全队暂停。

## 队伍事件

第一版队伍事件：

- `leaderEnteredBattle`
- `memberEnteredBattle`
- `battleEnded`
- `memberLost`
- `taskCompleted`
- `waitingManual`

队伍事件只共享状态，不直接控制其他设备。

队员等待队长进战斗：

```json
{
  "id": "wait_leader_battle",
  "label": "等待队长进入战斗",
  "waitEvent": {
    "name": "leaderEnteredBattle",
    "timeoutMs": 300000
  },
  "next": "detect_battle_ui"
}
```

队长检测到进战斗后发布事件：

```json
{
  "emitEvent": {
    "name": "leaderEnteredBattle",
    "payload": {
      "source": "$device.slot"
    }
  }
}
```

## 并发模型

每台手机运行一个独立脚本线程。识别和 JSON 解释在脚本线程执行，动作进入对应设备的动作队列后串行下发。单台设备同一时刻只允许一个动作序列执行，避免点击、滑动和双击交错。

帧回调来自 QtScrcpyCore 内部线程，进入 `FrameSnapshotStore` 时只做轻量复制和格式转换，不在帧回调里执行模板匹配或 OCR，避免阻塞投屏解码。

OCR Worker 调用应有超时控制。多个设备同时 OCR 时，第一版可以串行调用同一个 Worker，也可以启动固定数量 Worker；具体数量由实施阶段基于性能验证决定。

## QML 界面范围

第一版不做脚本编辑器，但需要提供运行控制和状态观察：

- 任务脚本或队伍配置选择。
- 每台手机启动、暂停、继续、停止脚本。
- 每台手机当前步骤、任务状态、角色状态、最近识别结果。
- 等待人工处理提示。
- 脚本日志和队伍事件日志。

现有左下、右下预留区域可以分别承载“脚本/队伍控制”和“识别/状态详情”。

## 日志和错误处理

以下关键位置必须有中文日志：

- 脚本加载成功或失败。
- 队伍配置加载成功或失败。
- 设备运行时启动、暂停、停止。
- 步骤开始、识别成功、识别失败、重试、等待人工处理。
- 动作下发、动作执行失败、控制模式不可用。
- OCR Worker 启动失败、调用超时、返回格式错误。
- 队伍事件发布和消费。

日志应包含设备槽位、设备序列号、脚本名称、步骤 ID、识别类型、动作类型和错误摘要。不得记录密钥、令牌或完整隐私数据。

## 非目标

第一版不实现以下内容：

- 可视化脚本编辑器。
- 完整机械臂控制协议。
- 自动生成脚本。
- 复杂表达式语言或 JavaScript/Lua 运行时。
- 跨机器远程调度。
- 任务资源自动标注工具。

## 验证

设计落地后的实施阶段应包含以下验证：

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug
git status --short
```

同时需要新增聚焦测试或结构检查，覆盖：

- JSON 脚本加载和失败提示。
- 队伍配置加载。
- `FindPic` 方向、相似度和透明模板。
- `FindMultiColor` 结构化偏移点解析。
- 步骤失败后只重试 1 次并进入人工处理。
- 单设备动作队列串行执行。
- 队伍事件发布和监听。
- OCR Worker 不可用时主程序保持可运行。
