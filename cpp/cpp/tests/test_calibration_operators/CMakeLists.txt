project(test_calibration_operators LANGUAGES CXX)

add_executable(test_calibration_operators test_calibration_operators.cpp)
add_executable(test_cal_synthetic test_cal_synthetic.cpp)
add_executable(test_cal_stat_and_db test_cal_stat_and_db.cpp
    ${CPP_PROJECT_DIR}/include/cal/calstat_and_db/calibration_collection.cpp
    ${CPP_PROJECT_DIR}/include/cal/calstat_and_db/fgs_calibration_db.cpp)
target_link_libraries(test_cal_stat_and_db PRIVATE read_cal_xml sqlite3)
target_compile_definitions(test_cal_stat_and_db PRIVATE CAL_TEST_DATA_DIR="${CPP_PROJECT_DIR}/data")
add_executable(test_sqlite_handler test_sqlite_handler.cpp)
target_link_libraries(test_sqlite_handler PRIVATE sqlite3)
