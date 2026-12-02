cmake_minimum_required(VERSION 3.16)
project(FluorineChlorineMonitor VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 开启 Qt 自动处理 UI、信号槽和资源文件
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# 查找 Qt6 或 Qt5 核心库、串口库、网络库、图表库和数据库模块
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets SerialPort Network Charts Sql)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets SerialPort Network Charts Sql)

set(PROJECT_SOURCES
    src/main.cpp
    src/style/AppStyle.h
    src/models/ExperimentModels.h
    src/db/DatabaseManager.h
    src/db/DatabaseManager.cpp
    src/comm/ModbusProtocol.h
    src/comm/ModbusClient.h
    src/comm/ModbusClient.cpp
    src/ui/AnalyzerMainWindow.h
    src/ui/AnalyzerMainWindow.cpp
    src/ui/ChartAxisHelper.h
    src/ui/pages/PlaceholderPage.h
    src/ui/pages/ExperimentPage.h
    src/ui/pages/ExperimentPage.cpp
    src/ui/pages/CommPage.h
    src/ui/pages/CommPage.cpp
    src/ui/pages/ParamsPage.h
    src/ui/pages/ParamsPage.cpp
    src/ui/pages/DebugPage.h
    src/ui/pages/DebugPage.cpp
    src/ui/pages/SchematicView.h
    src/ui/pages/SchematicView.cpp
    src/ui/pages/StandardsMethodsPage.h
    src/ui/pages/StandardsMethodsPage.cpp
    src/workflow/TitrationWorkflow.h
    src/workflow/TitrationWorkflow.cpp
    resources/schematics.qrc
)

# 添加可执行文件
add_executable(FluorineChlorineMonitor ${PROJECT_SOURCES})

target_include_directories(FluorineChlorineMonitor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# 链接 Qt 库
target_link_libraries(FluorineChlorineMonitor PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::SerialPort
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Charts
    Qt${QT_VERSION_MAJOR}::Sql
)
