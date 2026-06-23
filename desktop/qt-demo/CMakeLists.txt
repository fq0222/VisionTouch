cmake_minimum_required(VERSION 3.24)

find_package(Qt6 6.11 REQUIRED COMPONENTS Quick QuickControls2)

qt_standard_project_setup(REQUIRES 6.11)

qt_add_executable(VisionTouchQtDemo
    src/main.cpp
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
)

set_target_properties(VisionTouchQtDemo PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    WIN32_EXECUTABLE TRUE
)
