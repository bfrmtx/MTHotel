project(test_edi LANGUAGES CXX)

add_executable(test_edi test_edi.cpp)
target_link_libraries(test_edi PRIVATE Eigen3::Eigen)
target_compile_definitions(test_edi PRIVATE EDI_TEST_DATA_DIR="${CPP_PROJECT_DIR}/data")
add_test(NAME test_edi COMMAND test_edi)
