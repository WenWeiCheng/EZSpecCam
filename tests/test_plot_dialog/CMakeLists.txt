# PlotDialog is pure Qt Widgets (no QCustomPlot), so this stays a lightweight target.
add_executable(test_plot_dialog
    test_plot_dialog.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/dialogs/PlotDialog.cpp
)
target_include_directories(test_plot_dialog PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/dialogs
)
target_link_libraries(test_plot_dialog PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test
)
add_test(NAME test_plot_dialog COMMAND test_plot_dialog)
