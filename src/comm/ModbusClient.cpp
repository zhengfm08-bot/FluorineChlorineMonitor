/**
 * @file ModbusClient.cpp
 * @brief 下位机 Modbus TCP 通信客户端实现
 */

#include "ModbusClient.h"

#include <cstring>

namespace {
constexpr int kMaxRxBufferBytes = 4096; ///< 接收缓冲区最大字节数，防止残包无限增长
constexpr int kMaxMissedPolls = 10;     ///< 连续 10 次轮询（5 秒）无应答则判定为半开断线
} // namespace

ModbusClient::ModbusClient(QObject *parent)
    : QObject(parent),
      m_socket(new QTcpSocket(this)),
      m_pollTimer(new QTimer(this)) {
    connect(m_pollTimer, &QTimer::timeout, this, &ModbusClient::pollHoldingRegisters);
    connect(m_socket, &QTcpSocket::connected, this, &ModbusClient::onSocketConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &ModbusClient::onSocketDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ModbusClient::onSocketReadyRead);

#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(m_socket, &QTcpSocket::errorOccurred, this, &ModbusClient::onSocketError);
#else
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
            this, &ModbusClient::onSocketError);
#endif
}

void ModbusClient::connectToHost(const QString &ip, quint16 port, quint8 unitId) {
    m_unitId = unitId;
    m_rxBuffer.clear();
    m_missedPolls = 0;
    m_socket->connectToHost(ip, port);
}

void ModbusClient::disconnectFromHost() {
    m_pollTimer->stop();
    m_rxBuffer.clear();
    m_missedPolls = 0;
    m_socket->abort();
}

void ModbusClient::setUnitId(quint8 unitId) {
    m_unitId = unitId;
}

bool ModbusClient::isConnected() const {
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

bool ModbusClient::isConnectingOrConnected() const {
    return m_socket->state() == QAbstractSocket::ConnectedState ||
           m_socket->state() == QAbstractSocket::ConnectingState;
}

bool ModbusClient::sendRawText(const QByteArray &data) {
    if (!isConnected()) return false;
    m_socket->write(data);
    m_socket->flush();
    return true;
}

void ModbusClient::pollHoldingRegisters() {
    if (!isConnected()) return;

    if (++m_missedPolls > kMaxMissedPolls) {
        m_pollTimer->stop();
        m_rxBuffer.clear();
        m_missedPolls = 0;
        emit logMessage("Modbus 通信超时：连续 5 秒未收到下位机应答，已断开重同步");
        emit connectionError("下位机响应超时（TCP 半开或设备离线）");
        m_socket->abort();
        return;
    }

    // 读取只读保持寄存器 100–127（共 28 个寄存器）
    m_lastPollTxId = ++m_txId;
    const QByteArray frame = buildReadHoldingRegs(m_lastPollTxId, m_unitId,
                                                  ModbusProtocol::ReadReg::PollStartAddr,
                                                  ModbusProtocol::ReadReg::PollCount);
    m_socket->write(frame);
    m_socket->flush();
}

bool ModbusClient::writeSingleRegister(quint16 addr, quint16 value) {
    if (!isConnected()) return false;
    const QByteArray frame = buildWriteSingleReg(++m_txId, m_unitId, addr, value);
    m_socket->write(frame);
    m_socket->flush();
    return true;
}

bool ModbusClient::writeMultipleRegisters(quint16 startAddr, const QVector<quint16> &values) {
    if (!isConnected() || values.isEmpty()) return false;
    const QByteArray frame = buildWriteMultipleRegs(++m_txId, m_unitId, startAddr, values);
    m_socket->write(frame);
    m_socket->flush();
    return true;
}

bool ModbusClient::writeFloatRegister(quint16 startAddr, float value) {
    quint16 reg0 = 0, reg1 = 0;
    encodeModbusFloat(value, reg0, reg1);
    return writeMultipleRegisters(startAddr, {reg0, reg1});
}

bool ModbusClient::setValveStateBit(quint16 bitMask, bool open) {
    if (open) {
        m_valveState209 |= bitMask;
    } else {
        m_valveState209 &= static_cast<quint16>(~bitMask);
    }
    return writeSingleRegister(ModbusProtocol::WriteReg::ValveState, m_valveState209);
}

bool ModbusClient::setValveStateWord(quint16 stateWord) {
    m_valveState209 = stateWord;
    return writeSingleRegister(ModbusProtocol::WriteReg::ValveState, m_valveState209);
}

bool ModbusClient::clearAllValveStates() {
    m_valveState209 = 0;
    return writeSingleRegister(ModbusProtocol::WriteReg::ValveState, 0);
}

QByteArray ModbusClient::buildReadHoldingRegs(quint16 transId, quint8 unitId, quint16 startAddr, quint16 qty) {
    QByteArray pdu;
    pdu.append(static_cast<char>(0x03)); // FC 0x03: 读保持寄存器
    pdu.append(static_cast<char>((startAddr >> 8) & 0xFF));
    pdu.append(static_cast<char>(startAddr & 0xFF));
    pdu.append(static_cast<char>((qty >> 8) & 0xFF));
    pdu.append(static_cast<char>(qty & 0xFF));

    const quint16 lenField = static_cast<quint16>(1 + pdu.size());
    QByteArray adu;
    adu.append(static_cast<char>((transId >> 8) & 0xFF));
    adu.append(static_cast<char>(transId & 0xFF));
    adu.append(static_cast<char>(0x00));
    adu.append(static_cast<char>(0x00));
    adu.append(static_cast<char>((lenField >> 8) & 0xFF));
    adu.append(static_cast<char>(lenField & 0xFF));
    adu.append(static_cast<char>(unitId));
    adu.append(pdu);
    return adu;
}

QByteArray ModbusClient::buildWriteSingleReg(quint16 transId, quint8 unitId, quint16 addr, quint16 val) {
    QByteArray pdu;
    pdu.append(static_cast<char>(0x06)); // FC 0x06: 写单个保持寄存器
    pdu.append(static_cast<char>((addr >> 8) & 0xFF));
    pdu.append(static_cast<char>(addr & 0xFF));
    pdu.append(static_cast<char>((val >> 8) & 0xFF));
    pdu.append(static_cast<char>(val & 0xFF));

    const quint16 lenField = static_cast<quint16>(1 + pdu.size());
    QByteArray adu;
    adu.append(static_cast<char>((transId >> 8) & 0xFF));
    adu.append(static_cast<char>(transId & 0xFF));
    adu.append(static_cast<char>(0x00));
    adu.append(static_cast<char>(0x00));
    adu.append(static_cast<char>((lenField >> 8) & 0xFF));
    adu.append(static_cast<char>(lenField & 0xFF));
    adu.append(static_cast<char>(unitId));
    adu.append(pdu);
    return adu;
}

QByteArray ModbusClient::buildWriteMultipleRegs(quint16 transId, quint8 unitId, quint16 startAddr,
                                                const QVector<quint16> &values) {
    const quint16 qty = static_cast<quint16>(values.size());
    const quint8 byteCount = static_cast<quint8>(qty * 2);

    QByteArray pdu;
    pdu.append(static_cast<char>(0x10)); // FC 0x10: 写多个保持寄存器
    pdu.append(static_cast<char>((startAddr >> 8) & 0xFF));
    pdu.append(static_cast<char>(startAddr & 0xFF));
    pdu.append(static_cast<char>((qty >> 8) & 0xFF));
    pdu.append(static_cast<char>(qty & 0xFF));
    pdu.append(static_cast<char>(byteCount));
    for (quint16 v : values) {
        pdu.append(static_cast<char>((v >> 8) & 0xFF));
        pdu.append(static_cast<char>(v & 0xFF));
    }

    const quint16 lenField = static_cast<quint16>(1 + pdu.size());
    QByteArray adu;
    adu.append(static_cast<char>((transId >> 8) & 0xFF));
    adu.append(static_cast<char>(transId & 0xFF));
    adu.append(static_cast<char>(0x00));
    adu.append(static_cast<char>(0x00));
    adu.append(static_cast<char>((lenField >> 8) & 0xFF));
    adu.append(static_cast<char>(lenField & 0xFF));
    adu.append(static_cast<char>(unitId));
    adu.append(pdu);
    return adu;
}

float ModbusClient::decodeModbusFloat(quint16 reg0, quint16 reg1) {
    // Little-endian byte swap (CDAB): 第一个寄存器 reg0 为低16位 (CD)，第二个寄存器 reg1 为高16位 (AB)
    const quint32 raw = (static_cast<quint32>(reg1) << 16) | static_cast<quint32>(reg0);
    float val = 0.0f;
    std::memcpy(&val, &raw, sizeof(float));
    return val;
}

void ModbusClient::encodeModbusFloat(float val, quint16 &reg0, quint16 &reg1) {
    // Little-endian byte swap (CDAB): 第一个寄存器 reg0 存低16位 (CD)，第二个寄存器 reg1 存高16位 (AB)
    quint32 raw = 0;
    std::memcpy(&raw, &val, sizeof(float));
    reg0 = static_cast<quint16>(raw & 0xFFFF);
    reg1 = static_cast<quint16>((raw >> 16) & 0xFFFF);
}

void ModbusClient::onSocketConnected() {
    m_rxBuffer.clear();
    m_missedPolls = 0;
    emit connected();
    pollHoldingRegisters();
    m_pollTimer->start(500);
}

void ModbusClient::onSocketDisconnected() {
    m_pollTimer->stop();
    m_rxBuffer.clear();
    m_missedPolls = 0;
    emit disconnected();
}

void ModbusClient::onSocketError(QAbstractSocket::SocketError) {
    m_pollTimer->stop();
    m_rxBuffer.clear();
    m_missedPolls = 0;
    emit connectionError(m_socket->errorString());
}

void ModbusClient::onSocketReadyRead() {
    m_rxBuffer.append(m_socket->readAll());

    // 防止异常数据或残包导致缓冲区无限膨胀
    if (m_rxBuffer.size() > kMaxRxBufferBytes) {
        m_rxBuffer.clear();
        emit logMessage("Modbus 接收缓冲区超过 4KB 上限，已清空重同步");
        return;
    }

    while (m_rxBuffer.size() >= 8) {
        const quint16 protoId = (static_cast<quint8>(m_rxBuffer[2]) << 8) | static_cast<quint8>(m_rxBuffer[3]);
        const quint16 lenField = (static_cast<quint8>(m_rxBuffer[4]) << 8) | static_cast<quint8>(m_rxBuffer[5]);

        if (protoId != 0 || lenField < 2 || lenField > 260) {
            m_rxBuffer.clear();
            break;
        }

        const int totalLen = 6 + lenField;
        if (m_rxBuffer.size() < totalLen) break;

        const QByteArray frame = m_rxBuffer.left(totalLen);
        m_rxBuffer.remove(0, totalLen);

        const quint8 rxUnitId = static_cast<quint8>(frame[6]);
        if (rxUnitId != m_unitId && rxUnitId != 0) {
            continue;
        }

        m_missedPolls = 0;

        const quint8 fc = static_cast<quint8>(frame[7]);
        if (fc == 0x03 && frame.size() >= 9) {
            const quint8 byteCount = static_cast<quint8>(frame[8]);
            constexpr int expectedCount = ModbusProtocol::ReadReg::PollCount;
            if (frame.size() >= 9 + byteCount && byteCount == expectedCount * 2) {
                QVector<quint16> regs;
                regs.reserve(expectedCount);
                for (int i = 0; i < expectedCount; ++i) {
                    const quint16 hi = static_cast<quint8>(frame[9 + i * 2]);
                    const quint16 lo = static_cast<quint8>(frame[10 + i * 2]);
                    regs.append((hi << 8) | lo);
                }
                parseHoldingRegisters(regs);
            }
        } else if ((fc & 0x80) != 0 && frame.size() >= 9) {
            const quint8 exCode = static_cast<quint8>(frame[8]);
            emit logMessage(QString("Modbus 异常响应: FC=0x%1, Exc=0x%2")
                                .arg(fc & 0x7F, 2, 16, QChar('0'))
                                .arg(exCode, 2, 16, QChar('0')).toUpper());
        }
        // FC 0x06 / 0x10 正常应答帧已在拆包中安全消费
    }
}

void ModbusClient::parseHoldingRegisters(const QVector<quint16> &regs) {
    if (regs.size() < ModbusProtocol::ReadReg::PollCount) return;

    ModbusTelemetry telemetry;
    telemetry.heartbeat        = regs[0];                                                   // Reg 100: 心跳
    telemetry.fVoltageMv       = static_cast<double>(decodeModbusFloat(regs[1], regs[2]));   // Reg 101–102: F电极 mV
    telemetry.clVoltageMv      = static_cast<double>(decodeModbusFloat(regs[3], regs[4]));   // Reg 103–104: Cl电极 mV
    telemetry.signalWord       = regs[6];                                                   // Reg 106: 泵及水位信号字
    telemetry.stirrerRpm       = regs[7];                                                   // Reg 107: 搅拌转速
    telemetry.syringeSteps     = regs[8];                                                   // Reg 108: 注射泵步数
    telemetry.fixedVolDone     = regs[9];                                                   // Reg 109: 定容完成标志
    telemetry.furnaceTempC     = static_cast<double>(decodeModbusFloat(regs[15], regs[16])); // Reg 115–116: 炉温 ℃
    telemetry.heatDutyPct      = regs[17];                                                  // Reg 117: 加热占空比 %
    telemetry.motorPosWord     = regs[18];                                                  // Reg 118: 电机位置信号字
    telemetry.o2PressureKpa    = static_cast<double>(decodeModbusFloat(regs[20], regs[21])); // Reg 120–121: 氧气压力 kPa
    telemetry.condenserTempC   = static_cast<double>(decodeModbusFloat(regs[22], regs[23])); // Reg 122–123: 冷凝温度 ℃
    telemetry.o2FlowMlMin      = static_cast<double>(decodeModbusFloat(regs[24], regs[25])); // Reg 124–125: 氧气流量 mL/min
    telemetry.carrierFlowMlMin = static_cast<double>(decodeModbusFloat(regs[26], regs[27])); // Reg 126–127: 载气流量 mL/min

    emit telemetryUpdated(telemetry);
}
