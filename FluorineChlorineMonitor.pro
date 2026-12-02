QT       += core gui widgets serialport network charts sql

CONFIG   += c++17

TARGET    = FluorineChlorineMonitor
TEMPLATE  = app

INCLUDEPATH += $$PWD/src

HEADERS  += \
    src/style/AppStyle.h \
    src/models/ExperimentModels.h \
    src/db/DatabaseManager.h \
    src/comm/ModbusProtocol.h \
    src/comm/ModbusClient.h \
    src/ui/AnalyzerMainWindow.h \
    src/ui/ChartAxisHelper.h \
    src/ui/pages/PlaceholderPage.h \
    src/ui/pages/ExperimentPage.h \
    src/ui/pages/CommPage.h \
    src/ui/pages/ParamsPage.h \
    src/ui/pages/DebugPage.h \
    src/ui/pages/SchematicView.h \
    src/ui/pages/StandardsMethodsPage.h \
    src/workflow/TitrationWorkflow.h

SOURCES  += \
    src/main.cpp \
    src/db/DatabaseManager.cpp \
    src/comm/ModbusClient.cpp \
    src/ui/AnalyzerMainWindow.cpp \
    src/ui/pages/ExperimentPage.cpp \
    src/ui/pages/CommPage.cpp \
    src/ui/pages/ParamsPage.cpp \
    src/ui/pages/DebugPage.cpp \
    src/ui/pages/SchematicView.cpp \
    src/ui/pages/StandardsMethodsPage.cpp \
    src/workflow/TitrationWorkflow.cpp

RESOURCES += \
    resources/schematics.qrc
