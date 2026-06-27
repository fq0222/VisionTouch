# VisionTouch 游戏脚本编辑指南

本文说明如何手工创建和修改 VisionTouch 的任务脚本、识别资源和队伍配置。

## 1. 先理解三个概念

### 任务脚本

任务脚本描述一台手机要执行的步骤，例如：

- 找到任务按钮。
- 点击按钮。
- 等待队长进入战斗。
- 识别战斗界面。
- 更新角色状态。

目录：

```text
scripts/{游戏名称}/{脚本文件}.json
```

示例：

```text
scripts/梦幻西游/抓鬼_队长.json
scripts/梦幻西游/战斗辅助_队员.json
```

### 任务方案

任务方案也叫队伍配置，用于说明：

- 哪个手机槽位是队长或队员。
- 每个手机槽位运行哪个任务脚本。

目录：

```text
teams/{游戏名称}/{任务方案}.json
```

示例：

```text
teams/梦幻西游/五开抓鬼.json
```

### 识别资源

找图使用的模板图片放在：

```text
assets/{游戏名称}/{分辨率}/{任务名称}/
```

示例：

```text
assets/梦幻西游/1080p/抓鬼/task_button.bmp
```

脚本中的资源路径使用项目根目录相对路径，并统一使用 `/`。

## 2. 推荐编辑流程

1. 复制一个已有任务脚本。
2. 修改 `scriptId`、`task` 和 `name`。
3. 为每个操作拆分步骤。
4. 先配置识别，再配置识别成功后的动作。
5. 配置失败重试和人工处理提示。
6. 创建或修改任务方案，把手机槽位指向脚本。
7. 检查 JSON 格式。
8. 启动 VisionTouch，刷新并加载任务方案。
9. 先用一台测试手机验证，再扩展到多台手机。

建议使用 VS Code 编辑 JSON。保存编码必须是 UTF-8。

## 2.1 在界面中选择新任务

1. 把任务脚本保存到 `scripts/{游戏名称}/`。
2. 把对应任务方案保存到 `teams/{游戏名称}/`。
3. 启动 VisionTouch，找到“脚本控制”面板。
4. 点击任务下拉框右侧的刷新按钮，让程序重新扫描任务方案。
5. 在下拉框中选择任务，并核对下方显示的成员脚本摘要。
6. 点击“加载任务”，确认“当前任务”变成刚才选择的任务名称。
7. 检查角色状态中的手机槽位和设备绑定，再点击“启动”。
8. 修改脚本或任务方案后，先停止当前任务，再刷新、选择并重新加载。

下拉框表示准备加载的任务；“当前任务”表示已经加载、启动按钮将要执行的任务。仅切换下拉选项不会替换当前任务，必须再次点击“加载任务”。

## 3. 最小任务脚本

```json
{
  "schemaVersion": 1,
  "scriptId": "mhxy_demo",
  "game": "梦幻西游",
  "task": "演示任务",
  "name": "演示任务_队长",
  "steps": [
    {
      "id": "wait_before_start",
      "label": "启动前等待",
      "onFound": {
        "actions": [
          {
            "type": "wait",
            "durationMs": 1000
          }
        ]
      }
    }
  ]
}
```

必填字段：

| 字段 | 含义 |
| --- | --- |
| `schemaVersion` | 当前只能写 `1` |
| `scriptId` | 全局唯一英文标识，不要使用空格 |
| `game` | 游戏名称，需要与任务方案一致 |
| `task` | 任务分类，例如“抓鬼” |
| `name` | 面向用户显示的脚本名称 |
| `steps` | 按执行顺序排列的步骤数组 |

## 4. 通用失败策略

建议每个脚本配置：

```json
{
  "defaultFailure": {
    "retry": 1,
    "intervalMs": 500,
    "then": {
      "type": "manualIntervention",
      "message": "当前步骤识别失败，请人工处理。"
    }
  }
}
```

| 字段 | 含义 | 建议 |
| --- | --- | --- |
| `retry` | 识别失败后的重试次数 | 从 `1` 开始 |
| `intervalMs` | 两次识别之间的间隔 | `300`～`1000` |
| `then.type` | 重试结束后的处理方式 | 当前使用 `manualIntervention` |
| `then.message` | 面向用户的失败说明 | 写清楚需要人工处理什么 |

单个步骤可以覆盖默认策略：

```json
{
  "id": "find_confirm",
  "failurePolicy": {
    "retry": 3,
    "intervalMs": 800,
    "then": {
      "type": "manualIntervention",
      "message": "未找到确认按钮，请检查弹窗状态。"
    }
  }
}
```

## 5. 步骤结构

```json
{
  "id": "find_task_button",
  "label": "寻找任务按钮",
  "recognize": {},
  "waitEvent": {},
  "emitEvent": {},
  "onFound": {
    "actions": [],
    "setState": {},
    "next": "next_step"
  },
  "failurePolicy": {}
}
```

常用字段：

| 字段 | 含义 |
| --- | --- |
| `id` | 步骤唯一 ID，必填且不能重复 |
| `label` | 中文说明，建议填写 |
| `recognize` | 找图、找色或 OCR 条件 |
| `waitEvent` | 等待其他手机发布队伍事件 |
| `emitEvent` | 当前步骤完成后发布事件 |
| `onFound.actions` | 条件满足后执行的动作 |
| `onFound.setState` | 更新角色或任务状态 |
| `onFound.next` | 显式跳转的下一步骤 ID |

`next` 必须指向真实存在的步骤 ID。省略 `next` 时按数组顺序执行下一步。

## 6. 区域坐标

所有坐标均使用设备原始投屏帧坐标，不是界面上缩放后的坐标。

区域格式：

```json
"region": [x, y, width, height]
```

例如：

```json
"region": [0, 1600, 1080, 800]
```

表示从 `(0,1600)` 开始，宽 `1080`、高 `800` 的区域。

建议尽量缩小识别区域。全屏找图和全屏找色会明显增加 CPU 消耗。

## 7. 找图 FindPic

```json
{
  "recognize": {
    "type": "findPic",
    "region": [0, 0, 1080, 2400],
    "template": "assets/梦幻西游/1080p/抓鬼/task_button.bmp",
    "direction": 0,
    "similarity": 0.9
  }
}
```

| 字段 | 含义 |
| --- | --- |
| `type` | 固定为 `findPic` |
| `region` | 搜索区域；省略时使用整帧 |
| `template` | 模板图片路径 |
| `direction` | 扫描方向，通常使用 `0` |
| `similarity` | 相似度，支持 `0.9` 或 `90` |

模板制作建议：

- 从设备原始截图裁剪，不要从缩放后的界面截图裁剪。
- 裁剪范围只保留稳定图案，避免包含时间、数字和动画。
- 同一任务可分别准备 `1080p`、`720p` 等资源。
- 模板越大，找图耗时越高。

## 8. 多点找色 FindMultiColor

```json
{
  "recognize": {
    "type": "findMultiColor",
    "region": [0, 0, 1080, 2400],
    "firstColor": "FFFFFF",
    "offsetColorText": "2|0|FFFFFF,-6|1|FFFFFF",
    "similarity": 0.95
  }
}
```

`firstColor` 是锚点颜色。`offsetColorText` 中每项格式为：

```text
相对X|相对Y|颜色
```

多项使用英文逗号分隔：

```text
2|0|FFFFFF,-6|1|FFFFFF
```

也可以使用数组格式：

```json
"offsetColors": [
  { "dx": 2, "dy": 0, "color": "FFFFFF" },
  { "dx": -6, "dy": 1, "color": "FFFFFF" }
]
```

颜色使用六位十六进制 RGB，不写 `#`。

## 9. OCR 文字识别

```json
{
  "recognize": {
    "type": "ocr",
    "region": [100, 300, 880, 400],
    "contains": "钟馗",
    "minConfidence": 0.75
  }
}
```

| 字段 | 含义 |
| --- | --- |
| `type` | 固定为 `ocr` |
| `region` | OCR 截图区域 |
| `contains` | 结果必须包含的文字；省略时只判断置信度 |
| `minConfidence` | 最低置信度，默认 `0.75` |

当前仓库默认使用模拟 OCR worker。接入真实 PaddleOCR 后，脚本 JSON 不需要改变。

## 10. 动作

### 点击识别结果

```json
{
  "type": "click",
  "target": "$result.center",
  "executor": "adb",
  "delayAfterMs": 300
}
```

### 双击

```json
{
  "type": "doubleClick",
  "target": "$result.center",
  "executor": "adb",
  "delayAfterMs": 300
}
```

### 点击固定坐标

```json
{
  "type": "click",
  "to": [540, 1800],
  "executor": "adb"
}
```

### 滑动

```json
{
  "type": "swipe",
  "from": [800, 1800],
  "to": [800, 600],
  "durationMs": 500,
  "executor": "adb",
  "delayAfterMs": 300
}
```

滑动必须同时提供 `from` 和 `to`。

### 等待

```json
{
  "type": "wait",
  "durationMs": 1000
}
```

动作字段：

| 字段 | 含义 |
| --- | --- |
| `type` | `click`、`doubleClick`、`swipe` 或 `wait` |
| `executor` | `adb` 或 `robotArm` |
| `target` | 当前支持 `$result.center` |
| `from`、`to` | 固定坐标或滑动起止点 |
| `durationMs` | 等待或滑动时长 |
| `delayAfterMs` | 动作完成后的额外等待 |

当前 `robotArm` 只会返回“机械臂执行器尚未配置”。

## 11. 状态更新

```json
{
  "setState": {
    "roleState": "inBattle",
    "taskCompleted": false
  }
}
```

`roleState` 用于角色状态面板。建议统一使用稳定的英文状态，例如：

```text
unknown
idle
moving
dialog
inBattle
waiting
teamFollowing
```

任务真正结束时可以写：

```json
"setState": {
  "roleState": "idle",
  "taskCompleted": true
}
```

## 12. 队伍事件

支持的事件名称：

```text
leaderEnteredBattle
memberEnteredBattle
battleEnded
memberLost
taskCompleted
waitingManual
```

### 发布事件

```json
{
  "id": "publish_battle",
  "emitEvent": {
    "name": "leaderEnteredBattle",
    "payload": {
      "source": "leader"
    }
  }
}
```

步骤完成后事件会广播给每个手机运行时。

### 等待事件

```json
{
  "id": "wait_leader_battle",
  "waitEvent": {
    "name": "leaderEnteredBattle",
    "timeoutMs": 300000
  },
  "onFound": {
    "next": "detect_battle_ui"
  }
}
```

同一次广播可以被多个队员分别处理，但同一手机的下一个同名等待步骤不会重复消费旧事件。

## 13. 完整任务脚本示例

```json
{
  "schemaVersion": 1,
  "scriptId": "mhxy_demo_leader",
  "game": "梦幻西游",
  "task": "演示任务",
  "name": "演示任务_队长",
  "resolution": {
    "supported": ["1080p"],
    "default": "1080p"
  },
  "defaultFailure": {
    "retry": 1,
    "intervalMs": 500,
    "then": {
      "type": "manualIntervention",
      "message": "未找到任务按钮，请检查当前游戏界面。"
    }
  },
  "steps": [
    {
      "id": "find_button",
      "label": "寻找任务按钮",
      "recognize": {
        "type": "findPic",
        "region": [0, 1200, 1080, 1200],
        "template": "assets/梦幻西游/1080p/演示任务/task_button.bmp",
        "similarity": 0.9
      },
      "onFound": {
        "actions": [
          {
            "type": "click",
            "target": "$result.center",
            "executor": "adb",
            "delayAfterMs": 500
          }
        ],
        "setState": {
          "roleState": "moving",
          "taskCompleted": false
        },
        "next": "publish_started"
      }
    },
    {
      "id": "publish_started",
      "label": "通知队员",
      "emitEvent": {
        "name": "leaderEnteredBattle",
        "payload": {
          "task": "demo"
        }
      },
      "onFound": {
        "setState": {
          "roleState": "inBattle",
          "taskCompleted": true
        }
      }
    }
  ]
}
```

## 14. 任务方案配置

```json
{
  "teamId": "mhxy_demo_team",
  "name": "演示任务",
  "game": "梦幻西游",
  "mode": "leaderFollower",
  "members": [
    {
      "deviceSlot": 1,
      "teamRole": "leader",
      "script": "演示任务_队长.json"
    },
    {
      "deviceSlot": 2,
      "teamRole": "member",
      "script": "演示任务_队员.json"
    }
  ],
  "failurePolicy": {
    "waitingManualScope": "device"
  }
}
```

| 字段 | 含义 |
| --- | --- |
| `teamId` | 任务方案唯一标识 |
| `name` | 界面显示的任务名称 |
| `game` | 游戏名称 |
| `mode` | 队伍模式，目前作为配置描述 |
| `members` | 手机与脚本分配 |
| `deviceSlot` | 手机槽位，只能是 `1`～`5` |
| `teamRole` | 队伍角色，例如 `leader`、`member` |
| `script` | `scripts/{game}/` 下的脚本文件名 |
| `waitingManualScope` | 当前使用 `device`，只暂停失败手机 |

五台手机可以写五个成员。队员可以复用同一个脚本文件。

## 15. JSON 常见错误

### 中文标点

错误：

```text
“type”： “click”
```

正确：

```json
"type": "click"
```

JSON 必须使用英文双引号、英文冒号和英文逗号。

### 最后一项多余逗号

错误：

```json
{
  "id": "step_1",
}
```

正确：

```json
{
  "id": "step_1"
}
```

### 重复步骤 ID

每个 `steps[].id` 必须唯一。

### 跳转目标不存在

`onFound.next` 写错时，脚本加载会失败。建议复制目标步骤的 `id`，不要手输。

### 坐标来自界面缩放画面

不要直接使用桌面窗口里的鼠标坐标。脚本使用设备原始帧坐标。

### 模板路径错误

路径区分目录层级。建议从项目根目录检查：

```powershell
Test-Path -LiteralPath 'assets\梦幻西游\1080p\抓鬼\task_button.bmp'
```

## 16. 本地检查

检查 JSON 是否能解析：

```powershell
Get-Content -LiteralPath 'scripts\梦幻西游\抓鬼_队长.json' -Raw -Encoding UTF8 |
    ConvertFrom-Json | Out-Null
```

检查任务方案：

```powershell
Get-Content -LiteralPath 'teams\梦幻西游\五开抓鬼.json' -Raw -Encoding UTF8 |
    ConvertFrom-Json | Out-Null
```

运行框架结构检查：

```powershell
powershell -ExecutionPolicy Bypass -File tests\script_framework\test_script_framework_structure.ps1
```

## 17. 调试建议

- 先把 `retry` 设置为 `0` 或 `1`，缩短调试时间。
- 每次只验证一个步骤。
- `label` 使用明确中文，日志更容易阅读。
- 找图失败时先检查模板分辨率和区域。
- 找色失败时先只保留锚点，再逐个增加偏移点。
- OCR 失败时缩小区域，避免识别无关文字。
- 动作执行前先确认状态面板中的设备槽位和 serial 正确。
- 调试完成后再增加重试次数和等待时间。
