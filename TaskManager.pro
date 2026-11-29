QT += core gui widgets sql
CONFIG += c++17
TARGET = taskmanager
TEMPLATE = app

win32 {
    TARGET = TaskManager
    LIBS += -lpsapi -lshell32 -ladvapi32
    win32-msvc*: QMAKE_CXXFLAGS += /utf-8
}

HEADERS += \
    Models.h \
    SystemCollector.h \
    MetricsCalculator.h \
    ProcessController.h \
    ConfigLogger.h \
    ChartWidget.h \
    EventsDialog.h \
    MainWindow.h

SOURCES += \
    main.cpp \
    SystemCollector.cpp \
    MetricsCalculator.cpp \
    ProcessController.cpp \
    ConfigLogger.cpp \
    ChartWidget.cpp \
    EventsDialog.cpp \
    MainWindow.cpp

FORMS += \
    MainWindow.ui

unix:!macx: LIBS += -lstdc++fs

