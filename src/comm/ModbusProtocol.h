/**
 * @file ModbusProtocol.h
 * @brief 氟氯联测测试平台 Modbus TCP 通信协议寄存器地址与位定义
 *
 * 严格对应《氟氯联测测试平台通信协议20261201-1.xlsx》：
 * - 只读保持寄存器（数据上行）：100–127（共 28 个寄存器）
 * - 只写保持寄存器（数据下行）：200–250
 * - 寄存器 106（RUN-FB）、118（STM-POS）与 209（VALVE-SET）按位定义
 */

#pragma once

#include <QtGlobal>

namespace ModbusProtocol {

// ============================================================================
// 只读保持寄存器地址（数据上行：100–127，float 占用连续 2 个寄存器）
// ============================================================================
namespace ReadReg {
    constexpr quint16 Heartbeat          = 100; ///< unsigned short: 下位机心跳
    constexpr quint16 FVoltageFloat      = 101; ///< float (101–102): F 电极电压 (mV)
    constexpr quint16 ClVoltageFloat     = 103; ///< float (103–104): CL 电极电压 (mV)
    constexpr quint16 SignalWord         = 106; ///< unsigned short (RUN-FB): 泵设备及水位运行信号（按位定义）
    constexpr quint16 StirrerRpm         = 107; ///< unsigned short (BLDC1-SPD): 搅拌电机转速 (rpm)
    constexpr quint16 SyringePosSteps    = 108; ///< unsigned short (SP1-POS): AgNO3 注射泵当前活塞位置 (步数)
    constexpr quint16 FixedVolDone       = 109; ///< unsigned short (LS1): 滴定池定容完毕 (0=未完成/溢出, 1=完成)
    constexpr quint16 FurnaceTempFloat   = 115; ///< float (115–116, FT1): 当前炉温（校正后, ℃）
    constexpr quint16 HeatDutyPct        = 117; ///< unsigned short: 当前加热占空比 (%)
    constexpr quint16 MotorPosWord       = 118; ///< unsigned short (STM-POS): 电机位置信号（按位定义）
    constexpr quint16 O2PressureFloat    = 120; ///< float (120–121, PT1): 氧气压力传感器 (kPa)
    constexpr quint16 CondenserTempFloat = 122; ///< float (122–123, PT100-1): 冷凝温度 (℃)
    constexpr quint16 O2FlowFloat        = 124; ///< float (124–125, MFM1): 氧气流量 (mL/min)
    constexpr quint16 CarrierFlowFloat   = 126; ///< float (126–127, MFM2): 载气流量 (mL/min)

    constexpr quint16 PollStartAddr      = 100; ///< 批量轮询起始地址
    constexpr quint16 PollCount          = 28;  ///< 批量轮询寄存器数量 (100–127)
}

// ============================================================================
// 只写保持寄存器地址（数据下行：200–250，float 占用连续 2 个寄存器）
// ============================================================================
namespace WriteReg {
    constexpr quint16 BufferPumpTurns       = 200; ///< unsigned short (PLP1-LAP): TISAB缓冲液柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 H2SO4PumpTurns        = 201; ///< unsigned short (PLP3-LAP): H2SO4柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 NaFPumpTurns          = 202; ///< unsigned short (PLP2-LAP): NaF柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 NaClPumpTurns         = 203; ///< unsigned short (PLP4-LAP): NaCl柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 FixedVolPumpSpeed     = 204; ///< unsigned short (PP2-SPD): 滴定池定容蠕动泵速度 (rpm)
    constexpr quint16 StirrerSetRpm         = 205; ///< unsigned short (BLDC1-SET): 搅拌电机转速设定值 (rpm)
    constexpr quint16 StartFixedVol         = 207; ///< unsigned short (VM-CMD): 定容指令 (0=停止定容, 1=开始定容)
    constexpr quint16 ElectrodeSwitch       = 208; ///< unsigned short (ELECTRODE-SW): 电极切换 (0=全断开, 1=F电极, 2=Cl电极)
    constexpr quint16 ValveState            = 209; ///< unsigned short (VALVE-SET): 阀态控制（按位定义：1开启, 0关闭）

    // AgNO3 注射泵控制 (210–213)
    constexpr quint16 SyringeCmd            = 210; ///< SP1-INIT: 1=左初始化, 2=右初始化, 3=抽满, 4=暂停, 5=查当前位置(在108查看)
    constexpr quint16 SyringePushSteps      = 211; ///< SP1-PUSH: 推进步数
    constexpr quint16 SyringeDrawSteps      = 212; ///< SP1-PULL: 抽取步数
    constexpr quint16 SyringeBacklash       = 213; ///< SP1-SET: 设置背隙值

    // 推水蠕动泵 / 开盖电机 / 送样推杆 (214–221)
    constexpr quint16 WaterPumpFwdSteps     = 214; ///< PP1-CW: 推水蠕动泵正转步数
    constexpr quint16 WaterPumpRevSteps     = 215; ///< PP1-CCW: 推水蠕动泵反转步数
    constexpr quint16 WaterPumpSpeed        = 216; ///< PP1-SPD: 推水蠕动泵速度 (mL/min)
    constexpr quint16 LidMotorFwdSteps      = 217; ///< STM2-CW: 开盖电机正转步数
    constexpr quint16 LidMotorRevSteps      = 218; ///< STM2-CCW: 开盖电机反转步数
    constexpr quint16 LidPusherSpeed        = 219; ///< STM1&2-SPD: 开盖电机/送样推杆电机速度
    constexpr quint16 PusherFwdSteps        = 220; ///< STM1-CW: 送样推杆电机正转步数
    constexpr quint16 PusherRevSteps        = 221; ///< STM1-CCW: 送样推杆电机反转步数

    // 三轴进样器电机 (222–228)
    constexpr quint16 XAxisFwdSteps         = 222; ///< STM3-CW: X轴电机正转步数
    constexpr quint16 XAxisRevSteps         = 223; ///< STM3-CCW: X轴电机反转步数
    constexpr quint16 YAxisFwdSteps         = 224; ///< STM4-CW: Y轴电机正转步数
    constexpr quint16 YAxisRevSteps         = 225; ///< STM4-CCW: Y轴电机反转步数
    constexpr quint16 ZAxisFwdSteps         = 226; ///< STM5-CW: Z轴电机正转步数
    constexpr quint16 ZAxisRevSteps         = 227; ///< STM5-CCW: Z轴电机反转步数
    constexpr quint16 XYZAxisSpeed          = 228; ///< STM3&4&5-SPD: X/Y/Z 轴电机速度

    // 温控、PID 与气路/冷凝设定 (230–248)
    constexpr quint16 ManualHeatDuty        = 230; ///< 手动设置占空比 (% 步进 1%)
    constexpr quint16 ManualHeatFreq        = 231; ///< 手动设置频率 (Hz, 默认 ×0.1)
    constexpr quint16 HeatingEnable         = 232; ///< 开始升温 (0=停止升温, 1=开始升温)
    constexpr quint16 TargetTempFloat       = 233; ///< float (233–234): 目标温度值 (℃)
    constexpr quint16 TempOffsetFloat       = 235; ///< float (235–236): 温度补偿值 (℃)
    constexpr quint16 PidKpFloat            = 237; ///< float (237–238): PID 比例系数 kp
    constexpr quint16 PidKiFloat            = 239; ///< float (239–240): PID 积分系数 ki
    constexpr quint16 PidKdFloat            = 241; ///< float (241–242): PID 微分系数 kd
    constexpr quint16 O2FlowSetFloat        = 243; ///< float (243–244, FPV1-SET): 氧气流量设置 (mL/min)
    constexpr quint16 CarrierFlowSetFloat   = 245; ///< float (245–246, FPV2-SET): 载气流量设置 (mL/min)
    constexpr quint16 CondenserTempSetFloat = 247; ///< float (247–248, TEC1-SET): 冷凝温度设置 (℃)

    constexpr quint16 PumpResetValue        = 0xFFFF; ///< 柱塞泵复位指令值 (65535)
}

// ============================================================================
// 寄存器 106（RUN-FB：泵设备及水位运行信号，1=有效, 0=无效）按位定义
// ============================================================================
namespace Reg106Bit {
    constexpr quint16 BufferPumpInit   = (1u << 0);  ///< bit0 (PLP1-INIT): TISAB 缓冲液柱塞泵复位信号
    constexpr quint16 NaFPumpInit      = (1u << 1);  ///< bit1 (PLP2-INIT): NaF 溶液柱塞泵复位信号
    constexpr quint16 H2SO4PumpInit    = (1u << 2);  ///< bit2 (PLP3-INIT): H2SO4 溶液柱塞泵复位信号
    constexpr quint16 NaClPumpInit     = (1u << 3);  ///< bit3 (PLP4-INIT): NaCl 溶液柱塞泵复位信号
    constexpr quint16 TitrationWater   = (1u << 4);  ///< bit4 (LS2): 滴定模块通道是否有水
    constexpr quint16 SteamWater       = (1u << 5);  ///< bit5 (LS3): 水蒸气通道是否有水
    constexpr quint16 HydroWater       = (1u << 6);  ///< bit6 (LS4): 水解模块通道是否有水
    constexpr quint16 CondenserWater   = (1u << 7);  ///< bit7 (LS5): 冷凝模块通道是否有水
    constexpr quint16 BufferPumpRun    = (1u << 8);  ///< bit8 (PLP1-FB): TISAB 缓冲液柱塞泵运行状态
    constexpr quint16 H2SO4PumpRun     = (1u << 9);  ///< bit9 (PLP2-FB): H2SO4 柱塞泵运行状态
    constexpr quint16 AgNO3SyringeRun  = (1u << 10); ///< bit10 (PLP3-FB): AgNO3 注射泵运行状态
    constexpr quint16 NaFPumpRun       = (1u << 11); ///< bit11 (PLP4-FB): NaF 柱塞泵运行状态
}

// ============================================================================
// 寄存器 118（STM-POS：电机位置信号，1=有效, 0=无效）按位定义
// ============================================================================
namespace Reg118Bit {
    constexpr quint16 PusherInit   = (1u << 0); ///< bit0 (STM1-INIT): 送样电机复位信号
    constexpr quint16 PusherInPos  = (1u << 1); ///< bit1 (STM1-INP): 送样电机到位信号
    constexpr quint16 LidInit      = (1u << 2); ///< bit2 (STM2-INIT): 开盖电机复位信号（完全打开）
    constexpr quint16 LidInPos     = (1u << 3); ///< bit3 (STM2-INP): 开盖电机到位信号（完全关闭）
    constexpr quint16 XAxisInit    = (1u << 4); ///< bit4 (STM3-INIT): X轴复位信号
    constexpr quint16 XAxisInPos   = (1u << 5); ///< bit5 (STM3-INP): X轴到位信号
    constexpr quint16 YAxisInit    = (1u << 6); ///< bit6 (STM4-INIT): Y轴复位信号
    constexpr quint16 YAxisInPos   = (1u << 7); ///< bit7 (STM4-INP): Y轴到位信号
    constexpr quint16 ZAxisInit    = (1u << 8); ///< bit8 (STM5-INIT): Z轴复位信号
    constexpr quint16 ZAxisInPos   = (1u << 9); ///< bit9 (STM5-INP): Z轴到位信号
}

// ============================================================================
// 寄存器 209（VALVE-SET：阀态控制，1=开启/2号杯, 0=关闭/1号杯）按位定义
// ============================================================================
namespace Reg209Bit {
    constexpr quint16 O2MainValve        = (1u << 0);  ///< bit0 (SV1-SET): 氧气总阀
    constexpr quint16 Cup1PushValve      = (1u << 1);  ///< bit1 (SV2-SET): 1号集液杯推送阀
    constexpr quint16 Cup2PushValve      = (1u << 2);  ///< bit2 (SV3-SET): 2号集液杯推送阀
    constexpr quint16 PinchValve1        = (1u << 3);  ///< bit3 (PV1-SET): 夹管阀1（检炉膛气密性）
    constexpr quint16 DrainValve         = (1u << 4);  ///< bit4 (PV2-SET): 滴定池排放阀
    constexpr quint16 BufferVentValve    = (1u << 5);  ///< bit5 (PV3-SET): 夹管阀3（缓冲瓶排气）
    constexpr quint16 VacuumPump         = (1u << 6);  ///< bit6 (VP1-SET): 真空泵1（缓冲瓶抽气）
    constexpr quint16 CupWashPump        = (1u << 7);  ///< bit7 (DP1-SET): 集液杯清洗泵
    constexpr quint16 TitrationWashPump  = (1u << 8);  ///< bit8 (DP2-SET): 滴定池清洗泵
    constexpr quint16 CondenserCircPump  = (1u << 9);  ///< bit9 (CP1-SET): 冷凝循环泵
    constexpr quint16 ThreeWayCupWash    = (1u << 10); ///< bit10 (TWV1-SET): 集液杯清洗泵切换阀（0:1号杯|1:2号杯）
    constexpr quint16 ThreeWayCupCollect = (1u << 11); ///< bit11 (TWV2-SET): 集液杯收集选择切换阀（0:1号杯|1:2号杯）
    constexpr quint16 ThreeWayCupPush    = (1u << 12); ///< bit12 (TWV3-SET): 集液杯推送选择切换阀（0:1号杯|1:2号杯）
}

} // namespace ModbusProtocol
