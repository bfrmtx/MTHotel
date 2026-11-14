project(ats2survey_gui VERSION 1.0.0 LANGUAGES CXX)

add_executable(ats2survey_gui main.cpp converter_window.cpp converter_window.h)
target_link_libraries(ats2survey_gui PRIVATE Qt6::Widgets)
set_target_properties(ats2survey_gui PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

# The installed tools share bin; provide the same arrangement in the build tree.
set_target_properties(ats2survey PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_dependencies(ats2survey_gui ats2survey)

include(GNUInstallDirs)
if(WIN32 AND MSVC AND MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT)
    mthotel_install_windows_executable(ats2survey_gui GUI)
else()
install(TARGETS ats2survey_gui
    BUNDLE DESTINATION ${CMAKE_INSTALL_BINDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
endif()
