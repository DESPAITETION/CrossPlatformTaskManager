cmake_minimum_required(VERSION 3.16)
project(CrossPlatformTaskManager VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)

# Поддержка Qt6 (Windows 11) и Qt5 (Astra Linux 1.7)
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Sql)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Sql)

set(PROJECT_SOURCES
    main.cpp
    Models.h
    SystemCollector.h
    SystemCollector.cpp
    MetricsCalculator.h
    MetricsCalculator.cpp
    ProcessController.h
    ProcessController.cpp
    ConfigLogger.h
    ConfigLogger.cpp
    ChartWidget.h
    ChartWidget.cpp
    EventsDialog.h
    EventsDialog.cpp
    MainWindow.h
    MainWindow.cpp
    MainWindow.ui
)

if(WIN32)
    add_executable(TaskManager WIN32 ${PROJECT_SOURCES})
    target_link_libraries(TaskManager PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Sql psapi shell32 advapi32)
    if(MSVC)
        target_compile_options(TaskManager PRIVATE /utf-8)
    endif()
    set(TARGET_NAME TaskManager)
else()
    add_executable(taskmanager ${PROJECT_SOURCES})
    target_link_libraries(taskmanager PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Sql)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
        target_link_libraries(taskmanager PRIVATE stdc++fs)
    endif()
    set(TARGET_NAME taskmanager)
endif()

# Автоматическое копирование app_config.json и schema.sql рядом с исполняемым файлом
add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/app_config.json"
        "$<TARGET_FILE_DIR:${TARGET_NAME}>/app_config.json"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/schema.sql"
        "$<TARGET_FILE_DIR:${TARGET_NAME}>/schema.sql"
)
