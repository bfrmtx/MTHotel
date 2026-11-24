project(test_survey_create LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
include(${CMAKE_SOURCE_DIR}/cmake/rpath.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/out_of_tree_build.cmake)
include_directories(${CMAKE_SOURCE_DIR}/cpp/pt/ptspc_lib)


# Add test source file(s)
add_executable(test_survey_create test_survey_create.cpp)

target_link_libraries(test_survey_create PRIVATE fftw3)
add_test(NAME test_survey_unicode COMMAND test_survey_create --unicode)
set_tests_properties(test_survey_unicode PROPERTIES TIMEOUT 60)

if(WIN32 AND MSVC AND MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT)
    mthotel_install_windows_executable(${PROJECT_NAME})
else()
    install(TARGETS ${PROJECT_NAME} DESTINATION ${CMAKE_INSTALL_PREFIX}/bin)
endif()
