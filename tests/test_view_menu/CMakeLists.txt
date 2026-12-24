# View 菜单的分组（Plot / Axis 子菜单），以及主菜单与右键菜单共用同一组 QAction。
# MainWindowUi 只依赖 Qt Widgets，不需要把整个 GUI（含 QCustomPlot）编进来。
add_executable(test_view_menu
    test_view_menu.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/ui/MainWindowUi.cpp
)
target_include_directories(test_view_menu PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/gui
)
target_link_libraries(test_view_menu PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test
)
add_test(NAME test_view_menu COMMAND test_view_menu)
