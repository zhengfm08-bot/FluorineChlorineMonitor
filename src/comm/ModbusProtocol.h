/**
 * @file ModbusProtocol.h
 * @brief 氟氯分析仪 Modbus TCP 通信协议寄存器地址与位定义
 *
 * 严格对应《氟氯通讯协议.csv》：
 * - 只读保持寄存器（数据上行）：100–125
 * - 只写保持寄存器（数据下行）：200–250
 * - 寄存器 106（信号状态）与寄存器 209（阀态控制）按位定义
 */

#pragma once

#include <QtGlobal>

namespace ModbusProtocol {

// ============================================================================
// 只读保持寄存器地址（数据上行：100–125，float 占用连续 2 个寄存器）
// ============================================================================
namespace ReadReg {
    constexpr quint16 Heartbeat       = 100; ///< unsigned short: 下位机心跳
    constexpr quint16 FVoltageFloat   = 101; ///< float (101–102): F 电极电压 (mV)
    constexpr quint16 ClVoltageFloat  = 103; ///< float (103–104): CL 电极电压 (mV)
    constexpr quint16 SignalWord      = 106; ///< unsigned short: 执行信号字（按位定义）
    constexpr quint16 StirrerRpm      = 107; ///< unsigned short: 搅拌电机转速 (rpm)
    constexpr quint16 SyringePosSteps = 108; ///< unsigned short: AgNO3 注射泵当前活塞位置 (步数)
    constexpr quint16 FixedVolDone    = 109; ///< unsigned short: 定容完毕标志
    constexpr quint16 FurnaceTempFloat = 115;///< float (115–116): 当前炉温（校正后, ℃）
    constexpr quint16 HeatDutyPct     = 117; ///< unsigned short: 当前加热占空比 (%)

    constexpr quint16 PollStartAddr   = 100; ///< 批量轮询起始地址
    constexpr quint16 PollCount       = 26;  ///< 批量轮询寄存器数量 (100–125)
}

// ============================================================================
// 只写保持寄存器地址（数据下行：200–250，float 占用连续 2 个寄存器）
// ============================================================================
namespace WriteReg {
    constexpr quint16 BufferPumpTurns   = 200; ///< unsigned short: 缓冲液柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 H2SO4PumpTurns    = 201; ///< unsigned short: H2SO4柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 NaFPumpTurns      = 202; ///< unsigned short: NaF柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 NaClPumpTurns     = 203; ///< unsigned short: NaCl柱塞泵 (圈数; 1圈=200uL; 0xFFFF=复位)
    constexpr quint16 FixedVolPumpSpeed = 204; ///< unsigned short: 定容蠕动泵速度 (300–600)
    constexpr quint16 StirrerSetRpm     = 205; ///< unsigned short: 搅拌电机转速设定值 (300–1000 rpm)
    constexpr quint16 StartFixedVol     = 207; ///< unsigned short: 开始定容 (写 1 开始定容)
    constexpr quint16 ElectrodeSwitch   = 208; ///< unsigned short: 电极切换 (0=全断开, 1=F电极, 2=CL电极)
    constexpr quint16 ValveState        = 209; ///< unsigned short: 阀态控制（按位定义：1打开, 0关闭）

    // AgNO3 注射泵控制 (210–213)
    constexpr quint16 SyringeCmd        = 210; ///< 1=左初始化, 2=右初始化, 3=抽满, 4=暂停, 5=查位置(更新108)
    constexpr quint16 SyringePushSteps  = 211; ///< 推进步数
    constexpr quint16 SyringeDrawSteps  = 212; ///< 抽取步数
    constexpr quint16 SyringeBacklash   = 213; ///< 背隙补偿值

    // 推水蠕动泵 / 开盖电机 / 送样推杆 (214–221)
    constexpr quint16 WaterPumpFwdSteps = 214; ///< 推水蠕动泵正转步数
    constexpr quint16 WaterPumpRevSteps = 215; ///< 推水蠕动泵反转步数
    constexpr quint16 WaterPumpSpeed    = 216; ///< 推水蠕动泵速度 (300–600)
    constexpr quint16 LidMotorFwdSteps  = 217; ///< 开盖电机正转步数
    constexpr quint16 LidMotorRevSteps  = 218; ///< 开盖电机反转步数
    constexpr quint16 LidPusherSpeed    = 219; ///< 开盖电机/送样推杆电机速度 (300–600)
    constexpr quint16 PusherFwdSteps    = 220; ///< 送样推杆电机正转步数
    constexpr quint16 PusherRevSteps    = 221; ///< 送样推杆电机反转步数

    // 三轴进样器电机 (222–228)
    constexpr quint16 XAxisFwdSteps     = 222; ///< X轴电机正转步数
    constexpr quint16 XAxisRevSteps     = 223; ///< X轴电机反转步数
    constexpr quint16 YAxisFwdSteps     = 224; ///< Y轴电机正转步数
    constexpr quint16 YAxisRevSteps     = 225; ///< Y轴电机反转步数
    constexpr quint16 ZAxisFwdSteps     = 226; ///< Z轴电机正转步数
    constexpr quint16 ZAxisRevSteps     = 227; ///< Z轴电机反转步数
    constexpr quint16 XYZAxisSpeed      = 228; ///< X/Y/Z 轴电机速度

    // 温控与 PID 参数 (230–242)
    constexpr quint16 ManualHeatDuty    = 230; ///< 手动设置占空比 (% 步进 1%)
    constexpr quint16 ManualHeatFreq    = 231; ///< 手动设置频率 (Hz, 默认 ×0.1)
    constexpr quint16 HeatingEnable     = 232; ///< 开始升温 (0=停止升温, 1=开始升温)
    constexpr quint16 TargetTempFloat   = 233; ///< float (233–234): 目标温度值 (℃)
    constexpr quint16 TempOffsetFloat   = 235; ///< float (235–236): 温度补偿值 (℃)
    constexpr quint16 PidKpFloat        = 237; ///< float (237–238): PID 比例系数 kp
    constexpr quint16 PidKiFloat        = 239; ///< float (239–240): PID 积分系数 ki
    constexpr quint16 PidKdFloat        = 241; ///< float (241–242): PID 微分系数 kd

    constexpr quint16 PumpResetValue    = 0xFFFF; ///< 柱塞泵复位指令值 (65535)
}

// ============================================================================
// 寄存器 106（信号只读：1=执行中, 0=未执行）按位定义
// ============================================================================
namespace Reg106Bit {
    constexpr quint16 BufferPump    = (1u << 0); ///< bit0: 缓冲液旋转泵
    constexpr quint16 H2SO4Pump     = (1u << 1); ///< bit1: H2SO4旋转泵
    constexpr quint16 AgNO3Syringe  = (1u << 2); ///< bit2: AgNO3注射泵
    constexpr quint16 NaFPump       = (1u << 3); ///< bit3: NaF旋转泵
    constexpr quint16 FixedVolPump  = (1u << 4); ///< bit4: 定容蠕动泵
    constexpr quint16 Ultrasonic    = (1u << 5); ///< bit5: 超声波传感器
    constexpr quint16 Stirrer       = (1u << 6); ///< bit6: 搅拌电机
    constexpr quint16 DrainValve    = (1u << 7); ///< bit7: 排废阀
    constexpr quint16 VacuumPump    = (1u << 8); ///< bit8: 真空泵
    constexpr quint16 PinchValve    = (1u << 9); ///< bit9: 夹管阀
}

// ============================================================================
// 寄存器 209（阀态只写：1=打开, 0=关闭）按位定义
// ============================================================================
namespace Reg209Bit {
    constexpr quint16 DrainValve    = (1u << 7); ///< bit7: 排废阀
    constexpr quint16 VacuumPump    = (1u << 8); ///< bit8: 真空泵
    constexpr quint16 PinchValve    = (1u << 9); ///< bit9: 夹管阀
}

} // namespace ModbusProtocol
