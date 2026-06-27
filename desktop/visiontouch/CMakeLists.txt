cmake_minimum_required(VERSION 3.24)

find_package(Qt6 6.11 REQUIRED COMPONENTS Quick QuickControls2 Widgets Network OpenGL OpenGLWidgets Multimedia Concurrent)

qt_standard_project_setup(REQUIRES 6.11)

set(QSC_DEPLOY_PATH "${CMAKE_CURRENT_BINARY_DIR}")
add_subdirectory(
    "${VISIONTOUCH_QTSCRCPY_ROOT}/QtScrcpy/QtScrcpyCore"
    "${CMAKE_BINARY_DIR}/third_party/QtScrcpyCore"
)

qt_add_executable(VisionTouch
    src/main.cpp
    src/script/catalog/taskcatalog.cpp
    src/script/catalog/taskcatalog.h
    src/script/action/actionrouter.cpp
    src/script/action/actionrouter.h
    src/script/frame/framesnapshotstore.cpp
    src/script/frame/framesnapshotstore.h
    src/script/frame/multideviceframecollector.cpp
    src/script/frame/multideviceframecollector.h
    src/script/gamescriptcontroller.cpp
    src/script/gamescriptcontroller.h
    src/script/model/scriptmodels.cpp
    src/script/model/scriptmodels.h
    src/script/model/scriptjsonloader.cpp
    src/script/model/scriptjsonloader.h
    src/script/ocr/ocrworkerclient.cpp
    src/script/ocr/ocrworkerclient.h
    src/script/runtime/deviceruntime.cpp
    src/script/runtime/deviceruntime.h
    src/script/runtime/teamruntime.cpp
    src/script/runtime/teamruntime.h
    src/script/runtime/teameventbus.cpp
    src/script/runtime/teameventbus.h
    src/script/vision/visionengine.cpp
    src/script/vision/visionengine.h
    src/script/vision/visiondiagnostic.h
    src/screencast/screencastcontroller.cpp
    src/screencast/screencastcontroller.h
    src/screencast/screencastitem.cpp
    src/screencast/screencastitem.h
)

qt_add_qml_module(VisionTouch
    URI VisionTouch
    VERSION 1.0
    QML_FILES
        qml/Main.qml
)

target_link_libraries(VisionTouch
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Widgets
        Qt6::Network
        Qt6::OpenGL
        Qt6::OpenGLWidgets
        Qt6::Multimedia
        Qt6::Concurrent
        QtScrcpyCore
)

set_target_properties(VisionTouch PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    WIN32_EXECUTABLE TRUE
)

if(BUILD_TESTING)
    find_package(Qt6 6.11 REQUIRED COMPONENTS Test)

    qt_add_executable(VisionTouchRuntimeTests
        tests/tst_scriptruntime.cpp
        src/script/catalog/taskcatalog.cpp
        src/script/catalog/taskcatalog.h
        src/script/gamescriptcontroller.cpp
        src/script/gamescriptcontroller.h
        src/script/action/actionrouter.cpp
        src/script/action/actionrouter.h
        src/script/frame/framesnapshotstore.cpp
        src/script/frame/framesnapshotstore.h
        src/script/model/scriptmodels.cpp
        src/script/model/scriptmodels.h
        src/script/model/scriptjsonloader.cpp
        src/script/model/scriptjsonloader.h
        src/script/ocr/ocrworkerclient.cpp
        src/script/ocr/ocrworkerclient.h
        src/script/runtime/deviceruntime.cpp
        src/script/runtime/deviceruntime.h
        src/script/runtime/teamruntime.cpp
        src/script/runtime/teamruntime.h
        src/script/runtime/teameventbus.cpp
        src/script/runtime/teameventbus.h
        src/script/vision/visionengine.cpp
        src/script/vision/visionengine.h
        src/script/vision/visiondiagnostic.h
    )

    target_link_libraries(VisionTouchRuntimeTests
        PRIVATE
            Qt6::Test
            Qt6::Gui
            Qt6::Concurrent
            QtScrcpyCore
    )

    set_target_properties(VisionTouchRuntimeTests PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        WIN32_EXECUTABLE FALSE
    )

    add_test(NAME VisionTouchRuntimeTests COMMAND VisionTouchRuntimeTests)

    qt_add_executable(VisionTouchFrameCollectorTests
        tests/tst_multideviceframecollector.cpp
        src/script/frame/framesnapshotstore.cpp
        src/script/frame/framesnapshotstore.h
        src/script/frame/multideviceframecollector.cpp
        src/script/frame/multideviceframecollector.h
    )

    target_link_libraries(VisionTouchFrameCollectorTests
        PRIVATE
            Qt6::Test
            Qt6::Gui
            QtScrcpyCore
    )

    set_target_properties(VisionTouchFrameCollectorTests PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        WIN32_EXECUTABLE FALSE
    )

    add_test(NAME VisionTouchFrameCollectorTests COMMAND VisionTouchFrameCollectorTests)

    qt_add_executable(VisionTouchScriptLoaderTests
        tests/tst_scriptjsonloader.cpp
        src/script/model/scriptjsonloader.cpp
        src/script/model/scriptjsonloader.h
        src/script/model/scriptmodels.cpp
        src/script/model/scriptmodels.h
    )

    target_link_libraries(VisionTouchScriptLoaderTests
        PRIVATE
            Qt6::Test
            Qt6::Core
    )

    set_target_properties(VisionTouchScriptLoaderTests PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        WIN32_EXECUTABLE FALSE
    )

    add_test(NAME VisionTouchScriptLoaderTests COMMAND VisionTouchScriptLoaderTests)

    qt_add_executable(VisionTouchTaskCatalogTests
        tests/tst_taskcatalog.cpp
        src/script/catalog/taskcatalog.cpp
        src/script/catalog/taskcatalog.h
        src/script/model/scriptjsonloader.cpp
        src/script/model/scriptjsonloader.h
        src/script/model/scriptmodels.cpp
        src/script/model/scriptmodels.h
    )

    target_link_libraries(VisionTouchTaskCatalogTests
        PRIVATE
            Qt6::Test
            Qt6::Core
    )

    set_target_properties(VisionTouchTaskCatalogTests PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        WIN32_EXECUTABLE FALSE
    )

    add_test(NAME VisionTouchTaskCatalogTests COMMAND VisionTouchTaskCatalogTests)
endif()
