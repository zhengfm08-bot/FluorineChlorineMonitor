/**
 * @file ExperimentModels.h
 * @brief 实验数据结构与常用化学计算工具函数
 *
 * 包含样品结果数据表的列索引枚举、空干基到干基的含量换算公式、
 * Fk+Clt 基准记录结构、分析方法系数结构、滴定流程配置结构（对应《氟氯测试流程.docx》）、
 * 最小二乘线性拟合工具，以及默认氟离子校准数据点。
 */

#pragma once

#include <QDateTime>
#include <QList>
#include <QPointF>
#include <QString>
#include <QtMath>

namespace ExperimentModels {

/**
 * @brief 实验结果数据表的列索引定义
 */
enum TableCol {
    ColId = 0,       ///< 序号（001, 002...）
    ColTestType,     ///< 测试项（"样品测试" / "Fk+Clt" / "仅Fk" / "仅Clt"）
    ColMethod,       ///< 分析方法名称（仅"样品测试"有效）
    ColStatus,       ///< 当前阶段状态徽章（分解中 / 滴定中 / 滴定完成 / 空）
    ColCupChannel,   ///< 样品测试集液杯通道（1号 / 2号）
    ColSampleName,   ///< 样品名称或标液名称
    ColWeight,       ///< 称样重量 (mg)
    ColWater,        ///< 样品水份含量 (%)
    ColFAirDried,    ///< 氟空干基含量 (mg/kg) 或 Fk+Clt 测得的氟电极斜率
    ColFDry,         ///< 氟干基含量 (mg/kg)
    ColClAirDried,   ///< 氯空干基含量 (mg/kg) 或 Fk+Clt 测得的银电极终点电压
    ColClDry,        ///< 氯干基含量 (mg/kg)
    ColFkV1,         ///< Fk 滴定第 1 次电压 (mV)
    ColFkV2,         ///< Fk 滴定第 2 次电压 (mV)
    ColFkV3,         ///< Fk 滴定第 3 次电压 (mV)
    ColFkV4,         ///< Fk 滴定第 4 次电压 (mV)
    ColFkV5,         ///< Fk 滴定第 5 次电压 (mV)
    ColSampleFE1,    ///< 样品氟测试第 1 次电位 E1 (mV)
    ColSampleFE2,    ///< 样品氟测试第 2 次电位 E2 (mV)
    ColClAgno3Vol,   ///< 氯滴定硝酸银消耗量 (mL)
    ColClEndpointMv, ///< 氯滴定终点电压 (mV)
    ColTestTime,     ///< 测试完成时间
    ColOperator,     ///< 操作员姓名
    ColRemark,       ///< 备注
    ColCount         ///< 总列数
};

/**
 * @brief 硝酸银滴定模式（对应《氟氯测试流程.docx》1.7 & 2.7）
 */
enum class TitrationMode {
    FixedSteps = 0,     ///< 固定步数滴定：每次推进固定步数
    Dynamic,            ///< 传统动态滴定：初始<230mV用大步数，随一阶微分增大改用小步数
    AdaptivePotential   ///< 自适应动态滴定：E0自动分档 + 恒电位增量(ΔE_target)反馈 + 相对峰值回落判定
};

/**
 * @brief 滴定流程运行参数配置（对应《氟氯测试流程.docx》1.1–1.8 与 2.1–2.8）
 */
struct TitrationConfig {
    // 溶液与体积参数
    double fixedVolMl = 100.0;       ///< 定容目标体积 (mL)，默认 100 mL
    double tisabVolMl = 20.0;        ///< TISAB 缓冲液加入量 (mL)，默认 20 mL
    double h2so4VolMl = 5.0;         ///< 硫酸溶液加入量 (mL)，默认 5 mL
    double sampleNaFVolMl = 1.0;     ///< 样品氟测定时标准加入 NaF 体积 (mL)，默认 1 mL
    double cltNaClVolMl = 5.0;       ///< Clt/国标法加入 NaCl 溶液体积 (mL)，默认 5 mL
    QList<double> fkNaFStepsMl = {1.0, 2.0, 2.0, 2.0, 3.0}; ///< Fk 5次 NaF 加入序列 (mL)

    // 试剂浓度与注射泵参数
    double nafConcUgMl = 100.0;      ///< NaF 标准液浓度 (μg/mL)
    double naclConcMgMl = 1.000;     ///< NaCl 标准液浓度 (mg/mL)
    double agno3ConcMolL = 0.0100;   ///< AgNO3 滴定液浓度 (mol/L)
    double syringeTotalVolMl = 5.0;  ///< 注射泵总体积 (mL)
    int syringeTotalSteps = 24000;   ///< 注射泵总步数

    // 滴定步进与电位稳定判定
    TitrationMode titrationMode = TitrationMode::Dynamic;
    int fixedStepCount = 120;        ///< 固定步数模式单次推进步数
    int dynamicLargeSteps = 240;     ///< 动态滴定大步数（电压 < 阈值时）
    int dynamicSmallSteps = 40;      ///< 动态滴定小步数（一阶微商增大后）
    double dynamicThresholdMv = 230.0; ///< 动态滴定大/小步切换初始电压阈值 (mV)
    double adaptiveTargetDeltaMv = 5.0; ///< 自适应动态滴定：期望单步电位跳变 ΔE_target (mV)
    double adaptiveFloorDeltaMv = 0.5;  ///< 自适应动态滴定：防除零/防暴走电位下限 ΔE_floor (mV)
    int adaptiveMinSteps = 12;       ///< 自适应动态滴定：单次最小步数（3 的倍数且不低于 12 步）
    int stabilityWindowSec = 5;      ///< 电位稳定观察窗口 (s)，默认 5 s
    double stabilityMaxDeltaMv = 0.1;///< 电位稳定波动阈值 (mV)，默认 < 0.1 mV

    // 清洗与排废参数
    int drainTimeSec = 10;           ///< 抽废液至缓冲瓶时间 (s)，默认 10 s
    int washTimeSec = 15;            ///< 滴定池清洗泵冲洗时间 (s)
    int valveDelayOffSec = 5;        ///< 停清洗泵后排液阀/真空泵/排气阀延时断电时间 (s)，默认 5 s

    // 氯离子计算方法备选开关
    bool useGbt3558ClMethod = false; ///< true=启用 GB/T 3558-2014 备选法（先加5mL NaCl再滴定至Clt）
};

/**
 * @brief 当天或最近一次 Fk+Clt 测试基准记录
 */
struct FkCltRecord {
    double fkSlopeMv = 58.6;       ///< 氟电极斜率 Fk (mV/dec)
    double cltEndpointMv = 245.2;  ///< 银电极终点电压 Clt (mV)
    QString testTime;              ///< 测试时间字符串 (yyyy-MM-dd HH:mm:ss)
    bool isToday = false;          ///< 是否为当天测试值
    bool valid = false;            ///< 是否存在有效的已完成 Fk+Clt 记录
};

/**
 * @brief 分析方法线性校准参数（真值 = k * 实测值 + b）
 */
struct AnalysisMethodParams {
    QString name;            ///< 方法名称
    double fSlope = 1.0;     ///< 氟曲线一次系数 k_F
    double fIntercept = 0.0; ///< 氟曲线截距 b_F (μg/g)
    double clSlope = 1.0;    ///< 氯曲线一次系数 k_Cl
    double clIntercept = 0.0;///< 氯曲线截距 b_Cl (%)
    bool valid = false;
};

/**
 * @brief 最小二乘线性拟合结果（y = slope * x + intercept）
 */
struct LinearFitResult {
    double slope = 1.0;      ///< 一次系数 k
    double intercept = 0.0;  ///< 截距 b
    double rSquared = 0.0;   ///< 决定系数 R²
    bool valid = false;      ///< 样本点 >= 2 且 X 不全相等时有效
};

/**
 * @brief 对 (x, y) 散点集进行最小二乘线性拟合：y = k * x + b
 * @param points 数据点列表（例如 x=标样实测值，y=标样真值）
 */
inline LinearFitResult fitLinearRegression(const QList<QPointF> &points) {
    LinearFitResult res;
    if (points.size() < 2) return res;

    double sumX = 0.0, sumY = 0.0;
    for (const QPointF &pt : points) {
        sumX += pt.x();
        sumY += pt.y();
    }
    const double meanX = sumX / points.size();
    const double meanY = sumY / points.size();

    double sxx = 0.0, sxy = 0.0, syy = 0.0;
    for (const QPointF &pt : points) {
        const double dx = pt.x() - meanX;
        const double dy = pt.y() - meanY;
        sxx += dx * dx;
        sxy += dx * dy;
        syy += dy * dy;
    }

    if (sxx <= 1e-12) return res;

    res.slope = sxy / sxx;
    res.intercept = meanY - res.slope * meanX;

    double sse = 0.0;
    for (const QPointF &pt : points) {
        const double err = pt.y() - (res.slope * pt.x() + res.intercept);
        sse += err * err;
    }
    res.rSquared = (syy > 1e-12) ? (1.0 - sse / syy) : 1.0;
    res.valid = true;
    return res;
}

/**
 * @brief 空干基含量换算为干基含量
 *
 * 换算公式：X_d = X_ad * 100 / (100 - M_ad)
 * @param airDriedVal 空干基测定值 (mg/kg)
 * @param moisturePct 分析水份含量 (%)
 * @return 保留 1 位小数的干基结果字符串；若水份异常（>=99.9%）则返回 "-"
 */
inline QString formatDryBasis(double airDriedVal, double moisturePct) {
    if (moisturePct >= 99.9) return "-";
    const double dryVal = airDriedVal * 100.0 / (100.0 - moisturePct);
    return QString::number(dryVal, 'f', 1);
}

/**
 * @brief 生成默认的氟电极校准点集合（用于 Fk+Clt 校准曲线展示与线性拟合）
 *
 * 对应标准 F⁻ 浓度点：10^-5, 10^-4, 10^-3, 10^-2, 10^-1 (lgC = -5 .. -1)
 * @param targetSlope 目标能斯特斜率绝对值 (mV/dec)，默认 58.9 mV
 * @return (lgC, 电极电压 mV) 坐标点列表
 */
inline QList<QPointF> defaultCalibrationPoints(double targetSlope = 58.9) {
    const double e0 = -116.5;
    return {
        QPointF(-5.0, e0 - targetSlope * (-5.0) + 0.4),
        QPointF(-4.0, e0 - targetSlope * (-4.0) - 0.3),
        QPointF(-3.0, e0 - targetSlope * (-3.0) + 0.2),
        QPointF(-2.0, e0 - targetSlope * (-2.0) - 0.4),
        QPointF(-1.0, e0 - targetSlope * (-1.0) + 0.1)
    };
}

} // namespace ExperimentModels
