project(test_channel_osr LANGUAGES CXX)

add_executable(test_channel_osr test_channel_osr.cpp)
target_link_libraries(test_channel_osr PRIVATE tinyxml2 sqlite3 fftw3 read_cal_xml)
add_test(NAME test_channel_osr COMMAND test_channel_osr)
set_tests_properties(test_channel_osr PROPERTIES
    ENVIRONMENT "MTHotel_data=${CPP_PROJECT_DIR}/data"
    TIMEOUT 60)
