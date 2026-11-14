project(cal_stat_and_db LANGUAGES CXX)

add_executable(cal_stat_and_db
    main.cpp
    calibration_collection.cpp
    fgs_calibration_db.cpp
)
target_link_libraries(cal_stat_and_db PRIVATE read_cal_xml sqlite3)
if(WIN32 AND MSVC AND MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT)
    mthotel_install_windows_executable(cal_stat_and_db)
else()
    install(TARGETS cal_stat_and_db RUNTIME DESTINATION ${CMAKE_INSTALL_PREFIX}/bin)
endif()
