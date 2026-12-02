/**
 * @file ParamsPage.h
 * @brief 【参数设置】页面头文件
 *
 * 集中管理炉膛温度/补偿温度、PID 参数与冷凝温度（含双Y轴实时温控/功率曲线）、
 * 送样推杆四温区步数与停留时间、集液杯与滴定杯参数、
 * 硝酸银注射泵参数、四路试剂柱塞泵参数以及滴定流程控制参数（对应《氟氯测试流程.docx》）。
 */

#pragma once

#include "comm/ModbusClient.h"
#include "models/ExperimentModels.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHideEvent>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QSpinBox>
#include <QTimer>
#include <QWidget>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
using namespace QtCharts;
#endif

/**
 * @brief 实验与设备参数设置页面
 */
class ParamsPage : public QWidget {
    Q_OBJECT

public:
    explicit ParamsPage(ModbusClient *client, QWidget *parent = nullptr);

    /// 获取当前配置的硝酸银注射泵总体积 (mL)，用于将步数换算为体积
    double syringeTotalVolMl() const;

    /// 获取当前配置的硝酸银注射泵总步数
    int syringeTotalSteps() const;

    /// 获取当前完整的滴定流程参数配置（对应《氟氯测试流程.docx》）
    ExperimentModels::TitrationConfig titrationConfig() const;

public slots:
    /// 接收下位机 Modbus 遥测数据，刷新炉膛实时温度/功率曲线
    void updateTelemetry(int sampleTick, const ModbusTelemetry &telemetry);

    /// 切换至/离开参数设置界面时控制波形记录并清空历史曲线数据
    void setPageActive(bool active);

signals:
    /// 请求将参数下发日志写入通讯日志页面
    void commLogRequested(const QString &msg);

private slots:
    void onSaveClicked();    ///< 保存本地参数配置
    void onResetClicked();   ///< 恢复出厂默认参数
    void onSendClicked();    ///< 组装指令并通过 Modbus 下发至下位机
    void onTempSimStep();    ///< 模拟炉膛与冷凝温度/功率响应曲线

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void setupUi();
    void setupCharts();
    void clearChartsData();
    void updateFurnaceChartAxes();
    void updateCondenserChartAxes();
    void loadSavedParams();
    void saveParamsToStorage() const;

    ModbusClient *m_client;

    // 炉膛与冷凝温度、PID 参数设定控件（对应写寄存器 233–242）
    QDoubleSpinBox *m_furnaceTempSpin = nullptr;
    QDoubleSpinBox *m_furnaceOffsetSpin = nullptr;
    QDoubleSpinBox *m_pidKpSpin = nullptr;
    QDoubleSpinBox *m_pidKiSpin = nullptr;
    QDoubleSpinBox *m_pidKdSpin = nullptr;
    QDoubleSpinBox *m_condenserTempSpin = nullptr;

    // 炉膛温度/功率双Y轴曲线
    QChartView *m_furnaceChartView = nullptr;
    QLineSeries *m_furnaceTempSeries = nullptr;
    QLineSeries *m_furnacePowerSeries = nullptr;
    QValueAxis *m_furnaceAxisX = nullptr;
    QValueAxis *m_furnaceAxisYTemp = nullptr;
    QValueAxis *m_furnaceAxisYPower = nullptr;

    // 冷凝温度/功率双Y轴曲线
    QChartView *m_condenserChartView = nullptr;
    QLineSeries *m_condenserTempSeries = nullptr;
    QLineSeries *m_condenserPowerSeries = nullptr;
    QValueAxis *m_condenserAxisX = nullptr;
    QValueAxis *m_condenserAxisYTemp = nullptr;
    QValueAxis *m_condenserAxisYPower = nullptr;

    // 送样推杆电机 300/600/900/1100℃ 温区步数与停留时间
    QSpinBox *m_pushStep300Spin = nullptr, *m_pushStay300Spin = nullptr;
    QSpinBox *m_pushStep600Spin = nullptr, *m_pushStay600Spin = nullptr;
    QSpinBox *m_pushStep900Spin = nullptr, *m_pushStay900Spin = nullptr;
    QSpinBox *m_pushStep1100Spin = nullptr, *m_pushStay1100Spin = nullptr;

    // 1号/2号集液杯与滴定杯参数
    QSpinBox *m_cup1FeedTimeSpin = nullptr, *m_cup1WashCountSpin = nullptr;
    QSpinBox *m_cup2FeedTimeSpin = nullptr, *m_cup2WashCountSpin = nullptr;
    QDoubleSpinBox *m_titrationCupVolSpin = nullptr;
    QSpinBox *m_titrationCupWashTimeSpin = nullptr;

    // 硝酸银注射泵参数
    QDoubleSpinBox *m_syringeVolSpin = nullptr;
    QSpinBox *m_syringeStepsSpin = nullptr;
    QSpinBox *m_syringeBacklashSpin = nullptr;
    QDoubleSpinBox *m_agno3ConcSpin = nullptr;

    // 四路试剂柱塞泵参数（TISAB、NaF、NaCl、H2SO4）
    QDoubleSpinBox *m_tisabRangeSpin = nullptr, *m_tisabAddVolSpin = nullptr;
    QDoubleSpinBox *m_nafRangeSpin = nullptr, *m_nafConcSpin = nullptr;
    QDoubleSpinBox *m_naclRangeSpin = nullptr, *m_naclConcSpin = nullptr;
    QDoubleSpinBox *m_h2so4RangeSpin = nullptr, *m_h2so4AddVolSpin = nullptr;

    // 滴定流程控制参数（对应《氟氯测试流程.docx》）
    QComboBox *m_titrationModeCombo = nullptr;
    QSpinBox *m_fixedStepSpin = nullptr;
    QSpinBox *m_dynLargeStepSpin = nullptr;
    QSpinBox *m_dynSmallStepSpin = nullptr;
    QDoubleSpinBox *m_dynThresholdSpin = nullptr;
    QDoubleSpinBox *m_adaptTargetDeltaSpin = nullptr;
    QDoubleSpinBox *m_adaptFloorDeltaSpin = nullptr;
    QSpinBox *m_stabWindowSpin = nullptr;
    QDoubleSpinBox *m_stabDeltaSpin = nullptr;
    QLineEdit *m_fkNaFSeqEdit = nullptr;
    QDoubleSpinBox *m_sampleNaFVolSpin = nullptr;
    QDoubleSpinBox *m_cltNaClVolSpin = nullptr;
    QSpinBox *m_drainTimeSpin = nullptr;
    QSpinBox *m_valveDelayOffSpin = nullptr;
    QCheckBox *m_gbt3558Check = nullptr;

    // 顶部操作按钮
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QPushButton *m_resetBtn = nullptr;
    QPushButton *m_simTempBtn = nullptr;

    // 温控曲线模拟与页面激活状态
    QTimer *m_tempSimTimer = nullptr;
    int m_tempSimTick = 0;
    int m_telemetryTick = 0;
    bool m_isPageActive = false;
    double m_simFurnaceTemp = 25.0;
    double m_simCondenserTemp = 24.0;
};
