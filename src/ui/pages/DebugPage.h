/**
 * @file DebugPage.h
 * @brief 【硬件调试】页面头文件（基于原理图交互式显示与操作）
 *
 * 将水解模块与滴定模块原理图作为交互式画布：
 * - 在原理图对应器件位置实时显示传感器读数、限位状态、水位信号与阀泵开关状态；
 * - 单击开关阀/三通阀/泵可直接切换状态，单击电机/柱塞泵/比例阀/温控/注射泵则在右侧面板调节参数并下发。
 */

#pragma once

#include "comm/ModbusClient.h"
#include "ui/pages/SchematicView.h"

#include <QHash>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QWidget>

/**
 * @brief 基于原理图的硬件交互调试页面
 */
class DebugPage : public QWidget {
    Q_OBJECT

public:
    explicit DebugPage(ModbusClient *client, QWidget *parent = nullptr);

public slots:
    /// 接收下位机 Modbus 遥测数据，刷新原理图上各传感器、水位与电机限位状态
    void updateTelemetry(const ModbusTelemetry &telemetry);

signals:
    /// 请求将实机调试指令同步记录到通讯日志页面
    void commLogRequested(const QString &msg);

private:
    void setupUi();
    void populateHydroNodes();
    void populateTitrationNodes();
    void setupInspectorPages();

    /// 处理原理图器件点击事件
    void onSchematicNodeClicked(const QString &moduleKey, const QString &nodeId);

    /// 刷新某阀态位（Reg 209）在原理图与面板上的显示
    void refreshValveNodeDisplay(const QString &nodeId, quint16 bitMask);

    /// 下发单个 Modbus 保持寄存器 (FC 0x06) 或在离线时记录模拟日志
    void writeModbusReg(quint16 regAddr, quint16 value, const QString &desc);

    /// 下发 float 类型 Modbus 保持寄存器 (FC 0x10) 或在离线时记录模拟日志
    void writeModbusFloatReg(quint16 regAddr, float value, const QString &desc);

    /// 按位更新寄存器 209（阀态）并在离线时记录模拟日志
    void writeModbusValveBit(quint16 bitMask, bool open, const QString &desc);

    /// 下发暂无寄存器映射的文本辅助指令（或离线模拟）
    void sendDebugCommand(const QString &cmd, const QString &desc);

    void appendLog(const QString &line);

    ModbusClient *m_client;
    ModbusTelemetry m_lastTelemetry;
    quint16 m_simValveState209 = 0; ///< 离线模拟时本地维护的 Reg 209 阀态掩码
    bool m_simGripperOpen = true;
    int m_selectedElectrode = 0;

    // 顶部栏与模块切换
    QPushButton *m_hydroTabBtn = nullptr;
    QPushButton *m_titraTabBtn = nullptr;
    QLabel *m_reg106Label = nullptr;
    QLabel *m_reg118Label = nullptr;
    QLabel *m_reg209Label = nullptr;

    // 原理图画布
    QStackedWidget *m_canvasStack = nullptr;
    SchematicView *m_hydroView = nullptr;
    SchematicView *m_titraView = nullptr;

    // 右侧控制检查器面板
    QLabel *m_inspTitleLabel = nullptr;
    QLabel *m_inspSubLabel = nullptr;
    QStackedWidget *m_inspStack = nullptr;
    QString m_selectedNodeId;

    // 检查器动态控件引用（按选中器件更新）
    QLabel *m_valveInfoLabel = nullptr;
    QPushButton *m_valveOpenBtn = nullptr;
    QPushButton *m_valveCloseBtn = nullptr;
    QString m_activeValveNodeId;

    QLabel *m_motorStatusLabel = nullptr;
    QSpinBox *m_motorStepsSpin = nullptr;
    QSpinBox *m_motorSpeedSpin = nullptr;
    QString m_activeMotorNodeId;

    QLabel *m_plungerStatusLabel = nullptr;
    QSpinBox *m_plungerTurnsSpin = nullptr;
    QString m_activePlungerNodeId;

    QLabel *m_flowLiveLabel = nullptr;
    QString m_activeFlowNodeId;

    QLabel *m_ft1LiveLabel = nullptr;
    QLabel *m_tec1LiveLabel = nullptr;
    QLabel *m_syrLiveLabel = nullptr;
    QLabel *m_stirLiveLabel = nullptr;
    QLabel *m_fixedVolLiveLabel = nullptr;
    QLabel *m_elecLiveLabel = nullptr;
    QLabel *m_sensorLiveLabel = nullptr;

    QPlainTextEdit *m_debugLogEdit = nullptr;
};
