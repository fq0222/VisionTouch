# QtScrcpy Source Integration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 将 QtScrcpy 源码集成到 VisionTouch，并提供 QML 投屏四宫格页面、连接控制和分辨率设置。

**Architecture:** 第三方源码完整放在 `third_party/QtScrcpy/`，VisionTouch 自有 C++ 桥接层暴露 QML API。QML 只负责界面和用户操作，ADB、投屏生命周期、帧回调和点击控制由 C++ 层统一封装。

**Tech Stack:** Qt 6.11、CMake、MinGW 64、QML/Qt Quick、Qt Widgets/OpenGL、QtScrcpyCore、ADB、FFmpeg。

---

## 文件结构

- Create: `third_party/QtScrcpy/`，上游源码和子模块源码。
- Create: `third_party/QtScrcpy/VISIONTOUCH_VENDOR.md`，记录来源、提交和集成说明。
- Modify: `.gitignore`，允许提交 QtScrcpy vendored 运行依赖。
- Modify: `CMakeLists.txt`，接入第三方核心源码和桌面工程。
- Modify: `desktop/visiontouch/CMakeLists.txt`，链接 QtScrcpyCore 并注册桥接源码。
- Create: `desktop/visiontouch/src/screencast/screencastcontroller.h/.cpp`，QML 控制器。
- Create: `desktop/visiontouch/src/screencast/screencastitem.h/.cpp`，投屏 QML Item。
- Modify: `desktop/visiontouch/src/main.cpp`，注册 QML 类型。
- Modify: `desktop/visiontouch/qml/Main.qml`，实现 2x2 页面。
- Create: `tests/qml_structure/test_qtscrcpy_integration.ps1`，结构回归检查。

## Task 1: 导入源码和记录来源

- [ ] 清理或创建 `third_party/QtScrcpy/`。
- [ ] 从临时勘察副本复制 QtScrcpy 主仓源码，排除 `.git` 目录。
- [ ] 确认 `QtScrcpy/QtScrcpyCore` 子模块内容存在。
- [ ] 写入 `VISIONTOUCH_VENDOR.md`，记录主仓和子模块提交。
- [ ] 调整 `.gitignore`，对 `third_party/QtScrcpy/**` 放开上游 `.dll/.lib/.exe/.a` 等运行依赖。

## Task 2: 写结构检查并验证失败

- [ ] 新增 `tests/qml_structure/test_qtscrcpy_integration.ps1`。
- [ ] 检查根 CMake 包含 QtScrcpy 集成入口。
- [ ] 检查桌面 CMake 包含 `screencastcontroller` 和 `screencastitem`。
- [ ] 检查 QML 包含 2x2 布局、USB/WiFi 控件、分辨率控件和投屏区域。
- [ ] 先运行脚本，预期失败，因为生产代码尚未接入。

## Task 3: 接入 CMake

- [ ] 新增 `third_party/CMakeLists.txt` 或在根 CMake 中设置 `QSC_DEPLOY_PATH` 后引入 `QtScrcpyCore`。
- [ ] 桌面工程增加 Qt 组件：Quick、QuickControls2、Widgets、Network、OpenGL、OpenGLWidgets、Multimedia。
- [ ] 桌面工程链接 `QtScrcpyCore` 和必要 Qt 库。
- [ ] 确保构建输出目录能接收 ADB、FFmpeg DLL 和 `scrcpy-server`。

## Task 4: 实现 C++ 桥接

- [ ] `ScreenCastController` 暴露设备列表、当前设备、分辨率、WiFi IP/端口、状态文本、日志。
- [ ] 实现 `refreshDevices()`、`connectUsb()`、`prepareWifi()`、`connectWifi()`、`startMirror()`、`stopMirror()`。
- [ ] 使用 `qsc::AdbProcess::setAdbPath()` 指向构建输出目录里的 ADB。
- [ ] 使用 `qsc::IDeviceManage` 启停设备，连接 `deviceConnected/deviceDisconnected` 信号。
- [ ] 中文 Doxygen 注释说明 ADB、WiFi 和投屏生命周期约束。

## Task 5: 实现投屏 Item

- [ ] `ScreenCastItem` 继承 `QQuickPaintedItem` 和 `qsc::DeviceObserver`。
- [ ] `onFrame()` 接收上游 YUV 帧，转换为可绘制图像后触发刷新。
- [ ] 鼠标事件映射到当前设备 `mouseEvent()`。
- [ ] 处理空状态、断开和帧尺寸变化。

## Task 6: 实现 QML 页面

- [ ] `Main.qml` 改为 2x2 `GridLayout`。
- [ ] 左上放 `ScreenCastItem`。
- [ ] 右上放设备、分辨率、USB/WiFi 连接和日志控件。
- [ ] 左下、右下保留功能占位，不接入业务。
- [ ] 控件保持桌面工具风格，触控/点击目标不小于 44px。

## Task 7: 验证

- [ ] 运行结构检查脚本，预期通过。
- [ ] 运行 Qt 配置命令。
- [ ] 运行 Qt 构建命令。
- [ ] 运行 `git status --short`，确认只包含本次任务相关改动。
