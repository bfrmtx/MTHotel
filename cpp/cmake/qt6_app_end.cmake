if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt_add_executable(${PROJECT_NAME}
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
endif()
# target_link_libraries(${PROJECT_NAME}
#     # adds Core and Gui automatically
#     PRIVATE Qt${QT_VERSION_MAJOR}::Widgets
# )
# IF(TARGET Qt6::PrintSupport)
#     target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::PrintSupport)
# ENDIF()

# # Handle qcustomplot linking if configured
# IF(QCUSTOMPLOT_USE_OPENGL)
#     target_link_libraries(${PROJECT_NAME}
#         PRIVATE Qt${QT_VERSION_MAJOR}::OpenGL
#     )
#     IF(WIN32)
#         target_link_libraries(${PROJECT_NAME} PRIVATE OpenGL32)
#     ENDIF()
# ENDIF()

# target_link_libraries(${PROJECT_NAME}
#     PRIVATE Qt${QT_VERSION_MAJOR}::Widgets
#     PRIVATE qcustomplot
# )

# # could be set if libraries from earlier projects are needed
# target_link_directories(${PROJECT_NAME} PRIVATE ${CMAKE_INSTALL_PREFIX}/lib )


set_target_properties(${PROJECT_NAME} PROPERTIES
    ${BUNDLE_ID_OPTION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

include(GNUInstallDirs)
if(WIN32 AND MSVC AND MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT)
    mthotel_install_windows_executable(${PROJECT_NAME} GUI)
else()
install(TARGETS ${PROJECT_NAME}
    BUNDLE DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
endif()

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(${PROJECT_NAME})
endif()
