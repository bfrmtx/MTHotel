project(test_ats2survey_gui LANGUAGES CXX)

add_executable(test_ats2survey_gui
    test_ats2survey_gui.cpp
    ${QT6_PROJECT_DIR}/ats2survey_gui/converter_window.cpp
)
target_include_directories(test_ats2survey_gui PRIVATE ${QT6_PROJECT_DIR}/ats2survey_gui)
target_link_libraries(test_ats2survey_gui PRIVATE Qt6::Widgets)
set_target_properties(test_ats2survey_gui PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_dependencies(test_ats2survey_gui ats2survey)
