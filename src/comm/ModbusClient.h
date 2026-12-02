/**
 * @file ModbusClient.h
 * @brief 下位机 Modbus TCP 通信客户端头文件
 *
 * 负责维护与下位机的 TCP 长连接、定时轮询只读保持寄存器（100–127，共 28 个寄存器）、
 * 支持 FC 0x03（读保持寄存器）、FC 0x06（写单个寄存器）与 FC 0x10（写多个寄存器/float），
 * 具备接收缓冲区溢出保护、无响应超时断开检测，并维护寄存器 209（阀态）的当前位掩码状态。
 */

#pragma once

#include "comm/ModbusProtocol.h"

#include <QByteArray>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QVector>

/**
 * @brief 下位机只读保持寄存器（100–127）解析后的遥测数据结构
 */
struct ModbusTelemetry {
    quint16 heartbeat = 0;         ///< [Reg 100] 下位机运行心跳计数
    double fVoltageMv = 0.0;       ///< [Reg 101–102] 氟离子选择电极实时电压 (IEEE 754 float, mV)
    double clVoltageMv = 0.0;      ///< [Reg 103–104] 银/氯离子电极实时电压 (IEEE 754 float, mV)
    quint16 signalWord = 0;        ///< [Reg 106] 泵设备及水位运行信号字（按位定义）
    quint16 stirrerRpm = 0;        ///< [Reg 107] 搅拌电机当前转速 (rpm)
    quint16 syringeSteps = 0;      ///< [Reg 108] AgNO3 注射泵当前活塞位置（步数）
    quint16 fixedVolDone = 0;      ///< [Reg 109] 滴定池定容完毕标志（0=未完成/溢出，1=完成）
    double furnaceTempC = 0.0;     ///< [Reg 115–116] 当前校正后炉膛温度 (IEEE 754 float, ℃)
    quint16 heatDutyPct = 0;       ///< [Reg 117] 当前电炉加热占空比 (%)
    quint16 motorPosWord = 0;      ///< [Reg 118] 电机位置信号字（按位定义）
    double o2PressureKpa = 0.0;    ///< [Reg 120–121] 氧气压力传感器 (IEEE 754 float, kPa)
    double condenserTempC = 0.0;   ///< [Reg 122–123] 冷凝温度 (IEEE 754 float, ℃)
    double o2FlowMlMin = 0.0;      ///< [Reg 124–125] 氧气流量 (IEEE 754 float, mL/min)
    double carrierFlowMlMin = 0.0; ///< [Reg 126–127] 载气流量 (IEEE 754 float, mL/min)
};

/**
 * @brief Modbus TCP 客户端类
 */
class ModbusClient : public QObject {
    Q_OBJECT

public:
    explicit ModbusClient(QObject *parent = nullptr);

    /// 发起 TCP 连接并指定目标设备站号 (Unit ID)
    void connectToHost(const QString &ip, quint16 port, quint8 unitId);

    /// 主动断开连接并停止轮询定时器
    void disconnectFromHost();

    /// 更新当前 Modbus 设备站号 (Unit ID)
    void setUnitId(quint8 unitId);
    quint8 unitId() const { return m_unitId; }

    /// 判断当前是否已建立连接
    bool isConnected() const;

    /// 判断当前是否处于已连接或正在连接状态
    bool isConnectingOrConnected() const;

    /// 发送文本协议指令（仅用于暂无 Modbus 寄存器映射的辅助指令）
    bool sendRawText(const QByteArray &data);

    /// 发送一次保持寄存器 100–127（共 28 个寄存器）的读取请求
    void pollHoldingRegisters();

    /// 写单个保持寄存器 (FC 0x06)
    bool writeSingleRegister(quint16 addr, quint16 value);

    /// 写多个连续保持寄存器 (FC 0x10)
    bool writeMultipleRegisters(quint16 startAddr, const QVector<quint16> &values);

    /// 写 IEEE 754 单精度浮点数到连续两个保持寄存器 (FC 0x10)
    bool writeFloatRegister(quint16 startAddr, float value);

    /// 按位更新寄存器 209（阀态）并下发
    bool setValveStateBit(quint16 bitMask, bool open);

    /// 批量设置寄存器 209（所有阀与泵的联动状态字）并一次性下发 (FC 0x06)
    bool setValveStateWord(quint16 stateWord);

    /// 复位寄存器 209 所有阀态位为 0 并下发
    bool clearAllValveStates();

    /// 获取当前缓存的寄存器 209 阀态值
    quint16 cachedValveState() const { return m_valveState209; }

    /// 组装 Modbus TCP 读保持寄存器报文 (FC 0x03)
    static QByteArray buildReadHoldingRegs(quint16 transId, quint8 unitId, quint16 startAddr, quint16 qty);

    /// 组装 Modbus TCP 写单个寄存器报文 (FC 0x06)
    static QByteArray buildWriteSingleReg(quint16 transId, quint8 unitId, quint16 addr, quint16 val);

    /// 组装 Modbus TCP 写多个寄存器报文 (FC 0x10)
    static QByteArray buildWriteMultipleRegs(quint16 transId, quint8 unitId, quint16 startAddr, const QVector<quint16> &values);

    /// 将两个连续 16 位寄存器（Little-endian byte swap / CDAB：reg0 为低字 CD，reg1 为高字 AB）解码为 IEEE 754 单精度浮点数
    static float decodeModbusFloat(quint16 reg0, quint16 reg1);

    /// 将 IEEE 754 单精度浮点数编码为两个连续 16 位寄存器（Little-endian byte swap / CDAB：reg0 为低字 CD，reg1 为高字 AB）
    static void encodeModbusFloat(float val, quint16 &reg0, quint16 &reg1);

signals:
    void connected();                                        ///< TCP 连接成功信号
    void disconnected();                                     ///< TCP 连接断开信号
    void connectionError(const QString &errorMsg);           ///< TCP 通信错误信号
    void telemetryUpdated(const ModbusTelemetry &telemetry); ///< 遥测数据更新信号
    void logMessage(const QString &msg);                     ///< 通信日志消息信号

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);

private:
    /// 解析 28 个保持寄存器的原始值并触发 telemetryUpdated 信号
    void parseHoldingRegisters(const QVector<quint16> &regs);

    QTcpSocket *m_socket;            ///< 底层 TCP 套接字
    QTimer *m_pollTimer;             ///< 500ms 周期轮询定时器
    quint16 m_txId = 0;              ///< Modbus TCP 事务标识符 (Transaction ID)
    quint16 m_lastPollTxId = 0;      ///< 最近一次轮询请求 (FC 0x03) 的事务标识符
    int m_missedPolls = 0;           ///< 连续未收到有效 Modbus 应答的轮询计数
    quint8 m_unitId = 1;             ///< 设备站号 (Unit ID)
    quint16 m_valveState209 = 0;     ///< 缓存的寄存器 209 阀态掩码
    QByteArray m_rxBuffer;           ///< TCP 粘包/半包接收缓冲区
};
