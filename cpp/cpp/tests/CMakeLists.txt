project(MTHotel)
# Add subdirectories
add_subdirectory(test_utc_time)
add_subdirectory(test_survey_create)
add_subdirectory(test_ptspc)
add_subdirectory(test_prz_sum)
add_subdirectory(test_pst_spectra)
add_subdirectory(test_channel_osr)
add_subdirectory(test_calibration_operators)
add_subdirectory(test_edi)
if(TARGET cal-plot)
    add_subdirectory(test_cal_plotter)
endif()
if(TARGET ats2survey_gui)
    add_subdirectory(test_ats2survey_gui)
endif()
if(TARGET ediplotter)
    add_subdirectory(test_ediplotter)
endif()
if(TARGET tsplotter_atss)
    add_executable(test_tsplotter
        test_tsplotter.cpp
        ${QT6_PROJECT_DIR}/tsplotter/tsplotter.cpp
        ${QT6_PROJECT_DIR}/tsplotter/atssplot.cpp
        ${QT6_PROJECT_DIR}/tsplotter/tplot.cpp
        ${QT6_PROJECT_DIR}/tsplotter/tsplotter.h
        ${QT6_PROJECT_DIR}/tsplotter/atssplot.h
        ${QT6_PROJECT_DIR}/tsplotter/tplot.h
    )
    set_target_properties(test_tsplotter PROPERTIES AUTOMOC ON RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/bin)
    target_include_directories(test_tsplotter PRIVATE
        ${QT6_PROJECT_DIR}/tsplotter
        ${QT6_PROJECT_DIR}/qcustomplot
    )
    target_compile_definitions(test_tsplotter PRIVATE MTHOTEL_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    target_link_libraries(test_tsplotter PRIVATE Qt6::Widgets qcustomplot math_vector raw_spectra sqlite3 fftw3 qt_survey_tree)
    add_test(NAME test_tsplotter COMMAND test_tsplotter)
    set_tests_properties(test_tsplotter PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
endif()
