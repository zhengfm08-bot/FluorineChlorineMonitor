/**
 * @file DebugPage.h
 * @brief 【硬件调试】页面头文件（基于原理图交互式联动预设与确认执行）
 *
 * 将水解模块与滴定模块原理图作为交互式画布：
 * - 在原理图对应器件位置实时显示传感器读数、限位状态、水位信号与阀泵开关状态；
 * - 单击开关阀/三通阀/泵仅切换“待执行（预设）”选中状态，不会点击即直接启动；
 * - 支持多个阀和泵同时选中进行联动测试，点击“确认执行”按钮后统一下发启动。
 */

#pragma once

#include "comm/ModbusClient.h"
#include "ui/pages/SchematicView.h"

#include <QCheckBox>
#include <QHash>
#include <QLabel>
#include <QMap>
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

    /// 获取当前已确认下发的寄存器 209 阀泵状态字
    quint16 committedValveState() const;

    /// 设定某个阀/泵（Reg 209）的待执行状态（不立即下发，需点击“确认执行”）
    void setPendingValveBit(const QString &nodeId, quint16 bitMask, bool open);

    /// 刷新单个阀/泵节点在原理图上的显示（区分已生效状态与“待执行”预设状态）
    void refreshValveNodeDisplay(const QString &nodeId, quint16 bitMask);

    /// 刷新全部阀/泵节点、复选框与顶部/面板待执行汇总显示
    void refreshAllValveDisplays();

    /// 确认执行所有已选中的待联动阀和泵，统一打包下发启动
    void commitPendingLinkage();

    /// 撤销所有尚未执行的阀和泵预设更改，恢复为当前已下发状态
    void cancelPendingLinkage();

    /// 下发单个 Modbus 保持寄存器 (FC 0x06) 或在离线时记录模拟日志
    void writeModbusReg(quint16 regAddr, quint16 value, const QString &desc);

    /// 下发 float 类型 Modbus 保持寄存器 (FC 0x10) 或在离线时记录模拟日志
    void writeModbusFloatReg(quint16 regAddr, float value, const QString &desc);

    /// 下发暂无寄存器映射的文本辅助指令（或离线模拟）
    void sendDebugCommand(const QString &cmd, const QString &desc);

    void appendLog(const QString &line);

    ModbusClient *m_client;
    ModbusTelemetry m_lastTelemetry;
    quint16 m_simValveState209 = 0;     ///< 已确认下发的 Reg 209 阀态掩码（离线或本地镜像）
    quint16 m_pendingValveState209 = 0; ///< 待确认执行的 Reg 209 阀泵联动预设掩码
    QMap<QString, quint16> m_pendingPlungerActions; ///< 待确认执行的柱塞泵联动动作 (nodeId -> 圈数或 0xFFFF)
    bool m_simGripperOpen = true;
    int m_selectedElectrode = 0;

    // 顶部栏与模块切换、联动确认执行按钮
    QPushButton *m_hydroTabBtn = nullptr;
    QPushButton *m_titraTabBtn = nullptr;
    QLabel *m_reg106Label = nullptr;
    QLabel *m_reg118Label = nullptr;
    QLabel *m_reg209Label = nullptr;
    QPushButton *m_confirmExecBtn = nullptr;
    QPushButton *m_cancelPendingBtn = nullptr;

    // 原理图画布
    QStackedWidget *m_canvasStack = nullptr;
    SchematicView *m_hydroView = nullptr;
    SchematicView *m_titraView = nullptr;

    // 右侧控制检查器面板
    QLabel *m_inspTitleLabel = nullptr;
    QLabel *m_inspSubLabel = nullptr;
    QStackedWidget *m_inspStack = nullptr;
    QString m_selectedNodeId;

    // 检查器动态控件引用（阀与泵联动面板）
    QLabel *m_valveInfoLabel = nullptr;
    QPushButton *m_valveOpenBtn = nullptr;
    QPushButton *m_valveCloseBtn = nullptr;
    QLabel *m_pendingSummaryLabel = nullptr;
    QPushButton *m_inspConfirmBtn = nullptr;
    QPushButton *m_inspCancelBtn = nullptr;
    QHash<QString, QCheckBox *> m_valveCheckBoxes;
    QString m_activeValveNodeId;

    QLabel *m_motorStatusLabel = nullptr;
    QSpinBox *m_motorStepsSpin = nullptr;
    QSpinBox *m_motorSpeedSpin = nullptr;
    QString m_activeMotorNodeId;

    QLabel *m_plungerStatusLabel = nullptr;
    QSpinBox *m_plungerTurnsSpin = nullptr;
    QPushButton *m_plungerConfirmBtn = nullptr;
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
