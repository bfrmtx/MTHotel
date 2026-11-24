project(gen_flist LANGUAGES CXX)

add_executable(gen_flist main.cpp)

include(GNUInstallDirs)
if(WIN32 AND MSVC AND MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT)
    mthotel_install_windows_executable(gen_flist)
else()
    install(TARGETS gen_flist RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
