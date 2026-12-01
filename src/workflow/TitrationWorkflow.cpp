/**
 * @file TitrationWorkflow.cpp
 * @brief 氟氯滴定流程状态机实现（对应《氟氯测试流程.docx》1.1–1.8 与 2.1–2.8）
 */

#include "TitrationWorkflow.h"

#include <QtMath>
#include <algorithm>
#include <cmath>

using namespace ExperimentModels;

TitrationWorkflow::TitrationWorkflow(ModbusClient *client, QObject *parent)
    : QObject(parent),
      m_client(client),
      m_tickTimer(new QTimer(this)) {
    // 250ms 驱动一次状态机（兼顾实机 Modbus 500ms 轮询与离线快速演示）
    connect(m_tickTimer, &QTimer::timeout, this, &TitrationWorkflow::onTick);
}

void TitrationWorkflow::startTask(TitrationTaskType taskType,
                                  const TitrationConfig &config,
                                  double sampleWeightMg,
                                  double refFkSlopeMv,
                                  double refCltEndpointMv,
                                  int cupChannel) {
    stopTask();

    m_taskType = taskType;
    m_cfg = config;
    m_sampleWeightMg = qMax(1.0, sampleWeightMg);
    m_refFkSlopeMv = qMax(1.0, refFkSlopeMv);
    m_refCltEndpointMv = refCltEndpointMv;
    m_cupChannel = (cupChannel == 2) ? 2 : 1;

    m_totalElapsedMs = 0;
    m_fkLgCPoints.clear();
    m_fkCumNaFMl = 0.0;
    m_sampleE1Mv = 0.0;
    m_sampleE2Mv = 0.0;
    m_calcFAirDried = 0.0;
    m_calcFkSlope = m_refFkSlopeMv;

    m_titrationStepsUsed = 0;
    m_clCurvePts.clear();
    m_clCurveDerivs.clear();
    m_calcClAirDried = 0.0;
    m_calcClAgno3VolMl = 0.0;
    m_calcCltEndpoint = m_refCltEndpointMv;

    m_adaptMaxStepVolMl = 0.10;
    m_adaptMinStepVolMl = 0.005;
    m_adaptLastStepVolMl = 0.10;
    m_adaptBaseSlope = 5.0;
    m_adaptBaseSlopeSamples.clear();
    m_adaptInPeakZone = false;
    m_adaptMaxSlope = 0.0;
    m_adaptPeakVolMl = 0.0;
    m_adaptStepsAfterPeak = 0;
    m_adaptMixHoldRemainingMs = 0;

    // 离线模拟时的等当点体积（Clt 使用 5mL 标液约 2.5mL，样品约 1.45mL）
    if (m_taskType == TitrationTaskType::FkAndClt || m_taskType == TitrationTaskType::CltOnly) {
        m_simTrueEqVolMl = 2.50;
    } else if (m_cfg.useGbt3558ClMethod) {
        m_simTrueEqVolMl = 3.20;
    } else {
        m_simTrueEqVolMl = 1.45;
    }

    if (m_taskType == TitrationTaskType::SampleTitration) {
        enterPhase(TitrationPhase::SelectCupChannel);
    } else {
        enterPhase(TitrationPhase::FixedVolume);
    }
    m_tickTimer->start(250);
}

void TitrationWorkflow::stopTask() {
    if (m_tickTimer->isActive()) {
        m_tickTimer->stop();
    }
    if (m_phase != TitrationPhase::Idle && m_phase != TitrationPhase::Completed) {
        if (m_client && m_client->isConnected()) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::ElectrodeSwitch, 0);
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::SyringeCmd, 4); // 暂停注射泵
            m_client->clearAllValveStates();
        }
        m_phase = TitrationPhase::Idle;
        emit workflowAborted("用户手动停止或复位了滴定流程");
    }
}

void TitrationWorkflow::onTelemetryUpdated(const ModbusTelemetry &telemetry) {
    m_latestTelemetry = telemetry;
}

QList<double> TitrationWorkflow::fkVoltagesMv() const {
    QList<double> vols;
    for (const QPointF &pt : m_fkLgCPoints) {
        vols.append(pt.y());
    }
    return vols;
}

void TitrationWorkflow::sendPlungerVolumeMl(quint16 regAddr, double volMl) {
    if (!m_client || !m_client->isConnected()) return;
    // 协议：1 圈 = 200 uL = 0.2 mL
    const quint16 turns = static_cast<quint16>(qMax(1, qRound(volMl / 0.2)));
    m_client->writeSingleRegister(regAddr, turns);
}

void TitrationWorkflow::resetStabilityWindow() {
    m_stabilityBuf.clear();
}

bool TitrationWorkflow::checkVoltageStable(double currentMv, qint64 nowMs) {
    m_stabilityBuf.append({nowMs, currentMv});
    const qint64 windowMs = static_cast<qint64>(m_cfg.stabilityWindowSec) * 1000;

    while (!m_stabilityBuf.isEmpty() && (nowMs - m_stabilityBuf.first().first) > windowMs) {
        m_stabilityBuf.removeFirst();
    }

    // 必须至少覆盖稳定窗口时间（离线模式下按逻辑时间推进）
    if (m_stabilityBuf.size() < 3) return false;
    if ((nowMs - m_stabilityBuf.first().first) < windowMs - 300) return false;

    double minV = m_stabilityBuf.first().second;
    double maxV = m_stabilityBuf.first().second;
    for (const auto &pt : m_stabilityBuf) {
        minV = std::min(minV, pt.second);
        maxV = std::max(maxV, pt.second);
    }
    return (maxV - minV) < m_cfg.stabilityMaxDeltaMv;
}

double TitrationWorkflow::simulatedFluorineVoltage(double totalFConcUgMl) const {
    const double c = qMax(1e-4, totalFConcUgMl);
    return -116.5 - m_refFkSlopeMv * std::log10(c);
}

double TitrationWorkflow::simulatedChlorineVoltage(double agno3VolMl, double eqVolMl) const {
    return 115.0 + 265.0 / (1.0 + std::exp(-(agno3VolMl - eqVolMl) * 4.8));
}

int TitrationWorkflow::quantizeSyringeSteps(double targetVolMl,
                                            double stepsPerMl,
                                            int minSteps,
                                            int maxSteps) {
    // 最小步数不低于 12 步，且对齐 3 的倍数
    const int effectiveMin = qMax(12, ((minSteps + 2) / 3) * 3);
    const int effectiveMax = qMax(effectiveMin, (maxSteps / 3) * 3);
    const int rawSteps = qRound(targetVolMl * qMax(1.0, stepsPerMl));
    const int mul3Steps = qRound(rawSteps / 3.0) * 3;
    return qBound(effectiveMin, mul3Steps, effectiveMax);
}

void TitrationWorkflow::fitTitrationEndpoint(const QList<QPointF> &volVoltagePts,
                                             double &outEndVolMl,
                                             double &outEndMv) {
    if (volVoltagePts.size() < 3) {
        if (!volVoltagePts.isEmpty()) {
            outEndVolMl = volVoltagePts.last().x();
            outEndMv = volVoltagePts.last().y();
        }
        return;
    }

    // 计算一阶微商 dE/dV，找到最大突跃区间，并在峰值附近用二阶导数过零点（d²E/dV²=0）定位终点
    int maxIdx = 1;
    double maxDeriv = -1.0;
    QList<double> derivs(volVoltagePts.size(), 0.0);
    QList<double> midVols(volVoltagePts.size(), 0.0);

    for (int i = 1; i < volVoltagePts.size(); ++i) {
        const double dv = volVoltagePts[i].x() - volVoltagePts[i - 1].x();
        const double de = volVoltagePts[i].y() - volVoltagePts[i - 1].y();
        const double d = (dv > 1e-6) ? (de / dv) : 0.0;
        derivs[i] = d;
        midVols[i] = 0.5 * (volVoltagePts[i].x() + volVoltagePts[i - 1].x());
        if (d > maxDeriv) {
            maxDeriv = d;
            maxIdx = i;
        }
    }

    outEndVolMl = midVols[maxIdx];
    // 优先使用非均匀步长下的二阶导数过零点（从正变负）精细定位终点
    if (maxIdx > 1 && maxIdx + 1 < volVoltagePts.size()) {
        const double d2Left = (derivs[maxIdx] - derivs[maxIdx - 1]) / qMax(1e-6, midVols[maxIdx] - midVols[maxIdx - 1]);
        const double d2Right = (derivs[maxIdx + 1] - derivs[maxIdx]) / qMax(1e-6, midVols[maxIdx + 1] - midVols[maxIdx]);
        if (d2Left > 0.0 && d2Right < 0.0 && (d2Left - d2Right) > 1e-9) {
            const double vLeft = 0.5 * (midVols[maxIdx - 1] + midVols[maxIdx]);
            const double vRight = 0.5 * (midVols[maxIdx] + midVols[maxIdx + 1]);
            const double frac = d2Left / (d2Left - d2Right);
            outEndVolMl = vLeft + frac * (vRight - vLeft);
        } else {
            const double dPrev = derivs[maxIdx - 1];
            const double dCurr = derivs[maxIdx];
            const double dNext = derivs[maxIdx + 1];
            const double denom = 2.0 * (dPrev - 2.0 * dCurr + dNext);
            if (std::abs(denom) > 1e-6) {
                const double offset = (dPrev - dNext) / denom;
                const double stepV = midVols[maxIdx + 1] - midVols[maxIdx];
                outEndVolMl = midVols[maxIdx] + qBound(-0.5, offset, 0.5) * stepV;
            }
        }
    }

    // 线性插值获取终点体积对应的终点电位 Clt (mV)
    outEndMv = volVoltagePts[maxIdx].y();
    for (int i = 1; i < volVoltagePts.size(); ++i) {
        if (volVoltagePts[i].x() >= outEndVolMl) {
            const double v0 = volVoltagePts[i - 1].x();
            const double v1 = volVoltagePts[i].x();
            const double e0 = volVoltagePts[i - 1].y();
            const double e1 = volVoltagePts[i].y();
            const double ratio = (v1 - v0 > 1e-6) ? ((outEndVolMl - v0) / (v1 - v0)) : 0.0;
            outEndMv = e0 + ratio * (e1 - e0);
            break;
        }
    }
}

void TitrationWorkflow::enterPhase(TitrationPhase nextPhase) {
    m_phase = nextPhase;
    m_phaseElapsedMs = 0;
    m_subStepIdx = 0;
    m_waitingStability = false;
    resetStabilityWindow();

    const bool connected = (m_client && m_client->isConnected());

    switch (m_phase) {
    case TitrationPhase::SelectCupChannel:
        emit stepChanged("2.1",
                         QString("通道判定：%1 号集液杯进入滴定，另1路可并行水解").arg(m_cupChannel),
                         m_cupChannel);
        break;

    case TitrationPhase::FixedVolume:
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.2" : "1.1",
                         QString("定容泵加水至定容位置 (%1 mL)").arg(m_cfg.fixedVolMl, 0, 'f', 0),
                         m_cupChannel);
        if (connected) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::FixedVolPumpSpeed, 450);
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::StartFixedVol, 1);
        }
        break;

    case TitrationPhase::AddTisab:
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.3" : "1.2",
                         QString("加入 TISAB 缓冲液 (%1 mL)").arg(m_cfg.tisabVolMl, 0, 'f', 1),
                         m_cupChannel);
        sendPlungerVolumeMl(ModbusProtocol::WriteReg::BufferPumpTurns, m_cfg.tisabVolMl);
        if (connected) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::StirrerSetRpm, 600);
        }
        break;

    case TitrationPhase::FStandardAdditions: {
        const double firstVol = m_cfg.fkNaFStepsMl.isEmpty() ? 1.0 : m_cfg.fkNaFStepsMl.first();
        m_fkCumNaFMl = firstVol;
        m_waitingStability = true;
        emit stepChanged("1.3",
                         QString("开启 F 电极，第 1/%1 次加入 NaF (%2 mL)，等待电位稳定")
                             .arg(m_cfg.fkNaFStepsMl.size()).arg(firstVol, 0, 'f', 1),
                         m_cupChannel);
        if (connected) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::ElectrodeSwitch, 1);
        }
        sendPlungerVolumeMl(ModbusProtocol::WriteReg::NaFPumpTurns, firstVol);
        break;
    }

    case TitrationPhase::SampleFReadE1:
        m_waitingStability = true;
        emit stepChanged("2.4", "开启 F 电极，等待电位稳定后记录初始电位 E1", m_cupChannel);
        if (connected) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::ElectrodeSwitch, 1);
        }
        break;

    case TitrationPhase::SampleFAddNaFReadE2:
        m_waitingStability = true;
        emit stepChanged("2.4",
                         QString("加入 %1 mL NaF 标准液，等待电位稳定后记录 E2").arg(m_cfg.sampleNaFVolMl, 0, 'f', 1),
                         m_cupChannel);
        sendPlungerVolumeMl(ModbusProtocol::WriteReg::NaFPumpTurns, m_cfg.sampleNaFVolMl);
        break;

    case TitrationPhase::FitOrCalcFluorine:
        if (connected) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::ElectrodeSwitch, 0);
        }
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.5" : "1.4",
                         m_taskType == TitrationTaskType::SampleTitration
                             ? "关闭 F 电极，按能斯特方程与 Fk 斜率计算氟含量"
                             : "关闭 F 电极，拟合 5 点能斯特方程斜率 Fk",
                         m_cupChannel);
        break;

    case TitrationPhase::AddNaClForClt:
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.7(国标)" : "1.5",
                         QString("加入 %1 mL NaCl 标准溶液并准备开启氯电极").arg(m_cfg.cltNaClVolMl, 0, 'f', 1),
                         m_cupChannel);
        sendPlungerVolumeMl(ModbusProtocol::WriteReg::NaClPumpTurns, m_cfg.cltNaClVolMl);
        break;

    case TitrationPhase::AddH2SO4:
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.6" : "1.6",
                         QString("加入硫酸溶液 (%1 mL)").arg(m_cfg.h2so4VolMl, 0, 'f', 1),
                         m_cupChannel);
        sendPlungerVolumeMl(ModbusProtocol::WriteReg::H2SO4PumpTurns, m_cfg.h2so4VolMl);
        break;

    case TitrationPhase::ClTitrationLoop: {
        m_waitingStability = true;
        QString modeName = "固定步数滴定";
        if (m_cfg.titrationMode == TitrationMode::Dynamic) {
            modeName = "传统动态滴定";
        } else if (m_cfg.titrationMode == TitrationMode::AdaptivePotential) {
            modeName = "自适应恒电位增量滴定";
        }
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.7" : "1.7",
                         QString("开启氯/银电极，启动 AgNO3 注射泵（%1）").arg(modeName),
                         m_cupChannel);
        if (connected) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::ElectrodeSwitch, 2);
        }
        break;
    }

    case TitrationPhase::DrainToBuffer:
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.8" : "1.8",
                         QString("开排液阀与真空泵抽废液至缓冲瓶（%1 s）").arg(m_cfg.drainTimeSec),
                         m_cupChannel);
        if (connected) {
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::ElectrodeSwitch, 0);
            m_client->setValveStateBit(ModbusProtocol::Reg209Bit::DrainValve | ModbusProtocol::Reg209Bit::VacuumPump, true);
        }
        break;

    case TitrationPhase::WashTitrationCup:
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.8" : "1.8",
                         QString("开清洗泵边冲洗边抽废液（%1 s）").arg(m_cfg.washTimeSec),
                         m_cupChannel);
        if (connected) {
            m_client->setValveStateBit(ModbusProtocol::Reg209Bit::TitrationWashPump, true);
        }
        break;

    case TitrationPhase::ValveDelayOff:
        emit stepChanged(m_taskType == TitrationTaskType::SampleTitration ? "2.8" : "1.8",
                         QString("停清洗泵，排液阀/真空泵延时 %1 s 断电").arg(m_cfg.valveDelayOffSec),
                         m_cupChannel);
        if (connected) {
            m_client->setValveStateBit(ModbusProtocol::Reg209Bit::TitrationWashPump, false);
        }
        break;

    case TitrationPhase::Completed:
    case TitrationPhase::Idle:
        break;
    }
}

void TitrationWorkflow::onTick() {
    // 离线模拟时适当加速（每个 tick 推进 500ms 逻辑时间，让 5s 稳定判定与 10s 排液流畅可观）
    const bool connected = (m_client && m_client->isConnected());
    const qint64 stepMs = connected ? 250 : 500;
    m_phaseElapsedMs += stepMs;
    m_totalElapsedMs += stepMs;

    switch (m_phase) {
    case TitrationPhase::SelectCupChannel:
        if (m_phaseElapsedMs >= 500) {
            enterPhase(TitrationPhase::FixedVolume);
        }
        break;

    case TitrationPhase::FixedVolume:
        if ((connected && m_latestTelemetry.fixedVolDone != 0) || (!connected && m_phaseElapsedMs >= 1500)) {
            if (m_taskType == TitrationTaskType::CltOnly) {
                enterPhase(TitrationPhase::AddNaClForClt);
            } else {
                enterPhase(TitrationPhase::AddTisab);
            }
        }
        break;

    case TitrationPhase::AddTisab:
        if (m_phaseElapsedMs >= 1500) {
            if (m_taskType == TitrationTaskType::SampleTitration) {
                enterPhase(TitrationPhase::SampleFReadE1);
            } else {
                enterPhase(TitrationPhase::FStandardAdditions);
            }
        }
        break;

    case TitrationPhase::FStandardAdditions: {
        // 计算当前累计 F- 浓度 (μg/mL): C_F = V_NaF(mL) * C_NaF(μg/mL) / V_total(mL)
        const double totalVolMl = m_cfg.fixedVolMl + m_cfg.tisabVolMl + m_fkCumNaFMl;
        const double concUgMl = (m_fkCumNaFMl * m_cfg.nafConcUgMl) / qMax(1.0, totalVolMl);
        double mv = connected ? m_latestTelemetry.fVoltageMv : simulatedFluorineVoltage(concUgMl);
        if (!connected && m_phaseElapsedMs < 1500) {
            mv += (1500 - m_phaseElapsedMs) * 0.002; // 模拟刚加液时的轻微电位收敛
        }

        emit fluorinePointRecorded(m_totalElapsedMs / 1000.0, mv);

        if (checkVoltageStable(mv, m_totalElapsedMs)) {
            m_fkLgCPoints.append(QPointF(std::log10(qMax(1e-6, concUgMl)), mv));
            m_subStepIdx++;
            if (m_subStepIdx < m_cfg.fkNaFStepsMl.size()) {
                const double addVol = m_cfg.fkNaFStepsMl[m_subStepIdx];
                m_fkCumNaFMl += addVol;
                resetStabilityWindow();
                m_phaseElapsedMs = 0;
                emit stepChanged("1.3",
                                 QString("第 %1/%2 次加入 NaF (%3 mL)，等待电位稳定")
                                     .arg(m_subStepIdx + 1)
                                     .arg(m_cfg.fkNaFStepsMl.size())
                                     .arg(addVol, 0, 'f', 1),
                                 m_cupChannel);
                sendPlungerVolumeMl(ModbusProtocol::WriteReg::NaFPumpTurns, addVol);
            } else {
                enterPhase(TitrationPhase::FitOrCalcFluorine);
            }
        }
        break;
    }

    case TitrationPhase::SampleFReadE1: {
        double mv = connected ? m_latestTelemetry.fVoltageMv : simulatedFluorineVoltage(0.36);
        if (!connected && m_phaseElapsedMs < 1500) mv += (1500 - m_phaseElapsedMs) * 0.002;
        emit fluorinePointRecorded(m_totalElapsedMs / 1000.0, mv);
        if (checkVoltageStable(mv, m_totalElapsedMs)) {
            m_sampleE1Mv = mv;
            enterPhase(TitrationPhase::SampleFAddNaFReadE2);
        }
        break;
    }

    case TitrationPhase::SampleFAddNaFReadE2: {
        // 标准加入 1mL NaF 后，溶液 F- 浓度增加 deltaC
        const double vSol = m_cfg.fixedVolMl + m_cfg.tisabVolMl;
        const double deltaC = (m_cfg.sampleNaFVolMl * m_cfg.nafConcUgMl) / qMax(1.0, vSol + m_cfg.sampleNaFVolMl);
        double mv = connected ? m_latestTelemetry.fVoltageMv : simulatedFluorineVoltage(0.36 + deltaC);
        if (!connected && m_phaseElapsedMs < 1500) mv += (1500 - m_phaseElapsedMs) * 0.002;
        emit fluorinePointRecorded(m_totalElapsedMs / 1000.0, mv);
        if (checkVoltageStable(mv, m_totalElapsedMs)) {
            m_sampleE2Mv = mv;
            enterPhase(TitrationPhase::FitOrCalcFluorine);
        }
        break;
    }

    case TitrationPhase::FitOrCalcFluorine: {
        if (m_taskType == TitrationTaskType::SampleTitration) {
            // 2.5 标准加入法算氟：ΔE = E1 - E2（加 F- 后电位更负，ΔE > 0）
            const double vSol = m_cfg.fixedVolMl + m_cfg.tisabVolMl;
            const double deltaE = qMax(0.1, m_sampleE1Mv - m_sampleE2Mv);
            const double addMassUg = m_cfg.sampleNaFVolMl * m_cfg.nafConcUgMl;
            const double deltaC = addMassUg / qMax(1.0, vSol + m_cfg.sampleNaFVolMl);
            const double ratio = std::pow(10.0, deltaE / qMax(1.0, m_refFkSlopeMv)) - 1.0;
            const double cSampleUgMl = (ratio > 1e-6) ? (deltaC / ratio) : 0.0;
            const double totalFMassUg = cSampleUgMl * vSol;
            // 样品重量为 mg，totalFMassUg / (weight_mg * 1e-6 kg) = ug / mg * 1000 = mg/kg
            m_calcFAirDried = (totalFMassUg / m_sampleWeightMg) * 1000.0;

            enterPhase(TitrationPhase::AddH2SO4);
        } else {
            // 1.4 拟合 5 点能斯特方程 E = E0 + slope * lgC
            const LinearFitResult fit = fitLinearRegression(m_fkLgCPoints);
            m_calcFkSlope = fit.valid ? qAbs(fit.slope) : m_refFkSlopeMv;
            emit fluorineNernstFitted(m_calcFkSlope, m_fkLgCPoints);

            if (m_taskType == TitrationTaskType::FkOnly) {
                enterPhase(TitrationPhase::DrainToBuffer);
            } else {
                enterPhase(TitrationPhase::AddNaClForClt);
            }
        }
        break;
    }

    case TitrationPhase::AddNaClForClt:
        if (m_phaseElapsedMs >= 1000) {
            if (m_taskType == TitrationTaskType::SampleTitration) {
                // 国标 GB/T 3558-2014 备选法：在加硫酸后补加 5mL NaCl，直接进入滴定
                enterPhase(TitrationPhase::ClTitrationLoop);
            } else {
                enterPhase(TitrationPhase::AddH2SO4);
            }
        }
        break;

    case TitrationPhase::AddH2SO4:
        if (m_phaseElapsedMs >= 1000) {
            if (m_taskType == TitrationTaskType::SampleTitration && m_cfg.useGbt3558ClMethod) {
                enterPhase(TitrationPhase::AddNaClForClt);
            } else {
                enterPhase(TitrationPhase::ClTitrationLoop);
            }
        }
        break;

    case TitrationPhase::ClTitrationLoop: {
        // 消耗体积 > 2 mL 后增加 0.8 s 混匀等待，缓解高浓度 AgCl 沉淀包裹导致的响应滞后
        if (m_adaptMixHoldRemainingMs > 0) {
            m_adaptMixHoldRemainingMs = qMax<qint64>(0, m_adaptMixHoldRemainingMs - stepMs);
            break;
        }

        const double stepsPerMl = qMax(1.0, m_cfg.syringeTotalSteps / qMax(0.1, m_cfg.syringeTotalVolMl));
        const double currentVolMl = m_titrationStepsUsed / stepsPerMl;
        double mv = connected ? m_latestTelemetry.clVoltageMv
                              : simulatedChlorineVoltage(currentVolMl, m_simTrueEqVolMl);

        if (checkVoltageStable(mv, m_totalElapsedMs)) {
            double deriv = 0.0;
            double dEAbs = 0.0;
            if (!m_clCurvePts.isEmpty()) {
                const double dv = currentVolMl - m_clCurvePts.last().x();
                const double de = mv - m_clCurvePts.last().y();
                dEAbs = std::abs(de);
                deriv = (dv > 1e-6) ? (de / dv) : 0.0;
            }
            m_clCurvePts.append(QPointF(currentVolMl, mv));
            m_clCurveDerivs.append(qMax(0.0, deriv));
            emit chlorinePointRecorded(currentVolMl, mv, qMax(0.0, deriv));

            bool pastEndpoint = false;
            int nextSteps = m_cfg.fixedStepCount;

            if (m_cfg.titrationMode == TitrationMode::AdaptivePotential) {
                const int maxAllowedSteps = qMax(12, m_cfg.syringeTotalSteps - m_titrationStepsUsed);
                if (m_clCurvePts.size() == 1) {
                    // 核心改进 3：第 0 步根据初始电位 E0 自动分档匹配 ΔV_max 与 ΔV_min
                    if (mv < 80.0) {
                        m_adaptMaxStepVolMl = 0.20;
                        m_adaptMinStepVolMl = 0.010;
                    } else if (mv < 150.0) {
                        m_adaptMaxStepVolMl = 0.10;
                        m_adaptMinStepVolMl = 0.005;
                    } else if (mv < 200.0) {
                        m_adaptMaxStepVolMl = 0.03;
                        m_adaptMinStepVolMl = 0.002;
                    } else {
                        m_adaptMaxStepVolMl = 0.01;
                        m_adaptMinStepVolMl = 0.001;
                    }
                    const int tierMaxSteps = quantizeSyringeSteps(m_adaptMaxStepVolMl, stepsPerMl,
                                                                  m_cfg.adaptiveMinSteps, maxAllowedSteps);
                    nextSteps = tierMaxSteps;
                    m_adaptLastStepVolMl = nextSteps / stepsPerMl;
                } else {
                    const double slopeK = qMax(0.0, deriv);
                    // 核心改进 2：1) 建立前 3~5 步平坦区初始基线斜率 S_base
                    if (!m_adaptInPeakZone && m_adaptBaseSlopeSamples.size() < 5 && dEAbs <= 8.0) {
                        m_adaptBaseSlopeSamples.append(slopeK);
                        double sumS = 0.0;
                        for (double s : m_adaptBaseSlopeSamples) sumS += s;
                        m_adaptBaseSlope = qMax(2.0, sumS / m_adaptBaseSlopeSamples.size());
                    }

                    // 2) 突跃激活条件：相对倍率 > 3.5 * S_base 或绝对增量 ΔE_k > 8 mV
                    if (!m_adaptInPeakZone) {
                        const bool relTrig = (m_adaptBaseSlopeSamples.size() >= 3) && (slopeK > 3.5 * m_adaptBaseSlope);
                        const bool absTrig = (dEAbs > 8.0);
                        if (relTrig || absTrig) {
                            m_adaptInPeakZone = true;
                            if (m_adaptBaseSlopeSamples.isEmpty()) {
                                m_adaptBaseSlope = 5.0;
                            }
                        }
                    }

                    // 3) 动态刷新历史最大斜率 S_max 与过峰步数
                    if (m_adaptInPeakZone) {
                        if (slopeK > m_adaptMaxSlope) {
                            m_adaptMaxSlope = slopeK;
                            m_adaptPeakVolMl = currentVolMl;
                            m_adaptStepsAfterPeak = 0;
                        } else {
                            m_adaptStepsAfterPeak++;
                        }
                    }

                    // 4) 过终点确认与停止条件（回落 < 0.5*S_max && S_max > 3.0*S_base && 过峰至少 3 步）
                    pastEndpoint = m_adaptInPeakZone
                                   && (slopeK < 0.5 * m_adaptMaxSlope)
                                   && (m_adaptMaxSlope > 3.0 * m_adaptBaseSlope)
                                   && (m_adaptStepsAfterPeak >= 3);

                    // 核心改进 1：恒电位增量控制器 ΔV_{k+1} = ΔV_k * ΔE_target / max(ΔE_k, ΔE_floor)
                    const double dEEff = qMax(dEAbs, m_cfg.adaptiveFloorDeltaMv);
                    double nextVolMl = m_adaptLastStepVolMl * (m_cfg.adaptiveTargetDeltaMv / dEEff);
                    nextVolMl = qBound(m_adaptMinStepVolMl, nextVolMl, m_adaptMaxStepVolMl);
                    const int tierMaxSteps = quantizeSyringeSteps(m_adaptMaxStepVolMl, stepsPerMl,
                                                                  m_cfg.adaptiveMinSteps, maxAllowedSteps);
                    const int tierMinSteps = quantizeSyringeSteps(m_adaptMinStepVolMl, stepsPerMl,
                                                                  m_cfg.adaptiveMinSteps, tierMaxSteps);
                    nextSteps = quantizeSyringeSteps(nextVolMl, stepsPerMl, tierMinSteps, tierMaxSteps);
                    m_adaptLastStepVolMl = nextSteps / stepsPerMl;
                }
            } else {
                // 原有固定步数 & 传统动态滴定模式
                pastEndpoint = (mv > 350.0 && deriv < 45.0 && m_clCurvePts.size() >= 8);
                if (m_cfg.titrationMode == TitrationMode::Dynamic) {
                    if (mv < m_cfg.dynamicThresholdMv && deriv < 40.0) {
                        nextSteps = m_cfg.dynamicLargeSteps;
                    } else {
                        nextSteps = m_cfg.dynamicSmallSteps;
                    }
                }
            }

            const bool maxVolReached = (currentVolMl >= m_cfg.syringeTotalVolMl);

            if (pastEndpoint || maxVolReached) {
                double endVolMl = currentVolMl;
                double endMv = m_refCltEndpointMv;
                fitTitrationEndpoint(m_clCurvePts, endVolMl, endMv);
                m_calcClAgno3VolMl = endVolMl;
                m_calcCltEndpoint = endMv;

                if (m_taskType == TitrationTaskType::SampleTitration) {
                    // 若采用 GB/T 3558-2014 备选法，需扣除加入的 5mL NaCl 标液消耗
                    double effectiveVolMl = endVolMl;
                    if (m_cfg.useGbt3558ClMethod) {
                        // NaCl 浓度单位为 mg/mL，M_NaCl = 58.44 mg/mmol，AgNO3 浓度单位为 mol/L (mmol/mL)
                        const double blankMl = (m_cfg.cltNaClVolMl * m_cfg.naclConcMgMl) / (58.44 * qMax(1e-6, m_cfg.agno3ConcMolL));
                        effectiveVolMl = qMax(0.0, endVolMl - blankMl);
                    }
                    // Cl 质量 (mg) = V_L * c * 35.45 * 1000 = V_mL * c * 35.45
                    const double clMassMg = effectiveVolMl * m_cfg.agno3ConcMolL * 35.45;
                    m_calcClAirDried = (clMassMg / m_sampleWeightMg) * 1e6;
                }
                enterPhase(TitrationPhase::DrainToBuffer);
                break;
            }

            m_titrationStepsUsed += nextSteps;
            resetStabilityWindow();
            if (m_cfg.titrationMode == TitrationMode::AdaptivePotential && (m_titrationStepsUsed / stepsPerMl) > 2.0) {
                m_adaptMixHoldRemainingMs = 800;
            }
            if (connected) {
                m_client->writeSingleRegister(ModbusProtocol::WriteReg::SyringePushSteps,
                                              static_cast<quint16>(nextSteps));
            }
        }
        break;
    }

    case TitrationPhase::DrainToBuffer:
        if (m_phaseElapsedMs >= static_cast<qint64>(m_cfg.drainTimeSec) * 1000) {
            enterPhase(TitrationPhase::WashTitrationCup);
        }
        break;

    case TitrationPhase::WashTitrationCup:
        if (m_phaseElapsedMs >= static_cast<qint64>(m_cfg.washTimeSec) * 1000) {
            enterPhase(TitrationPhase::ValveDelayOff);
        }
        break;

    case TitrationPhase::ValveDelayOff:
        if (m_phaseElapsedMs >= static_cast<qint64>(m_cfg.valveDelayOffSec) * 1000) {
            finishAndCleanup();
        }
        break;

    case TitrationPhase::Idle:
    case TitrationPhase::Completed:
        break;
    }
}

void TitrationWorkflow::finishAndCleanup() {
    m_tickTimer->stop();
    if (m_client && m_client->isConnected()) {
        m_client->writeSingleRegister(ModbusProtocol::WriteReg::ElectrodeSwitch, 0);
        m_client->clearAllValveStates();
    }
    m_phase = TitrationPhase::Completed;

    QString summary;
    if (m_taskType == TitrationTaskType::SampleTitration) {
        summary = QString("样品滴定完成（%1号杯）：F空干基=%2 mg/kg, Cl空干基=%3 mg/kg")
                      .arg(m_cupChannel)
                      .arg(m_calcFAirDried, 0, 'f', 1)
                      .arg(m_calcClAirDried, 0, 'f', 1);
    } else {
        summary = QString("标定完成：Fk=%1 mV, Clt=%2 mV")
                      .arg(m_calcFkSlope, 0, 'f', 1)
                      .arg(m_calcCltEndpoint, 0, 'f', 1);
    }

    emit workflowFinished(true, m_calcFAirDried, m_calcClAirDried,
                          m_calcFkSlope, m_calcCltEndpoint, summary);
}
