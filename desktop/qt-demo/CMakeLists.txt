cmake_minimum_required(VERSION 3.24)

find_package(Qt6 6.11 REQUIRED COMPONENTS Quick QuickControls2 Widgets Network OpenGL OpenGLWidgets Multimedia)

qt_standard_project_setup(REQUIRES 6.11)

set(QSC_DEPLOY_PATH "${CMAKE_CURRENT_BINARY_DIR}")
add_subdirectory(
    "${VISIONTOUCH_QTSCRCPY_ROOT}/QtScrcpy/QtScrcpyCore"
    "${CMAKE_BINARY_DIR}/third_party/QtScrcpyCore"
)

qt_add_executable(VisionTouchQtDemo
    src/main.cpp
    src/screencast/screencastcontroller.cpp
    src/screencast/screencastcontroller.h
    src/screencast/screencastitem.cpp
    src/screencast/screencastitem.h
)

qt_add_qml_module(VisionTouchQtDemo
    URI VisionTouchDemo
    VERSION 1.0
    QML_FILES
        qml/Main.qml
)

target_link_libraries(VisionTouchQtDemo
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Widgets
        Qt6::Network
        Qt6::OpenGL
        Qt6::OpenGLWidgets
        Qt6::Multimedia
        QtScrcpyCore
)

set_target_properties(VisionTouchQtDemo PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    WIN32_EXECUTABLE TRUE
)
