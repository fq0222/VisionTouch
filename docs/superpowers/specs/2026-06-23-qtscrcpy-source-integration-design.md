# QtScrcpy 源码集成设计

## 目标

将 `barry-ran/QtScrcpy` 以源码形式纳入 VisionTouch，用于 Android 设备投屏、鼠标点击控制、投屏分辨率设置，以及 USB/WiFi 连接。页面继续使用 QML 实现，主窗口按 2x2 等分：左上投屏，右上投屏设置，左下和右下预留。

## 已确认决策

- 采用完整 vendored 源码方案：`QtScrcpy` 主仓和 `QtScrcpyCore` 子模块一起放入 `third_party/QtScrcpy/`。
- 记录来源版本，避免后续上游漂移造成不可复现构建。
- 不直接复用上游 Widgets 主窗口作为主界面；VisionTouch 自己提供 QML 页面和 C++ 桥接层。
- 第三方源码原则上保持原样，必要适配优先放在 VisionTouch 自有代码或外层 CMake 中。
- 不主动提交或推送，完成后等待用户审核。

## 源码来源

- QtScrcpy：`barry-ran/QtScrcpy`，`dev` 分支，提交 `3e8892649d1a36982197f4fd3664bc1321bb13b2`。
- QtScrcpyCore：`barry-ran/QtScrcpyCore`，子模块提交 `cef8558255b2f90461dad21c062e240aeba18f23`。
- 上游许可证：Apache-2.0，保留上游 `LICENSE` 和 README。

## 架构

`third_party/QtScrcpy/QtScrcpy/QtScrcpyCore` 负责编码流接收、ADB、scrcpy-server 推送、输入控制协议。VisionTouch 新增 `ScreenCastController` 作为 QML 可调用门面，负责设备刷新、USB/WiFi 连接、启动/停止投屏、状态日志和分辨率参数转换。

投屏显示由自定义 QML Item 承载。该 Item 在 C++ 层注册为 QML 类型，订阅 `qsc::DeviceObserver::onFrame()`，接收 YUV 帧后更新显示，同时把鼠标事件按显示尺寸和原始帧尺寸映射给 `qsc::IDevice::mouseEvent()`。

## 页面

主页面使用 `GridLayout` 两行两列，每个区域占 50% 宽高：

- 左上：投屏画面区域，空状态显示连接提示，连接后显示设备画面。
- 右上：设备刷新、设备选择、分辨率选择、USB 连接、WiFi IP/端口、WiFi 连接、停止投屏、运行日志。
- 左下：预留“脚本/动作区”占位。
- 右下：预留“识别/状态区”占位。

## 关键行为

- 刷新设备：调用上游 `AdbProcess` 执行 `adb devices`，将序列号列表暴露给 QML。
- USB 连接：选择 USB 序列号后组装 `qsc::DeviceParams`，通过 `IDeviceManage::connectDevice()` 启动服务。
- WiFi 连接：先通过 USB 获取设备 IP，可执行 `adb tcpip 5555`，再执行 `adb connect ip:port`，刷新设备列表后对 WiFi 序列号启动服务。
- 分辨率：QML 下拉值映射到 `DeviceParams.maxSize`，`0` 表示原始分辨率。
- 点击控制：投屏 Item 捕获鼠标按下、移动、释放事件，转给当前设备对象。

## 错误处理和日志

设备连接、断开、ADB 启动失败、server 文件缺失、WiFi 参数缺失、投屏启动失败都输出中文日志，并更新 QML 状态文本。日志包含设备序列号、动作类型、配置路径或异常摘要，不记录隐私数据。

## 验证

完成后运行：

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug
git status --short
```
