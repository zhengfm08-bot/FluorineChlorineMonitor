/**
 * @file DebugPage.h
 * @brief 【硬件调试】页面头文件
 *
 * 严格对应《氟氯通讯协议.csv》只写寄存器（200–250）及信号/阀态位定义（106 & 209）：
 * - 水解模块：三轴进样器（222–228）、夹爪、送样推杆与开盖电机（217–221）、
 *   推水蠕动泵（214–216）、气路比例阀与开关电磁阀（含 209 bit9 夹管阀）、手动温控（230–232）。
 * - 滴定模块：定容超声与定容蠕动泵（204/207/109）、搅拌电机（205）、电极切换（208）、
 *   AgNO3 注射泵（210–212）、滴定阀泵（209 bit7/bit8）及四路试剂柱塞泵（200–203）。
 */

#pragma once

#include "comm/ModbusClient.h"

#include <QLabel>
#include <QPlainTextEdit>
#include <QWidget>

/**
 * @brief 硬件单步调试页面
 */
class DebugPage : public QWidget {
    Q_OBJECT

public:
    explicit DebugPage(ModbusClient *client, QWidget *parent = nullptr);

public slots:
    /// 接收下位机 Modbus 遥测数据，刷新定容超声传感器 [Reg 109] 与信号字 [Reg 106]
    void updateTelemetry(const ModbusTelemetry &telemetry);

signals:
    /// 请求将实机调试指令同步记录到通讯日志页面
    void commLogRequested(const QString &msg);

private:
    void setupUi();

    /// 下发单个 Modbus 保持寄存器 (FC 0x06) 或在离线时记录模拟日志
    void writeModbusReg(quint16 regAddr, quint16 value, const QString &desc);

    /// 按位更新寄存器 209（阀态）并在离线时记录模拟日志
    void writeModbusValveBit(quint16 bitMask, bool open, const QString &desc);

    /// 下发暂无寄存器映射的文本辅助指令（或离线模拟）
    void sendDebugCommand(const QString &cmd, const QString &desc);

    ModbusClient *m_client;
    QLabel *m_ultraSigLabel = nullptr;        ///< 定容超声传感器状态徽章 [Reg 109]
    QLabel *m_reg106Label = nullptr;          ///< 综合信号字十六进制显示 [Reg 106]
    QPlainTextEdit *m_debugLogEdit = nullptr; ///< 硬件调试指令与信号反馈日志框
};
