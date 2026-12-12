cmake_minimum_required(VERSION 3.16)

project(TextViewer VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets LinguistTools)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets LinguistTools)

include(CTest)

set(TS_FILES TextViewer_zh_CN.ts)

set(PROJECT_SOURCES
        main.cpp
        mainwindow.cpp
        mainwindow.h
        mainwindow.ui
        utils.h
        config.h
        config.cpp
        aboutbox.h
        aboutbox.cpp
        aboutbox.ui
        recentlist.h
        recentdocument.h
        recentlist.cpp
        viewer.h viewer.cpp
        lineheightdialog.h lineheightdialog.cpp lineheightdialog.ui
        res/TextViewer.rc
        res/textviewer.qrc
        ${TS_FILES}
)

include_directories(${CMAKE_SOURCE_DIR})

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(TextViewer
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
# Define target properties for Android with Qt 6 as:
#    set_property(TARGET TextViewer APPEND PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR
#                 ${CMAKE_CURRENT_SOURCE_DIR}/android)
# For more information, see https://doc.qt.io/qt-6/qt-add-executable.html#target-creation

    # qt_add_lupdate(
    #     TS_FILES ${TS_FILES}
    #     SOURCE_TARGETS ${PROJECT_NAME}
    # )

    qt_add_translations(
        TextViewer
        TS_FILES ${TS_FILES}
    )

    # add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_lupdate)
else()
    if(ANDROID)
        add_library(TextViewer SHARED
            ${PROJECT_SOURCES}
        )
# Define properties for Android with Qt 5 after find_package() calls as:
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    else()
        add_executable(TextViewer
            ${PROJECT_SOURCES}
        )
    endif()

    qt5_create_translation(QM_FILES ${CMAKE_SOURCE_DIR} ${TS_FILES})
endif()

target_link_libraries(TextViewer PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)

function(deploy_qt_runtime target_name)
    if(WIN32 AND QT_VERSION_MAJOR EQUAL 6)
        get_target_property(QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
        get_filename_component(QT_BIN_DIR "${QMAKE_EXECUTABLE}" DIRECTORY)
        find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${QT_BIN_DIR}")

        if(WINDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET ${target_name} POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --dir "$<TARGET_FILE_DIR:${target_name}>"
                    "$<TARGET_FILE:${target_name}>"
                COMMENT "Deploying Qt runtime dependencies for ${target_name}"
            )
        else()
            message(WARNING "windeployqt not found; ${target_name} may not run outside Qt Creator.")
        endif()
    endif()
endfunction()

deploy_qt_runtime(TextViewer)

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
if(${QT_VERSION} VERSION_LESS 6.1.0)
  set(BUNDLE_ID_OPTION MACOSX_BUNDLE_GUI_IDENTIFIER com.example.TextViewer)
endif()
set_target_properties(TextViewer PROPERTIES
    ${BUNDLE_ID_OPTION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

include(GNUInstallDirs)
install(TARGETS TextViewer
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(TextViewer)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
