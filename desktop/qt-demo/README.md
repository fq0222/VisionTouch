# VisionTouch Qt Demo

这是一个最小 Qt 6.11 + QML 桌面演示工程，用于验证本地 Qt SDK、MinGW、CMake、Ninja 和 VS Code 链路。

## 构建

在仓库根目录执行：

```powershell
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --preset qt-mingw-debug
E:\Program\QTCore\Tools\CMake_64\bin\cmake.exe --build --preset qt-mingw-debug
```

## 运行

```powershell
.\out\build\qt-mingw-debug\desktop\qt-demo\VisionTouchQtDemo.exe
```
