/**
 * @file TitrationWorkflow.h
 * @brief 氟氯滴定流程状态机头文件
 *
 * 严格实现《氟氯测试流程.docx》中的滴定部分：
 * - 1.1–1.8：Fk 氟电极斜率与 Clt 银电极终点电压标定流程（支持 Fk+Clt / 仅Fk / 仅Clt）
 * - 2.1–2.8：样品滴定流程（支持 1号/2号集液杯交替通道、能斯特标准加入法算氟、
 *            固定步数/动态滴定算氯，以及预留的 GB/T 3558-2014 国标法）
 */

#pragma once

#include "comm/ModbusClient.h"
#include "models/ExperimentModels.h"

#include <QList>
#include <QObject>
#include <QPair>
#include <QPointF>
#include <QTimer>

/**
 * @brief 滴定流程任务类型
 */
enum class TitrationTaskType {
    FkAndClt = 0,    ///< 完整 1.1–1.8：Fk 斜率 + Clt 终点电压
    FkOnly,          ///< 仅测 Fk：1.1–1.4 + 1.8
    CltOnly,         ///< 仅测 Clt：1.1 + 1.5–1.8（跳过 1.2–1.4）
    SampleTitration  ///< 样品滴定：2.1–2.8
};

/**
 * @brief 滴定流程状态机阶段枚举
 */
enum class TitrationPhase {
    Idle = 0,
    SelectCupChannel,   ///< 2.1 判断液体来自 1 号杯还是 2 号杯
    FixedVolume,        ///< 1.1 / 2.2 定容至指定体积（Reg 207=1, 等 Reg 109）
    AddTisab,           ///< 1.2 / 2.3 加入 TISAB 缓冲液（Reg 200）
    FStandardAdditions, ///< 1.3 氟电极 5 次 NaF 加入并等待稳定记录（5s<0.1mV）
    SampleFReadE1,      ///< 2.4a 样品开启 F 电极并等待稳定记录 E1
    SampleFAddNaFReadE2,///< 2.4b 样品加入 1mL NaF 并等待稳定记录 E2
    FitOrCalcFluorine,  ///< 1.4 / 2.5 关闭 F 电极，拟合能斯特方程或计算样品氟含量
    AddNaClForClt,      ///< 1.5 / 2.7(备选国标) 加入 NaCl 标准溶液（Reg 203）
    AddH2SO4,           ///< 1.6 / 2.6 加入硫酸溶液（Reg 201）
    ClTitrationLoop,    ///< 1.7 / 2.7 开启银电极，固定步数或动态步进滴定 AgNO3（Reg 211）
    DrainToBuffer,      ///< 1.8a / 2.8a 开排液阀+真空泵抽废液至缓冲瓶（默认 10s）
    WashTitrationCup,   ///< 1.8b / 2.8b 开清洗泵边冲洗边抽废液
    ValveDelayOff,      ///< 1.8c / 2.8c 停清洗泵，排液阀/真空泵/排气阀延时 5s 断电
    Completed
};

/**
 * @brief 滴定流程自动控制器
 */
class TitrationWorkflow : public QObject {
    Q_OBJECT

public:
    explicit TitrationWorkflow(ModbusClient *client, QObject *parent = nullptr);

    /// 启动一次滴定流程
    void startTask(TitrationTaskType taskType,
                   const ExperimentModels::TitrationConfig &config,
                   double sampleWeightMg,
                   double refFkSlopeMv,
                   double refCltEndpointMv,
                   int cupChannel = 1);

    /// 紧急停止当前滴定流程并安全复位相关阀泵
    void stopTask();

    bool isRunning() const { return m_phase != TitrationPhase::Idle && m_phase != TitrationPhase::Completed; }
    int currentCupChannel() const { return m_cupChannel; }
    QList<double> fkVoltagesMv() const;
    double sampleFE1Mv() const { return m_sampleE1Mv; }
    double sampleFE2Mv() const { return m_sampleE2Mv; }
    double clAgno3VolMl() const { return m_calcClAgno3VolMl; }
    double clEndpointMv() const { return m_calcCltEndpoint; }
    const QList<QPointF>& clCurvePoints() const { return m_clCurvePts; }
    const QList<double>& clCurveDerivs() const { return m_clCurveDerivs; }

    /// 根据滴定曲线 (V_mL, E_mV) 拟合终点附近的微商峰值 / 二阶导数过零点，确认终点体积与终点电压
    static void fitTitrationEndpoint(const QList<QPointF> &volVoltagePts,
                                     double &outEndVolMl,
                                     double &outEndMv);

    /// 将目标体积 (mL) 换算为注射泵步数：强制对齐 3 的倍数，且不少于 minSteps（默认 12 步）
    static int quantizeSyringeSteps(double targetVolMl,
                                    double stepsPerMl,
                                    int minSteps = 12,
                                    int maxSteps = 24000);

public slots:
    /// 接收来自下位机的实时遥测数据（实机模式时用于稳定判定与定容完成检测）
    void onTelemetryUpdated(const ModbusTelemetry &telemetry);

signals:
    /// 当前执行步骤变化通知
    void stepChanged(const QString &stepCode, const QString &description, int cupChannel);

    /// 氟电极测量采样点通知（用于实时曲线）
    void fluorinePointRecorded(double timeSec, double voltageMv);

    /// 1.4 氟电极 5 点能斯特拟合完成通知
    void fluorineNernstFitted(double fkSlopeMv, const QList<QPointF> &lgCPoints);

    /// 氯电极滴定采样点通知（体积 mL、电压 mV、一阶微商 dE/dV）
    void chlorinePointRecorded(double volumeMl, double voltageMv, double deriv);

    /// 整个滴定流程完成通知（返回空干基计算结果或标定结果）
    void workflowFinished(bool success,
                          double fAirDriedMgKg,
                          double clAirDriedMgKg,
                          double fkSlopeMv,
                          double cltEndpointMv,
                          const QString &summary);

    /// 流程中止通知
    void workflowAborted(const QString &reason);

private slots:
    void onTick();

private:
    void enterPhase(TitrationPhase nextPhase);
    void sendPlungerVolumeMl(quint16 regAddr, double volMl);
    bool checkVoltageStable(double currentMv, qint64 nowMs);
    void resetStabilityWindow();
    double simulatedFluorineVoltage(double totalFConcUgMl) const;
    double simulatedChlorineVoltage(double agno3VolMl, double eqVolMl) const;
    void finishAndCleanup();

    ModbusClient *m_client = nullptr;
    QTimer *m_tickTimer = nullptr;

    TitrationTaskType m_taskType = TitrationTaskType::SampleTitration;
    TitrationPhase m_phase = TitrationPhase::Idle;
    ExperimentModels::TitrationConfig m_cfg;

    double m_sampleWeightMg = 500.0;
    double m_refFkSlopeMv = 58.6;
    double m_refCltEndpointMv = 245.2;
    int m_cupChannel = 1;           ///< 1号或2号集液杯通道

    qint64 m_phaseElapsedMs = 0;    ///< 当前阶段已持续毫秒数
    qint64 m_totalElapsedMs = 0;    ///< 总流程已持续毫秒数
    int m_subStepIdx = 0;           ///< 子步骤索引（如 1.3 第几次加 NaF）
    bool m_waitingStability = false;

    // 电位稳定判断滑动窗口：(时间戳 ms, 电压 mV)
    QList<QPair<qint64, double>> m_stabilityBuf;
    ModbusTelemetry m_latestTelemetry;

    // 氟测量中间数据
    QList<QPointF> m_fkLgCPoints;   ///< 1.3 记录的 5 个 (lgC, E_mV)
    double m_fkCumNaFMl = 0.0;
    double m_sampleE1Mv = 0.0;
    double m_sampleE2Mv = 0.0;
    double m_calcFAirDried = 0.0;
    double m_calcFkSlope = 58.6;

    // 氯滴定中间数据
    int m_titrationStepsUsed = 0;
    double m_simTrueEqVolMl = 1.85; ///< 离线模拟时的理论等当点体积
    QList<QPointF> m_clCurvePts;    ///< (体积 mL, 电压 mV)
    QList<double> m_clCurveDerivs;  ///< 对应点的一阶微商 dE/dV
    double m_calcClAirDried = 0.0;
    double m_calcClAgno3VolMl = 0.0;
    double m_calcCltEndpoint = 245.2;

    // 自适应动态滴定（AdaptivePotential）状态变量
    double m_adaptMaxStepVolMl = 0.10;       ///< 由 E0 自动分档确定的最大步长 ΔV_max (mL)
    double m_adaptMinStepVolMl = 0.005;      ///< 由 E0 自动分档确定的最小分辨率 ΔV_min (mL)
    double m_adaptLastStepVolMl = 0.10;      ///< 上一步实际推进体积 ΔV_k (mL)
    double m_adaptBaseSlope = 5.0;           ///< 平坦区初始基线斜率 S_base (mV/mL)
    QList<double> m_adaptBaseSlopeSamples;   ///< 前 3~5 步平坦区斜率样本
    bool m_adaptInPeakZone = false;          ///< 是否已进入突跃峰顶搜索状态
    double m_adaptMaxSlope = 0.0;            ///< 历史最大斜率 S_max (mV/mL)
    double m_adaptPeakVolMl = 0.0;           ///< S_max 对应的累计体积 V_peak (mL)
    int m_adaptStepsAfterPeak = 0;           ///< 出现 S_max 之后已完整滴加的步数
    qint64 m_adaptMixHoldRemainingMs = 0;    ///< 消耗 >2mL 后的额外混匀等待毫秒数
};
