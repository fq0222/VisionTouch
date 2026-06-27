cmake_minimum_required(VERSION 3.24)

project(VisionTouch LANGUAGES CXX)

include(CTest)

set(VISIONTOUCH_QTSCRCPY_ROOT "${CMAKE_SOURCE_DIR}/third_party/QtScrcpy")

add_subdirectory(desktop/visiontouch)
