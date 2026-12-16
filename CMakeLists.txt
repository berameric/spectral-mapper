cmake_minimum_required(VERSION 3.20)
project(SpectralMapper VERSION 0.2.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(MSVC)
    add_compile_options(/utf-8)  # sources contain µ, °, ⁻¹
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets PrintSupport)

# Recent macOS SDKs no longer ship AGL, but Qt's OpenGL wrapper still asks for it.
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
    get_target_property(_gl_libs WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
    if(_gl_libs)
        list(FILTER _gl_libs EXCLUDE REGEX "AGL")
        set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "${_gl_libs}")
    endif()
endif()

# Hardware, scan and file code: no Qt, shared by the app and the tests.
add_library(mapper_core STATIC
    src/Controller.cpp
    src/Settings.cpp
    src/Log.cpp
    src/SpectrumFile.cpp
    src/SerialPort.cpp
    src/SimCamera.cpp
    src/AndorCamera.cpp
    src/SimStage.cpp
    src/Mdt693bStage.cpp
    src/KinesisStage.cpp)
target_include_directories(mapper_core PUBLIC src)
target_compile_definitions(mapper_core PUBLIC APP_VERSION="${PROJECT_VERSION}")
find_package(Threads REQUIRED)
target_link_libraries(mapper_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})  # dlopen for libandor.so
if(WIN32)
    target_compile_definitions(mapper_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# QCustomPlot 2.1.1 (GPL), same copy as mapping_standalone.
add_library(qcustomplot STATIC third_party/qcustomplot/qcustomplot.cpp third_party/qcustomplot/qcustomplot.h)
target_include_directories(qcustomplot PUBLIC third_party/qcustomplot)
target_link_libraries(qcustomplot PUBLIC Qt6::Widgets Qt6::PrintSupport)

set(APP_RESOURCES resources/resources.qrc)
if(WIN32)
    list(APPEND APP_RESOURCES resources/app_icon.rc)
endif()

qt_add_executable(SpectralMapper WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    ${APP_RESOURCES})
target_link_libraries(SpectralMapper PRIVATE mapper_core qcustomplot Qt6::Widgets)

enable_testing()
add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE mapper_core)
add_test(NAME core_tests COMMAND core_tests)

add_executable(scan_test tests/scan_test.cpp)
target_link_libraries(scan_test PRIVATE mapper_core)
add_test(NAME scan_test COMMAND scan_test)

if(UNIX)
    add_executable(mdt_test tests/mdt_test.cpp)
    target_link_libraries(mdt_test PRIVATE mapper_core)
    if(NOT APPLE)
        target_link_libraries(mdt_test PRIVATE util)  # openpty
    endif()
    add_test(NAME mdt_test COMMAND mdt_test)
endif()

# Developer tool, not shipped: renders the window to a PNG.
add_executable(ui_snapshot tests/ui_snapshot.cpp src/MainWindow.cpp src/MainWindow.h)
target_link_libraries(ui_snapshot PRIVATE mapper_core qcustomplot Qt6::Widgets)
