# QtScrcpy Vendor 记录

## 来源

- 主仓库：`https://github.com/barry-ran/QtScrcpy`
- 主仓库分支：`dev`
- 主仓库提交：`3e8892649d1a36982197f4fd3664bc1321bb13b2`
- 子模块仓库：`https://github.com/barry-ran/QtScrcpyCore`
- 子模块提交：`cef8558255b2f90461dad21c062e240aeba18f23`
- 拉取日期：`2026-06-23`
- 拉取方式：浅克隆主仓后初始化 `QtScrcpy/QtScrcpyCore` 子模块，并移除 vendored 目录内的 `.git` 元数据。

## 集成范围

VisionTouch 当前需要以下能力：

- Android 设备实时投屏。
- 鼠标点击和拖动控制。
- 通过 `DeviceParams.maxSize` 设置投屏分辨率。
- USB 连接和 WiFi 连接。

上游 Widgets 主界面仅作为参考，不作为 VisionTouch 主页面入口。VisionTouch 使用 QML 页面和自有 C++ 桥接层调用 `QtScrcpyCore`。

## 维护约束

- 第三方源码默认保持原样，避免把业务逻辑写入 vendor 目录。
- 必要适配优先放在 `desktop/qt-demo/src/screencast/` 或外层 CMake。
- 更新上游版本时，同步更新本文件中的提交号，并重新验证 CMake 配置和构建。
- 保留上游 `LICENSE`，当前许可证为 Apache-2.0。
