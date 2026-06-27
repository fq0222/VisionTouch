# 任务方案选择器设计

## 背景

当前“脚本控制”面板只能加载代码中写死的“五开抓鬼”配置。用户无法在启动前选择任务，也看不到各手机实际执行的脚本，因此“启动”按钮缺少明确上下文。

## 目标

- 自动发现 `teams/` 目录中的任务方案。
- 用户能在脚本控制面板中选择任务方案。
- 启动前明确展示任务名称和手机脚本分配。
- 只有任务成功加载后才能启动、暂停或停止。
- 新增任务只需添加 JSON 文件，不需要修改 C++ 或 QML。

## 非目标

- 本次不实现可视化脚本编辑器。
- 本次不允许在界面内修改 JSON 字段。
- 本次不为每台手机单独选择脚本；手机与脚本的关系由任务方案统一定义。
- 本次不修改脚本执行、识别或动作协议。

## 交互设计

“脚本控制”面板从上到下包含：

1. 标题“脚本控制”。
2. “任务方案”下拉框。
3. “刷新”图标按钮，用于重新扫描配置目录。
4. “加载任务”按钮。
5. “启动”“暂停”“停止”按钮。
6. 当前任务状态。
7. 手机脚本分配摘要。

任务方案下拉项显示为：

```text
梦幻西游 / 五开抓鬼
```

选择任务方案后立即展示预览：

```text
游戏：梦幻西游
任务：五开抓鬼
手机 1：leader → 抓鬼_队长.json
手机 2：member → 战斗辅助_队员.json
```

点击“加载任务”后：

- 校验队伍配置及所有成员脚本。
- 成功时显示 `当前任务：五开抓鬼`。
- 失败时保留选项，但清除已加载状态，并在界面状态和日志中显示具体错误。

按钮状态：

- 未发现任务：下拉框和加载按钮不可用。
- 已选择但未加载：仅“加载任务”可用。
- 加载成功：“启动”可用。
- 运行中：“暂停”和“停止”可用。
- 暂停后当前版本点击“启动”仍从头开始；后续再单独增加“继续”能力。

## 数据发现

控制器递归扫描：

```text
teams/**/*.json
```

每个文件通过 `ScriptJsonLoader::loadTeamConfig()` 解析。有效配置形成一个任务选项：

- `displayName`：`{game} / {name}`
- `path`：队伍 JSON 的绝对路径
- `teamId`
- `game`
- `name`
- `summary`：手机、角色和脚本分配文本

无效配置不会加入下拉框，并写入中文日志，日志包含文件路径和异常信息。

## 脚本解析

加载选中方案时，成员脚本按以下路径解析：

```text
scripts/{team.game}/{member.script}
```

同一个脚本文件只加载一次，再按脚本文件名放入 `scriptsByName`。任何成员脚本缺失或解析失败时，整个任务加载失败，避免出现部分手机启动、部分手机缺脚本的状态。

## C++ 接口

`GameScriptController` 新增：

```cpp
Q_PROPERTY(QVariantList taskOptions READ taskOptions NOTIFY taskOptionsChanged)
Q_PROPERTY(int selectedTaskIndex READ selectedTaskIndex WRITE setSelectedTaskIndex NOTIFY selectedTaskIndexChanged)
Q_PROPERTY(QString selectedTaskSummary READ selectedTaskSummary NOTIFY selectedTaskSummaryChanged)
Q_PROPERTY(QString currentTaskName READ currentTaskName NOTIFY currentTaskNameChanged)
Q_PROPERTY(bool taskLoaded READ taskLoaded NOTIFY taskLoadedChanged)

Q_INVOKABLE void refreshTaskOptions();
Q_INVOKABLE void loadSelectedTask();
```

控制器构造时自动刷新一次任务列表。QML 不负责读取文件或拼装路径。

## 错误处理

- `teams/` 不存在：状态显示“未发现任务方案”。
- 队伍 JSON 无效：跳过该选项并记录路径和解析错误。
- 成员脚本缺失：加载失败，显示设备槽位和脚本文件名。
- 没有创建任何运行时：加载失败，禁止启动。
- 已加载任务被重新选择：旧任务保持可运行，直到用户点击“加载任务”；界面同时区分“当前选择”和“当前已加载任务”。

## 测试

- 扫描多层 `teams/` 目录并返回任务选项。
- 无效 JSON 被跳过并产生可定位日志。
- 选择任务后生成正确的成员摘要。
- 加载方案时自动解析全部成员脚本。
- 缺失任一脚本时不进入已加载状态。
- 未加载任务时启动被拒绝。
- QML 包含任务方案下拉框、刷新、加载和脚本摘要绑定。

## 验收标准

- 用户启动前能明确看到任务名称。
- 用户能看到每台手机实际运行的脚本。
- 新增队伍 JSON 后点击刷新即可出现在下拉框。
- 切换任务不需要修改代码或重新构建。
- 配置、构建、CTest 和结构检查全部通过。
