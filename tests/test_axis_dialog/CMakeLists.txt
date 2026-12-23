cmake_minimum_required(VERSION 3.20)
project(test_axis_dialog)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 COMPONENTS Core Gui Widgets Test PrintSupport OpenGL REQUIRED)
find_package(OpenGL REQUIRED)

add_executable(test_axis_dialog
    test_axis_dialog.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/qcustomplot.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/Theme.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/services/AppSettings.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/services/AxisCalibration.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/dialogs/AxisDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/display/LineViewWidget.cpp
)

target_include_directories(test_axis_dialog PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/gui
    ${CMAKE_SOURCE_DIR}/src/gui/services
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/dialogs
    ${CMAKE_SOURCE_DIR}/src/core
)

target_compile_definitions(test_axis_dialog PRIVATE QCUSTOMPLOT_USE_OPENGL)

target_link_libraries(test_axis_dialog PRIVATE
    ezspeccam_core
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test Qt6::OpenGL Qt6::PrintSupport
    OpenGL::GL
)

add_test(NAME test_axis_dialog COMMAND test_axis_dialog)
