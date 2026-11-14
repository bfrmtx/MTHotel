project(test_ediplotter LANGUAGES CXX)

add_executable(test_ediplotter
    test_ediplotter.cpp
    ${QT6_PROJECT_DIR}/ediplotter/ediplotter.cpp
    ${QT6_PROJECT_DIR}/ediplotter/ediplotter.h
)
set_target_properties(test_ediplotter PROPERTIES AUTOMOC ON)
target_include_directories(test_ediplotter PRIVATE
    ${QT6_PROJECT_DIR}/ediplotter
    ${QT6_PROJECT_DIR}/qcustomplot
)
target_compile_definitions(test_ediplotter PRIVATE EDI_TEST_DATA_DIR="${CPP_PROJECT_DIR}/data")
target_link_libraries(test_ediplotter PRIVATE Eigen3::Eigen Qt6::Widgets qcustomplot)
add_test(NAME test_ediplotter COMMAND test_ediplotter ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(test_ediplotter PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
