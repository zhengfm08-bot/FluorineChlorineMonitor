/**
 * @file AnalyzerMainWindow.h
 * @brief 智能氟氯元素分析仪上位机主窗口头文件
 *
 * 负责组织左侧导航栏与右侧多页面容器（QStackedWidget），
 * 持有全局 ModbusClient 实例并将下位机遥测数据及日志信号分发至各功能子页面。
 */

#pragma once

#include "comm/ModbusClient.h"

#include <QListWidget>
#include <QMainWindow>
#include <QStackedWidget>

class ExperimentPage;
class CommPage;
class ParamsPage;
class DebugPage;
class StandardsMethodsPage;

/**
 * @brief 主窗口类
 */
class AnalyzerMainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit AnalyzerMainWindow(QWidget *parent = nullptr);

private slots:
    /// 接收 ModbusClient 解析后的实时遥测数据并同步刷新各子页面
    void onTelemetryUpdated(const ModbusTelemetry &telemetry);

private:
    /// 构建左侧导航栏与右侧多页面栈布局
    void setupUi();

    /// 建立导航切换、遥测分发与跨页面日志转发信号槽连接
    void setupConnections();

    ModbusClient *m_modbusClient = nullptr;  ///< 下位机 Modbus TCP 通信客户端
    QListWidget *m_navList = nullptr;        ///< 左侧功能模块导航列表
    QStackedWidget *m_pageStack = nullptr;   ///< 右侧页面切换堆栈容器

    ExperimentPage *m_experimentPage = nullptr;             ///< 实验界面（数据表、实时曲线、运行状态）
    CommPage *m_commPage = nullptr;                         ///< 通讯参数界面（IP/端口/站号、模块拓扑、报文日志）
    ParamsPage *m_paramsPage = nullptr;                     ///< 参数设置界面（温控曲线、推杆/杯体/泵参数）
    DebugPage *m_debugPage = nullptr;                       ///< 硬件调试界面（水解与滴定模块单步控制）
    StandardsMethodsPage *m_standardsMethodsPage = nullptr; ///< 标样和方法界面（标样管理与拟合曲线）

    int m_modbusSampleTick = 0;                             ///< 遥测采样序号（用于实时曲线 X 轴递增）
};
