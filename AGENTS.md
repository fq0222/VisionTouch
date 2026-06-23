# VisionTouch 协作规则

## 基础约定

- 本项目所有文件读取、修改、生成都必须使用 UTF-8 编码。
- 文档、说明、提交信息、关键注释默认使用简体中文。
- 不要主动执行 `git commit` 或 `git push`。任务完成后先等待用户审核；只有用户明确要求“提交代码”时，才可以执行本地提交。
- 即使用户要求提交，也不要主动 push；push 动作必须等待用户单独明确要求。

## 本地 Qt 依赖路径

- Qt 安装根目录：`E:\Program\QTCore`
- Qt SDK：`E:\Program\QTCore\6.11.1\mingw_64`
- Qt 可执行文件目录：`E:\Program\QTCore\6.11.1\mingw_64\bin`
- MinGW 工具链目录：`E:\Program\QTCore\Tools\mingw1310_64`
- MinGW 可执行文件目录：`E:\Program\QTCore\Tools\mingw1310_64\bin`
- CMake：`E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe`
- Ninja：`E:\Program\QTCore\Tools\Ninja\ninja.exe`
- VS Code 已安装 Qt C++ Extension Pack，工程配置应优先兼容 VS Code + CMake Presets + Qt 扩展链路。

## Qt/C++/QML 工程规则

- 桌面端优先使用 Qt 6.11、CMake、MinGW 64、QML/Qt Quick 构建。
- QML 页面放在对应模块的 `qml/` 目录；C++ 入口和业务桥接代码放在 `src/` 目录。
- CMake 配置优先复用根目录 `CMakePresets.json` 中的 Qt/MinGW 路径，避免在多个脚本里重复散落工具链路径。
- 构建产物、临时缓存、`.codegraph/`、`out/` 等本地文件不得进入版本管理。

## 中文文档注释标准

新增或修改关键代码时，注释必须使用中文，并尽量采用类似 JSDoc/Doxygen 的结构化文档注释格式：

- C++ 类、核心函数、跨模块接口优先使用 Doxygen 风格注释，例如 `/** ... */`、`@brief`、`@param`、`@return`、`@throws`。
- QML 组件、重要属性、信号、槽函数和 JavaScript 函数优先使用 JSDoc 风格注释，例如 `/** ... */`、`@param`、`@returns`。
- 注释内容必须说明接口用途、参数含义、返回值、异常或失败行为、调用约束；不要只重复代码表面语义。
- 对设备控制、脚本执行、图像识别、外部进程、配置加载等关键逻辑，要补充业务背景和维护注意事项。

普通代码不需要堆叠无意义注释；复杂流程、跨模块调用、设备控制、脚本执行、识别流程、构建/启动入口等关键位置必须写清楚。

## 关键日志要求

- 设备连接、设备断开、控制模式切换、动作下发、脚本启动/停止、识别输入切换、配置加载失败、外部进程启动失败等关键位置必须有日志。
- 日志内容使用简体中文，包含足够定位问题的上下文，例如设备标识、脚本名称、动作类型、配置路径、异常信息。
- 不记录密钥、令牌、完整隐私数据或其他敏感信息。
- 对用户可感知的失败，要同时保留日志和界面提示；日志用于定位，界面提示用于解释当前状态。

## 验证和交付

- 修改 Qt/C++/QML 工程后，优先运行：

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug
```

- 任务完成前必须检查 `git status --short`，确认只留下本次任务相关改动。
- 完成后向用户说明改动文件、验证命令和结果；不要提交或推送，等待用户审核。
