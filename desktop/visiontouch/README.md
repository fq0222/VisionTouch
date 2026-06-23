# VisionTouch 桌面端

这是 VisionTouch 的 Qt 6.11 + QML 桌面工程，负责承载投屏、设备连接和后续自动化控制界面。

## 构建

在仓库根目录执行：

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug
```

## 运行

```powershell
.\out\build\qt-mingw-debug\desktop\visiontouch\VisionTouch.exe
```
