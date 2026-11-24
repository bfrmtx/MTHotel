project(ats2survey LANGUAGES CXX)


# for hybrid project - not used here
# Library
# add_library(ats2surv STATIC
#   ats2surv/ats2surv.cpp
#   ats2surv/ats2surv.hpp
# )
#

# Executable
add_executable(ats2survey main.cpp)
if(MINGW)
    target_link_options(ats2survey PRIVATE -municode)
endif()
#target_link_libraries(ats2survey PRIVATE ats2surv)
target_link_libraries (${PROJECT_NAME}
    PRIVATE tinyxml2
    PRIVATE sqlite3
    PRIVATE fftw3
    PRIVATE read_cal_xml
)
# Install the ats2survey executable
include(GNUInstallDirs)
if(WIN32 AND MSVC AND MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT)
    mthotel_install_windows_executable(ats2survey)
else()
install(TARGETS ats2survey
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
endif()
