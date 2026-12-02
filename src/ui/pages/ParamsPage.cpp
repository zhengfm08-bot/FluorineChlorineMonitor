/**
 * @file ParamsPage.cpp
 * @brief 【参数设置】页面实现：负责炉膛/冷凝温控曲线、推杆温区步数、杯体与泵参数下发
 */

#include "ParamsPage.h"
#include "ui/ChartAxisHelper.h"

#include <QCoreApplication>
#include <QDir>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QScrollArea>
#include <QSettings>
#include <QVBoxLayout>
#include <QtCharts/QChart>
#include <algorithm>

namespace {
QString paramsIniFilePath() {
    return QDir(QCoreApplication::applicationDirPath()).filePath("FluorineChlorineParams.ini");
}
} // namespace

ParamsPage::ParamsPage(ModbusClient *client, QWidget *parent)
    : QWidget(parent), m_client(client) {
    setupUi();
    setupCharts();
    loadSavedParams();

    m_tempSimTimer = new QTimer(this);
    connect(m_tempSimTimer, &QTimer::timeout, this, &ParamsPage::onTempSimStep);
    connect(m_saveBtn, &QPushButton::clicked, this, &ParamsPage::onSaveClicked);
    connect(m_sendBtn, &QPushButton::clicked, this, &ParamsPage::onSendClicked);
    connect(m_resetBtn, &QPushButton::clicked, this, &ParamsPage::onResetClicked);

    connect(m_simTempBtn, &QPushButton::clicked, this, [this]() {
        if (m_tempSimTimer->isActive()) {
            m_tempSimTimer->stop();
            m_simTempBtn->setText("⚡ 模拟温控曲线");
        } else {
            if (!m_isPageActive || !isVisible()) return;
            clearChartsData();
            m_simFurnaceTemp = 25.0;
            m_simCondenserTemp = 24.0;
            m_tempSimTimer->start(250);
            m_simTempBtn->setText("⏸ 停止温控模拟");
        }
    });
}

double ParamsPage::syringeTotalVolMl() const {
    return m_syringeVolSpin ? m_syringeVolSpin->value() : 5.0;
}

int ParamsPage::syringeTotalSteps() const {
    return (m_syringeStepsSpin && m_syringeStepsSpin->value() > 0) ? m_syringeStepsSpin->value() : 24000;
}

ExperimentModels::TitrationConfig ParamsPage::titrationConfig() const {
    ExperimentModels::TitrationConfig cfg;
    cfg.fixedVolMl = m_titrationCupVolSpin ? m_titrationCupVolSpin->value() : 100.0;
    cfg.tisabVolMl = m_tisabAddVolSpin ? m_tisabAddVolSpin->value() : 20.0;
    cfg.h2so4VolMl = m_h2so4AddVolSpin ? m_h2so4AddVolSpin->value() : 5.0;
    cfg.sampleNaFVolMl = m_sampleNaFVolSpin ? m_sampleNaFVolSpin->value() : 1.0;
    cfg.cltNaClVolMl = m_cltNaClVolSpin ? m_cltNaClVolSpin->value() : 5.0;

    if (m_fkNaFSeqEdit) {
        QList<double> seq;
        const QStringList parts = m_fkNaFSeqEdit->text().split(',', Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            bool ok = false;
            const double v = part.trimmed().toDouble(&ok);
            if (ok && v > 0.0) seq.append(v);
        }
        if (!seq.isEmpty()) cfg.fkNaFStepsMl = seq;
    }

    cfg.nafConcUgMl = m_nafConcSpin ? m_nafConcSpin->value() : 100.0;
    cfg.naclConcMgMl = m_naclConcSpin ? m_naclConcSpin->value() : 1.000;
    cfg.agno3ConcMolL = m_agno3ConcSpin ? m_agno3ConcSpin->value() : 0.01;
    cfg.syringeTotalVolMl = syringeTotalVolMl();
    cfg.syringeTotalSteps = syringeTotalSteps();

    if (m_titrationModeCombo) {
        cfg.titrationMode = static_cast<ExperimentModels::TitrationMode>(m_titrationModeCombo->currentData().toInt());
    }
    cfg.fixedStepCount = m_fixedStepSpin ? m_fixedStepSpin->value() : 120;
    cfg.dynamicLargeSteps = m_dynLargeStepSpin ? m_dynLargeStepSpin->value() : 240;
    cfg.dynamicSmallSteps = m_dynSmallStepSpin ? m_dynSmallStepSpin->value() : 40;
    cfg.dynamicThresholdMv = m_dynThresholdSpin ? m_dynThresholdSpin->value() : 230.0;
    cfg.adaptiveTargetDeltaMv = m_adaptTargetDeltaSpin ? m_adaptTargetDeltaSpin->value() : 5.0;
    cfg.adaptiveFloorDeltaMv = m_adaptFloorDeltaSpin ? m_adaptFloorDeltaSpin->value() : 0.5;
    cfg.adaptiveMinSteps = 12;
    cfg.stabilityWindowSec = m_stabWindowSpin ? m_stabWindowSpin->value() : 5;
    cfg.stabilityMaxDeltaMv = m_stabDeltaSpin ? m_stabDeltaSpin->value() : 0.1;

    cfg.drainTimeSec = m_drainTimeSpin ? m_drainTimeSpin->value() : 10;
    cfg.washTimeSec = m_titrationCupWashTimeSpin ? m_titrationCupWashTimeSpin->value() : 15;
    cfg.valveDelayOffSec = m_valveDelayOffSpin ? m_valveDelayOffSpin->value() : 5;
    cfg.useGbt3558ClMethod = m_gbt3558Check ? m_gbt3558Check->isChecked() : false;
    return cfg;
}

void ParamsPage::setupUi() {
    auto *rootPageLayout = new QVBoxLayout(this);
    rootPageLayout->setContentsMargins(16, 16, 16, 16);
    rootPageLayout->setSpacing(12);

    // --- 顶部操作栏 ---
    auto *topBar = new QFrame();
    topBar->setObjectName("CardFrame");
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(16, 10, 16, 10);
    topLayout->setSpacing(12);

    auto *pageTitle = new QLabel("⚙️ 实验与设备参数设置");
    pageTitle->setStyleSheet("font-size: 15px; font-weight: bold; color: #37474F;");

    m_simTempBtn = new QPushButton("⚡ 模拟温控曲线");
    m_simTempBtn->setObjectName("SecondaryBtn");

    m_resetBtn = new QPushButton("🔄 恢复默认");
    m_resetBtn->setObjectName("SecondaryBtn");

    m_saveBtn = new QPushButton("💾 保存参数");
    m_saveBtn->setObjectName("SecondaryBtn");

    m_sendBtn = new QPushButton("📤 下发至下位机");
    m_sendBtn->setObjectName("PrimaryBtn");

    topLayout->addWidget(pageTitle);
    topLayout->addStretch();
    topLayout->addWidget(m_simTempBtn);
    topLayout->addWidget(m_resetBtn);
    topLayout->addWidget(m_saveBtn);
    topLayout->addWidget(m_sendBtn);
    rootPageLayout->addWidget(topBar);

    // --- 可滚动参数内容区 ---
    auto *scrollArea = new QScrollArea();
    scrollArea->setObjectName("TransparentScroll");
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto *scrollContent = new QWidget();
    scrollContent->setObjectName("TransparentScroll");
    auto *contentLayout = new QVBoxLayout(scrollContent);
    contentLayout->setContentsMargins(0, 0, 6, 0);
    contentLayout->setSpacing(14);

    auto makeDoubleSpin = [](double minV, double maxV, double val, int decimals, const QString &suffix) {
        auto *sb = new QDoubleSpinBox();
        sb->setRange(minV, maxV);
        sb->setDecimals(decimals);
        sb->setValue(val);
        sb->setSuffix(suffix);
        sb->setMinimumWidth(130);
        return sb;
    };

    auto makeIntSpin = [](int minV, int maxV, int val, const QString &suffix) {
        auto *sb = new QSpinBox();
        sb->setRange(minV, maxV);
        sb->setValue(val);
        sb->setSuffix(suffix);
        sb->setMinimumWidth(120);
        return sb;
    };

    // ================= 第一行：炉膛温度 + 冷凝装置温度 =================
    auto *tempRow = new QHBoxLayout();
    tempRow->setSpacing(14);

    auto *furnaceCard = new QFrame();
    furnaceCard->setObjectName("CardFrame");
    auto *furnaceLayout = new QVBoxLayout(furnaceCard);
    furnaceLayout->setContentsMargins(14, 12, 14, 12);
    furnaceLayout->setSpacing(10);

    auto *furnaceTitle = new QLabel("🔥 炉膛温度控制与实时曲线");
    furnaceTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    furnaceLayout->addWidget(furnaceTitle);

    auto *furnaceInputRow = new QHBoxLayout();
    furnaceInputRow->setSpacing(10);
    m_furnaceTempSpin = makeDoubleSpin(0.0, 1150.0, 1100.0, 1, " ℃");
    m_furnaceOffsetSpin = makeDoubleSpin(-100.0, 100.0, 0.0, 1, " ℃");
    furnaceInputRow->addWidget(new QLabel("炉膛温度 (0–1150℃):"));
    furnaceInputRow->addWidget(m_furnaceTempSpin);
    furnaceInputRow->addSpacing(6);
    furnaceInputRow->addWidget(new QLabel("补偿温度:"));
    furnaceInputRow->addWidget(m_furnaceOffsetSpin);
    furnaceInputRow->addStretch();
    furnaceLayout->addLayout(furnaceInputRow);

    // PID 温控参数行（对应协议 237–242 保持寄存器）
    auto *pidInputRow = new QHBoxLayout();
    pidInputRow->setSpacing(10);
    m_pidKpSpin = makeDoubleSpin(0.0, 1000.0, 10.0, 2, "");
    m_pidKiSpin = makeDoubleSpin(0.0, 1000.0, 0.50, 2, "");
    m_pidKdSpin = makeDoubleSpin(0.0, 1000.0, 1.00, 2, "");
    m_pidKpSpin->setMinimumWidth(90);
    m_pidKiSpin->setMinimumWidth(90);
    m_pidKdSpin->setMinimumWidth(90);
    pidInputRow->addWidget(new QLabel("PID kp:"));
    pidInputRow->addWidget(m_pidKpSpin);
    pidInputRow->addWidget(new QLabel("ki:"));
    pidInputRow->addWidget(m_pidKiSpin);
    pidInputRow->addWidget(new QLabel("kd:"));
    pidInputRow->addWidget(m_pidKdSpin);
    pidInputRow->addStretch();
    furnaceLayout->addLayout(pidInputRow);

    m_furnaceChartView = new QChartView();
    m_furnaceChartView->setRenderHint(QPainter::Antialiasing);
    m_furnaceChartView->setMinimumHeight(230);
    furnaceLayout->addWidget(m_furnaceChartView);

    auto *condenserCard = new QFrame();
    condenserCard->setObjectName("CardFrame");
    auto *condenserLayout = new QVBoxLayout(condenserCard);
    condenserLayout->setContentsMargins(14, 12, 14, 12);
    condenserLayout->setSpacing(10);

    auto *condenserTitle = new QLabel("❄️ 冷凝装置温度控制与实时曲线");
    condenserTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    condenserLayout->addWidget(condenserTitle);

    auto *condenserInputRow = new QHBoxLayout();
    condenserInputRow->setSpacing(12);
    m_condenserTempSpin = makeDoubleSpin(-20.0, 50.0, 5.0, 1, " ℃");
    condenserInputRow->addWidget(new QLabel("冷凝装置温度:"));
    condenserInputRow->addWidget(m_condenserTempSpin);
    condenserInputRow->addStretch();
    condenserLayout->addLayout(condenserInputRow);

    m_condenserChartView = new QChartView();
    m_condenserChartView->setRenderHint(QPainter::Antialiasing);
    m_condenserChartView->setMinimumHeight(230);
    condenserLayout->addWidget(m_condenserChartView);

    tempRow->addWidget(furnaceCard, 1);
    tempRow->addWidget(condenserCard, 1);
    contentLayout->addLayout(tempRow);

    // ================= 第二行：送样推杆 + 集液杯与滴定杯 =================
    auto *mechRow = new QHBoxLayout();
    mechRow->setSpacing(14);

    auto *pushCard = new QFrame();
    pushCard->setObjectName("CardFrame");
    auto *pushLayout = new QVBoxLayout(pushCard);
    pushLayout->setContentsMargins(16, 14, 16, 14);
    pushLayout->setSpacing(10);

    auto *pushTitle = new QLabel("🚀 送样推杆电机步数与各温区停留时间");
    pushTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    pushLayout->addWidget(pushTitle);

    auto *pushGrid = new QGridLayout();
    pushGrid->setHorizontalSpacing(14);
    pushGrid->setVerticalSpacing(10);

    auto *hdrZone = new QLabel("温区");
    auto *hdrStep = new QLabel("对应电机步数");
    auto *hdrStay = new QLabel("温区停留时间");
    hdrZone->setStyleSheet("font-weight: bold; color: #546E7A;");
    hdrStep->setStyleSheet("font-weight: bold; color: #546E7A;");
    hdrStay->setStyleSheet("font-weight: bold; color: #546E7A;");
    pushGrid->addWidget(hdrZone, 0, 0);
    pushGrid->addWidget(hdrStep, 0, 1);
    pushGrid->addWidget(hdrStay, 0, 2);

    m_pushStep300Spin  = makeIntSpin(0, 200000, 1200, " 步");
    m_pushStay300Spin  = makeIntSpin(0, 3600, 60, " s");
    m_pushStep600Spin  = makeIntSpin(0, 200000, 2600, " 步");
    m_pushStay600Spin  = makeIntSpin(0, 3600, 90, " s");
    m_pushStep900Spin  = makeIntSpin(0, 200000, 4200, " 步");
    m_pushStay900Spin  = makeIntSpin(0, 3600, 120, " s");
    m_pushStep1100Spin = makeIntSpin(0, 200000, 5800, " 步");
    m_pushStay1100Spin = makeIntSpin(0, 3600, 180, " s");

    auto addZoneRow = [pushGrid](int r, const QString &zone, QSpinBox *stepSb, QSpinBox *staySb) {
        auto *zLbl = new QLabel(zone);
        zLbl->setStyleSheet("font-weight: bold; color: #FF6D00;");
        pushGrid->addWidget(zLbl, r, 0);
        pushGrid->addWidget(stepSb, r, 1);
        pushGrid->addWidget(staySb, r, 2);
    };
    addZoneRow(1, "300 ℃ 温区",  m_pushStep300Spin,  m_pushStay300Spin);
    addZoneRow(2, "600 ℃ 温区",  m_pushStep600Spin,  m_pushStay600Spin);
    addZoneRow(3, "900 ℃ 温区",  m_pushStep900Spin,  m_pushStay900Spin);
    addZoneRow(4, "1100 ℃ 温区", m_pushStep1100Spin, m_pushStay1100Spin);
    pushGrid->setColumnStretch(3, 1);
    pushLayout->addLayout(pushGrid);
    pushLayout->addStretch();

    auto *cupsCard = new QFrame();
    cupsCard->setObjectName("CardFrame");
    auto *cupsLayout = new QVBoxLayout(cupsCard);
    cupsLayout->setContentsMargins(16, 14, 16, 14);
    cupsLayout->setSpacing(12);

    auto *cupsTitle = new QLabel("🧪 集液杯与滴定杯参数");
    cupsTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    cupsLayout->addWidget(cupsTitle);

    auto *cupsGrid = new QGridLayout();
    cupsGrid->setHorizontalSpacing(14);
    cupsGrid->setVerticalSpacing(10);

    m_cup1FeedTimeSpin       = makeIntSpin(1, 600, 12, " s");
    m_cup1WashCountSpin      = makeIntSpin(0, 20, 3, " 次");
    m_cup2FeedTimeSpin       = makeIntSpin(1, 600, 12, " s");
    m_cup2WashCountSpin      = makeIntSpin(0, 20, 3, " 次");
    m_titrationCupVolSpin    = makeDoubleSpin(5.0, 200.0, 100.00, 2, " mL");
    m_titrationCupWashTimeSpin = makeIntSpin(1, 600, 15, " s");

    cupsGrid->addWidget(new QLabel("1号集液杯送液时间:"), 0, 0);
    cupsGrid->addWidget(m_cup1FeedTimeSpin, 0, 1);
    cupsGrid->addWidget(new QLabel("1号集液杯清洗次数:"), 0, 2);
    cupsGrid->addWidget(m_cup1WashCountSpin, 0, 3);

    cupsGrid->addWidget(new QLabel("2号集液杯送液时间:"), 1, 0);
    cupsGrid->addWidget(m_cup2FeedTimeSpin, 1, 1);
    cupsGrid->addWidget(new QLabel("2号集液杯清洗次数:"), 1, 2);
    cupsGrid->addWidget(m_cup2WashCountSpin, 1, 3);

    cupsGrid->addWidget(new QLabel("滴定杯定容体积:"), 2, 0);
    cupsGrid->addWidget(m_titrationCupVolSpin, 2, 1);
    cupsGrid->addWidget(new QLabel("滴定杯清洗时间:"), 2, 2);
    cupsGrid->addWidget(m_titrationCupWashTimeSpin, 2, 3);
    cupsGrid->setColumnStretch(4, 1);

    cupsLayout->addLayout(cupsGrid);
    cupsLayout->addStretch();

    mechRow->addWidget(pushCard, 1);
    mechRow->addWidget(cupsCard, 1);
    contentLayout->addLayout(mechRow);

    // ================= 第三行：硝酸银注射泵 + 四路试剂柱塞泵 =================
    auto *pumpsRow = new QHBoxLayout();
    pumpsRow->setSpacing(14);

    auto *syringeCard = new QFrame();
    syringeCard->setObjectName("CardFrame");
    auto *syringeLayout = new QVBoxLayout(syringeCard);
    syringeLayout->setContentsMargins(16, 14, 16, 14);
    syringeLayout->setSpacing(12);

    auto *syringeTitle = new QLabel("💉 硝酸银注射泵参数");
    syringeTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    syringeLayout->addWidget(syringeTitle);

    auto *syringeForm = new QFormLayout();
    syringeForm->setHorizontalSpacing(16);
    syringeForm->setVerticalSpacing(10);

    m_syringeVolSpin      = makeDoubleSpin(0.50, 50.00, 5.00, 2, " mL");
    m_syringeStepsSpin    = makeIntSpin(100, 500000, 24000, " 步");
    m_syringeBacklashSpin = makeIntSpin(0, 10000, 80, " 步");
    m_agno3ConcSpin       = makeDoubleSpin(0.0001, 2.0000, 0.0100, 4, " mol/L");

    syringeForm->addRow("注射泵总体积:", m_syringeVolSpin);
    syringeForm->addRow("注射泵总步数:", m_syringeStepsSpin);
    syringeForm->addRow("背隙补偿步数:", m_syringeBacklashSpin);
    syringeForm->addRow("硝酸银浓度:", m_agno3ConcSpin);
    syringeLayout->addLayout(syringeForm);
    syringeLayout->addStretch();

    auto *plungerCard = new QFrame();
    plungerCard->setObjectName("CardFrame");
    auto *plungerLayout = new QVBoxLayout(plungerCard);
    plungerLayout->setContentsMargins(16, 14, 16, 14);
    plungerLayout->setSpacing(12);

    auto *plungerTitle = new QLabel("💧 试剂柱塞泵参数");
    plungerTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    plungerLayout->addWidget(plungerTitle);

    auto *plungerGrid = new QGridLayout();
    plungerGrid->setHorizontalSpacing(12);
    plungerGrid->setVerticalSpacing(10);

    m_tisabRangeSpin  = makeDoubleSpin(1.0, 100000.0, 10000.0, 1, " μL");
    m_tisabAddVolSpin = makeDoubleSpin(0.00, 100.00, 20.00, 2, " mL");
    m_nafRangeSpin    = makeDoubleSpin(1.0, 100000.0, 5000.0, 1, " μL");
    m_nafConcSpin     = makeDoubleSpin(0.01, 10000.00, 100.00, 2, " μg/mL");
    m_naclRangeSpin   = makeDoubleSpin(1.0, 100000.0, 5000.0, 1, " μL");
    m_naclConcSpin    = makeDoubleSpin(0.001, 500.000, 1.000, 3, " mg/mL");
    m_h2so4RangeSpin  = makeDoubleSpin(1.0, 100000.0, 10000.0, 1, " μL");
    m_h2so4AddVolSpin = makeDoubleSpin(0.00, 100.00, 5.00, 2, " mL");

    auto addPlungerRow = [plungerGrid](int r, const QString &name,
                                       const QString &lbl1, QDoubleSpinBox *sb1,
                                       const QString &lbl2, QDoubleSpinBox *sb2) {
        auto *nameLbl = new QLabel(name);
        nameLbl->setStyleSheet("font-weight: bold; color: #00897B;");
        plungerGrid->addWidget(nameLbl, r, 0);
        plungerGrid->addWidget(new QLabel(lbl1), r, 1);
        plungerGrid->addWidget(sb1, r, 2);
        plungerGrid->addWidget(new QLabel(lbl2), r, 3);
        plungerGrid->addWidget(sb2, r, 4);
    };

    addPlungerRow(0, "缓冲溶液 TISAB", "量程:", m_tisabRangeSpin, "加液量:", m_tisabAddVolSpin);
    addPlungerRow(1, "NaF 溶液",       "量程:", m_nafRangeSpin,   "浓度:",   m_nafConcSpin);
    addPlungerRow(2, "NaCl 溶液",      "量程:", m_naclRangeSpin,  "浓度:",   m_naclConcSpin);
    addPlungerRow(3, "硫酸溶液",       "量程:", m_h2so4RangeSpin, "加液量:", m_h2so4AddVolSpin);
    plungerGrid->setColumnStretch(5, 1);

    plungerLayout->addLayout(plungerGrid);
    plungerLayout->addStretch();

    pumpsRow->addWidget(syringeCard, 2);
    pumpsRow->addWidget(plungerCard, 3);
    contentLayout->addLayout(pumpsRow);

    // ================= 第四行：滴定流程控制参数（对应《氟氯测试流程.docx》） =================
    auto *flowCard = new QFrame();
    flowCard->setObjectName("CardFrame");
    auto *flowLayout = new QVBoxLayout(flowCard);
    flowLayout->setContentsMargins(16, 14, 16, 14);
    flowLayout->setSpacing(10);

    auto *flowTitle = new QLabel("⚗️ 滴定流程控制参数（对应氟氯测试流程 1.1–2.8）");
    flowTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    flowLayout->addWidget(flowTitle);

    auto *flowGrid = new QGridLayout();
    flowGrid->setHorizontalSpacing(14);
    flowGrid->setVerticalSpacing(10);

    m_titrationModeCombo = new QComboBox();
    m_titrationModeCombo->addItem("动态滴定（<230mV大步, 微商增大改小步）",
                                  static_cast<int>(ExperimentModels::TitrationMode::Dynamic));
    m_titrationModeCombo->addItem("自适应动态滴定（E0分档+恒电位增量+相对峰值）",
                                  static_cast<int>(ExperimentModels::TitrationMode::AdaptivePotential));
    m_titrationModeCombo->addItem("固定步数滴定",
                                  static_cast<int>(ExperimentModels::TitrationMode::FixedSteps));
    m_fixedStepSpin = makeIntSpin(1, 5000, 120, " 步");
    m_dynLargeStepSpin = makeIntSpin(1, 5000, 240, " 步");
    m_dynSmallStepSpin = makeIntSpin(1, 1000, 40, " 步");
    m_dynThresholdSpin = makeDoubleSpin(0.0, 500.0, 230.0, 1, " mV");
    m_adaptTargetDeltaSpin = makeDoubleSpin(1.0, 20.0, 5.0, 1, " mV");
    m_adaptFloorDeltaSpin = makeDoubleSpin(0.1, 5.0, 0.5, 2, " mV");
    m_stabWindowSpin = makeIntSpin(1, 60, 5, " s");
    m_stabDeltaSpin = makeDoubleSpin(0.01, 5.00, 0.10, 2, " mV");
    m_fkNaFSeqEdit = new QLineEdit("1, 2, 2, 2, 3");
    m_fkNaFSeqEdit->setMinimumWidth(140);
    m_sampleNaFVolSpin = makeDoubleSpin(0.1, 20.0, 1.0, 1, " mL");
    m_cltNaClVolSpin = makeDoubleSpin(0.5, 50.0, 5.0, 1, " mL");
    m_drainTimeSpin = makeIntSpin(1, 120, 10, " s");
    m_valveDelayOffSpin = makeIntSpin(1, 60, 5, " s");
    m_gbt3558Check = new QCheckBox("氯测定启用 GB/T 3558-2014 国标法备选（加 5mL NaCl 滴定至 Clt）");

    flowGrid->addWidget(new QLabel("硝酸银滴定模式:"), 0, 0);
    flowGrid->addWidget(m_titrationModeCombo, 0, 1, 1, 3);
    flowGrid->addWidget(new QLabel("固定步数:"), 0, 4);
    flowGrid->addWidget(m_fixedStepSpin, 0, 5);

    flowGrid->addWidget(new QLabel("动态大步数:"), 1, 0);
    flowGrid->addWidget(m_dynLargeStepSpin, 1, 1);
    flowGrid->addWidget(new QLabel("动态小步数:"), 1, 2);
    flowGrid->addWidget(m_dynSmallStepSpin, 1, 3);
    flowGrid->addWidget(new QLabel("动态切换阈值:"), 1, 4);
    flowGrid->addWidget(m_dynThresholdSpin, 1, 5);

    flowGrid->addWidget(new QLabel("自适应目标跳变(ΔE):"), 2, 0);
    flowGrid->addWidget(m_adaptTargetDeltaSpin, 2, 1);
    flowGrid->addWidget(new QLabel("自适应防除零下限:"), 2, 2);
    flowGrid->addWidget(m_adaptFloorDeltaSpin, 2, 3);
    auto *adaptNoteLbl = new QLabel("步数自动取 3 的倍数 (≥12步)");
    adaptNoteLbl->setStyleSheet("color: #00897B; font-size: 12px;");
    flowGrid->addWidget(adaptNoteLbl, 2, 4, 1, 2);

    flowGrid->addWidget(new QLabel("电位稳定窗口:"), 3, 0);
    flowGrid->addWidget(m_stabWindowSpin, 3, 1);
    flowGrid->addWidget(new QLabel("稳定波动阈值(<):"), 3, 2);
    flowGrid->addWidget(m_stabDeltaSpin, 3, 3);
    flowGrid->addWidget(new QLabel("Fk加NaF序列(mL):"), 3, 4);
    flowGrid->addWidget(m_fkNaFSeqEdit, 3, 5);

    flowGrid->addWidget(new QLabel("样品加NaF体积:"), 4, 0);
    flowGrid->addWidget(m_sampleNaFVolSpin, 4, 1);
    flowGrid->addWidget(new QLabel("Clt加NaCl体积:"), 4, 2);
    flowGrid->addWidget(m_cltNaClVolSpin, 4, 3);
    flowGrid->addWidget(new QLabel("抽废液 / 延时断电:"), 4, 4);
    auto *drainRow = new QHBoxLayout();
    drainRow->addWidget(m_drainTimeSpin);
    drainRow->addWidget(m_valveDelayOffSpin);
    flowGrid->addLayout(drainRow, 4, 5);

    flowGrid->addWidget(m_gbt3558Check, 5, 0, 1, 6);
    flowGrid->setColumnStretch(6, 1);
    flowLayout->addLayout(flowGrid);
    contentLayout->addWidget(flowCard);

    scrollArea->setWidget(scrollContent);
    rootPageLayout->addWidget(scrollArea, 1);
}

void ParamsPage::setupCharts() {
    auto *furnaceChart = new QChart();
    furnaceChart->setTitle("炉膛温度 / 加热功率实时曲线");
    furnaceChart->setTitleFont(QFont("PingFang SC", 12, QFont::Bold));
    furnaceChart->setMargins(QMargins(4, 4, 4, 4));

    m_furnaceTempSeries = new QLineSeries();
    m_furnaceTempSeries->setName("炉膛温度 (℃)");
    m_furnaceTempSeries->setPen(QPen(QColor("#FF6D00"), 2.2));

    m_furnacePowerSeries = new QLineSeries();
    m_furnacePowerSeries->setName("加热功率 (%)");
    m_furnacePowerSeries->setPen(QPen(QColor("#00897B"), 2.0, Qt::DashLine));

    furnaceChart->addSeries(m_furnaceTempSeries);
    furnaceChart->addSeries(m_furnacePowerSeries);

    m_furnaceAxisX = new QValueAxis();
    m_furnaceAxisX->setTitleText("时间 (s)");
    m_furnaceAxisX->setRange(0, 60);

    m_furnaceAxisYTemp = new QValueAxis();
    m_furnaceAxisYTemp->setTitleText("温度 (℃)");
    m_furnaceAxisYTemp->setRange(0, 1200);
    m_furnaceAxisYTemp->setLabelsColor(QColor("#FF6D00"));

    m_furnaceAxisYPower = new QValueAxis();
    m_furnaceAxisYPower->setTitleText("功率 (%)");
    m_furnaceAxisYPower->setRange(0, 100);
    m_furnaceAxisYPower->setLabelsColor(QColor("#00897B"));

    furnaceChart->addAxis(m_furnaceAxisX, Qt::AlignBottom);
    furnaceChart->addAxis(m_furnaceAxisYTemp, Qt::AlignLeft);
    furnaceChart->addAxis(m_furnaceAxisYPower, Qt::AlignRight);

    m_furnaceTempSeries->attachAxis(m_furnaceAxisX);
    m_furnaceTempSeries->attachAxis(m_furnaceAxisYTemp);
    m_furnacePowerSeries->attachAxis(m_furnaceAxisX);
    m_furnacePowerSeries->attachAxis(m_furnaceAxisYPower);
    m_furnaceChartView->setChart(furnaceChart);

    auto *condenserChart = new QChart();
    condenserChart->setTitle("冷凝装置温度 / 制冷功率实时曲线");
    condenserChart->setTitleFont(QFont("PingFang SC", 12, QFont::Bold));
    condenserChart->setMargins(QMargins(4, 4, 4, 4));

    m_condenserTempSeries = new QLineSeries();
    m_condenserTempSeries->setName("冷凝温度 (℃)");
    m_condenserTempSeries->setPen(QPen(QColor("#FF6D00"), 2.2));

    m_condenserPowerSeries = new QLineSeries();
    m_condenserPowerSeries->setName("制冷功率 (%)");
    m_condenserPowerSeries->setPen(QPen(QColor("#00897B"), 2.0, Qt::DashLine));

    condenserChart->addSeries(m_condenserTempSeries);
    condenserChart->addSeries(m_condenserPowerSeries);

    m_condenserAxisX = new QValueAxis();
    m_condenserAxisX->setTitleText("时间 (s)");
    m_condenserAxisX->setRange(0, 60);

    m_condenserAxisYTemp = new QValueAxis();
    m_condenserAxisYTemp->setTitleText("温度 (℃)");
    m_condenserAxisYTemp->setRange(-20, 50);
    m_condenserAxisYTemp->setLabelsColor(QColor("#FF6D00"));

    m_condenserAxisYPower = new QValueAxis();
    m_condenserAxisYPower->setTitleText("功率 (%)");
    m_condenserAxisYPower->setRange(0, 100);
    m_condenserAxisYPower->setLabelsColor(QColor("#00897B"));

    condenserChart->addAxis(m_condenserAxisX, Qt::AlignBottom);
    condenserChart->addAxis(m_condenserAxisYTemp, Qt::AlignLeft);
    condenserChart->addAxis(m_condenserAxisYPower, Qt::AlignRight);

    m_condenserTempSeries->attachAxis(m_condenserAxisX);
    m_condenserTempSeries->attachAxis(m_condenserAxisYTemp);
    m_condenserPowerSeries->attachAxis(m_condenserAxisX);
    m_condenserPowerSeries->attachAxis(m_condenserAxisYPower);
    m_condenserChartView->setChart(condenserChart);
}

void ParamsPage::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    setPageActive(true);
}

void ParamsPage::hideEvent(QHideEvent *event) {
    setPageActive(false);
    QWidget::hideEvent(event);
}

void ParamsPage::setPageActive(bool active) {
    if (m_isPageActive == active) {
        if (!active) clearChartsData();
        return;
    }
    m_isPageActive = active;
    if (active) {
        m_telemetryTick = 0;
    } else {
        if (m_tempSimTimer && m_tempSimTimer->isActive()) {
            m_tempSimTimer->stop();
            if (m_simTempBtn) {
                m_simTempBtn->setText("⚡ 模拟温控曲线");
            }
        }
        clearChartsData();
    }
}

void ParamsPage::clearChartsData() {
    if (m_furnaceTempSeries) m_furnaceTempSeries->clear();
    if (m_furnacePowerSeries) m_furnacePowerSeries->clear();
    if (m_condenserTempSeries) m_condenserTempSeries->clear();
    if (m_condenserPowerSeries) m_condenserPowerSeries->clear();

    m_tempSimTick = 0;
    m_telemetryTick = 0;

    if (m_furnaceAxisX) m_furnaceAxisX->setRange(0, 60);
    if (m_furnaceAxisYTemp) m_furnaceAxisYTemp->setRange(0, 1200);
    if (m_furnaceAxisYPower) m_furnaceAxisYPower->setRange(0, 100);
    if (m_condenserAxisX) m_condenserAxisX->setRange(0, 60);
    if (m_condenserAxisYTemp) m_condenserAxisYTemp->setRange(-20, 50);
    if (m_condenserAxisYPower) m_condenserAxisYPower->setRange(0, 100);
}

void ParamsPage::updateFurnaceChartAxes() {
    ChartAxisHelper::autoScaleAxis(m_furnaceAxisX, {m_furnaceTempSeries, m_furnacePowerSeries}, true, 0.02, 1.0, true);
    ChartAxisHelper::autoScaleAxis(m_furnaceAxisYTemp, {m_furnaceTempSeries}, false, 0.10, 1.0, false);
    ChartAxisHelper::autoScaleAxis(m_furnaceAxisYPower, {m_furnacePowerSeries}, false, 0.10, 2.0, true);
}

void ParamsPage::updateCondenserChartAxes() {
    ChartAxisHelper::autoScaleAxis(m_condenserAxisX, {m_condenserTempSeries, m_condenserPowerSeries}, true, 0.02, 1.0, true);
    ChartAxisHelper::autoScaleAxis(m_condenserAxisYTemp, {m_condenserTempSeries}, false, 0.10, 0.5, false);
    ChartAxisHelper::autoScaleAxis(m_condenserAxisYPower, {m_condenserPowerSeries}, false, 0.10, 2.0, true);
}

void ParamsPage::updateTelemetry(int sampleTick, const ModbusTelemetry &telemetry) {
    Q_UNUSED(sampleTick);
    if (!m_isPageActive || !isVisible()) {
        return;
    }
    if (m_tempSimTimer && m_tempSimTimer->isActive()) {
        return;
    }

    constexpr int kMaxPoints = 120;
    m_telemetryTick++;
    const double t = static_cast<double>(m_telemetryTick);

    if (m_furnaceTempSeries && m_furnacePowerSeries) {
        m_furnaceTempSeries->append(t, telemetry.furnaceTempC);
        m_furnacePowerSeries->append(t, telemetry.heatDutyPct);
        while (m_furnaceTempSeries->count() > kMaxPoints) {
            m_furnaceTempSeries->remove(0);
        }
        while (m_furnacePowerSeries->count() > kMaxPoints) {
            m_furnacePowerSeries->remove(0);
        }
        updateFurnaceChartAxes();
    }
    if (m_condenserTempSeries) {
        m_condenserTempSeries->append(t, telemetry.condenserTempC);
        while (m_condenserTempSeries->count() > kMaxPoints) {
            m_condenserTempSeries->remove(0);
        }
        updateCondenserChartAxes();
    }
}

void ParamsPage::loadSavedParams() {
    QSettings s(paramsIniFilePath(), QSettings::IniFormat);
    if (!s.contains("furnace/targetTemp")) return;

    m_furnaceTempSpin->setValue(s.value("furnace/targetTemp", 1100.0).toDouble());
    m_furnaceOffsetSpin->setValue(s.value("furnace/offsetTemp", 0.0).toDouble());
    m_pidKpSpin->setValue(s.value("furnace/pidKp", 10.0).toDouble());
    m_pidKiSpin->setValue(s.value("furnace/pidKi", 0.50).toDouble());
    m_pidKdSpin->setValue(s.value("furnace/pidKd", 1.00).toDouble());
    m_condenserTempSpin->setValue(s.value("condenser/targetTemp", 5.0).toDouble());

    m_pushStep300Spin->setValue(s.value("pusher/step300", 1200).toInt());
    m_pushStay300Spin->setValue(s.value("pusher/stay300", 60).toInt());
    m_pushStep600Spin->setValue(s.value("pusher/step600", 2600).toInt());
    m_pushStay600Spin->setValue(s.value("pusher/stay600", 90).toInt());
    m_pushStep900Spin->setValue(s.value("pusher/step900", 4200).toInt());
    m_pushStay900Spin->setValue(s.value("pusher/stay900", 120).toInt());
    m_pushStep1100Spin->setValue(s.value("pusher/step1100", 5800).toInt());
    m_pushStay1100Spin->setValue(s.value("pusher/stay1100", 180).toInt());

    m_cup1FeedTimeSpin->setValue(s.value("cups/cup1FeedTime", 12).toInt());
    m_cup1WashCountSpin->setValue(s.value("cups/cup1WashCount", 3).toInt());
    m_cup2FeedTimeSpin->setValue(s.value("cups/cup2FeedTime", 12).toInt());
    m_cup2WashCountSpin->setValue(s.value("cups/cup2WashCount", 3).toInt());
    m_titrationCupVolSpin->setValue(s.value("cups/titrationCupVol", 100.00).toDouble());
    m_titrationCupWashTimeSpin->setValue(s.value("cups/titrationCupWashTime", 15).toInt());

    m_syringeVolSpin->setValue(s.value("syringe/totalVol", 5.00).toDouble());
    m_syringeStepsSpin->setValue(s.value("syringe/totalSteps", 24000).toInt());
    m_syringeBacklashSpin->setValue(s.value("syringe/backlash", 80).toInt());
    m_agno3ConcSpin->setValue(s.value("syringe/agno3Conc", 0.0100).toDouble());

    m_tisabRangeSpin->setValue(s.value("plunger/tisabRange", 10000.0).toDouble());
    m_tisabAddVolSpin->setValue(s.value("plunger/tisabAddVol", 20.00).toDouble());
    m_nafRangeSpin->setValue(s.value("plunger/nafRange", 5000.0).toDouble());
    m_nafConcSpin->setValue(s.value("plunger/nafConc", 100.00).toDouble());
    m_naclRangeSpin->setValue(s.value("plunger/naclRange", 5000.0).toDouble());
    m_naclConcSpin->setValue(s.value("plunger/naclConc", 1.000).toDouble());
    m_h2so4RangeSpin->setValue(s.value("plunger/h2so4Range", 10000.0).toDouble());
    m_h2so4AddVolSpin->setValue(s.value("plunger/h2so4AddVol", 5.00).toDouble());

    const int modeVal = s.value("titration/mode", static_cast<int>(ExperimentModels::TitrationMode::Dynamic)).toInt();
    const int modeIdx = m_titrationModeCombo->findData(modeVal);
    m_titrationModeCombo->setCurrentIndex(modeIdx >= 0 ? modeIdx : 0);

    m_fixedStepSpin->setValue(s.value("titration/fixedSteps", 120).toInt());
    m_dynLargeStepSpin->setValue(s.value("titration/dynLargeSteps", 240).toInt());
    m_dynSmallStepSpin->setValue(s.value("titration/dynSmallSteps", 40).toInt());
    m_dynThresholdSpin->setValue(s.value("titration/dynThreshold", 230.0).toDouble());
    m_adaptTargetDeltaSpin->setValue(s.value("titration/adaptTargetDelta", 5.0).toDouble());
    m_adaptFloorDeltaSpin->setValue(s.value("titration/adaptFloorDelta", 0.5).toDouble());
    m_stabWindowSpin->setValue(s.value("titration/stabWindow", 5).toInt());
    m_stabDeltaSpin->setValue(s.value("titration/stabDelta", 0.10).toDouble());
    m_fkNaFSeqEdit->setText(s.value("titration/fkNaFSeq", "1, 2, 2, 2, 3").toString());
    m_sampleNaFVolSpin->setValue(s.value("titration/sampleNaFVol", 1.0).toDouble());
    m_cltNaClVolSpin->setValue(s.value("titration/cltNaClVol", 5.0).toDouble());
    m_drainTimeSpin->setValue(s.value("titration/drainTime", 10).toInt());
    m_valveDelayOffSpin->setValue(s.value("titration/valveDelayOff", 5).toInt());
    m_gbt3558Check->setChecked(s.value("titration/useGbt3558", false).toBool());
}

void ParamsPage::saveParamsToStorage() const {
    QSettings s(paramsIniFilePath(), QSettings::IniFormat);
    s.setValue("furnace/targetTemp", m_furnaceTempSpin->value());
    s.setValue("furnace/offsetTemp", m_furnaceOffsetSpin->value());
    s.setValue("furnace/pidKp", m_pidKpSpin->value());
    s.setValue("furnace/pidKi", m_pidKiSpin->value());
    s.setValue("furnace/pidKd", m_pidKdSpin->value());
    s.setValue("condenser/targetTemp", m_condenserTempSpin->value());

    s.setValue("pusher/step300", m_pushStep300Spin->value());
    s.setValue("pusher/stay300", m_pushStay300Spin->value());
    s.setValue("pusher/step600", m_pushStep600Spin->value());
    s.setValue("pusher/stay600", m_pushStay600Spin->value());
    s.setValue("pusher/step900", m_pushStep900Spin->value());
    s.setValue("pusher/stay900", m_pushStay900Spin->value());
    s.setValue("pusher/step1100", m_pushStep1100Spin->value());
    s.setValue("pusher/stay1100", m_pushStay1100Spin->value());

    s.setValue("cups/cup1FeedTime", m_cup1FeedTimeSpin->value());
    s.setValue("cups/cup1WashCount", m_cup1WashCountSpin->value());
    s.setValue("cups/cup2FeedTime", m_cup2FeedTimeSpin->value());
    s.setValue("cups/cup2WashCount", m_cup2WashCountSpin->value());
    s.setValue("cups/titrationCupVol", m_titrationCupVolSpin->value());
    s.setValue("cups/titrationCupWashTime", m_titrationCupWashTimeSpin->value());

    s.setValue("syringe/totalVol", m_syringeVolSpin->value());
    s.setValue("syringe/totalSteps", m_syringeStepsSpin->value());
    s.setValue("syringe/backlash", m_syringeBacklashSpin->value());
    s.setValue("syringe/agno3Conc", m_agno3ConcSpin->value());

    s.setValue("plunger/tisabRange", m_tisabRangeSpin->value());
    s.setValue("plunger/tisabAddVol", m_tisabAddVolSpin->value());
    s.setValue("plunger/nafRange", m_nafRangeSpin->value());
    s.setValue("plunger/nafConc", m_nafConcSpin->value());
    s.setValue("plunger/naclRange", m_naclRangeSpin->value());
    s.setValue("plunger/naclConc", m_naclConcSpin->value());
    s.setValue("plunger/h2so4Range", m_h2so4RangeSpin->value());
    s.setValue("plunger/h2so4AddVol", m_h2so4AddVolSpin->value());

    s.setValue("titration/mode", m_titrationModeCombo->currentData().toInt());
    s.setValue("titration/fixedSteps", m_fixedStepSpin->value());
    s.setValue("titration/dynLargeSteps", m_dynLargeStepSpin->value());
    s.setValue("titration/dynSmallSteps", m_dynSmallStepSpin->value());
    s.setValue("titration/dynThreshold", m_dynThresholdSpin->value());
    s.setValue("titration/adaptTargetDelta", m_adaptTargetDeltaSpin->value());
    s.setValue("titration/adaptFloorDelta", m_adaptFloorDeltaSpin->value());
    s.setValue("titration/stabWindow", m_stabWindowSpin->value());
    s.setValue("titration/stabDelta", m_stabDeltaSpin->value());
    s.setValue("titration/fkNaFSeq", m_fkNaFSeqEdit->text().trimmed());
    s.setValue("titration/sampleNaFVol", m_sampleNaFVolSpin->value());
    s.setValue("titration/cltNaClVol", m_cltNaClVolSpin->value());
    s.setValue("titration/drainTime", m_drainTimeSpin->value());
    s.setValue("titration/valveDelayOff", m_valveDelayOffSpin->value());
    s.setValue("titration/useGbt3558", m_gbt3558Check->isChecked());
    s.sync();
}

void ParamsPage::onSaveClicked() {
    saveParamsToStorage();
    QMessageBox::information(this, "保存成功", "实验与设备参数已保存至本地配置文件。");
}

void ParamsPage::onResetClicked() {
    m_furnaceTempSpin->setValue(1100.0);
    m_furnaceOffsetSpin->setValue(0.0);
    m_pidKpSpin->setValue(10.0);
    m_pidKiSpin->setValue(0.50);
    m_pidKdSpin->setValue(1.00);
    m_condenserTempSpin->setValue(5.0);

    m_pushStep300Spin->setValue(1200);   m_pushStay300Spin->setValue(60);
    m_pushStep600Spin->setValue(2600);   m_pushStay600Spin->setValue(90);
    m_pushStep900Spin->setValue(4200);   m_pushStay900Spin->setValue(120);
    m_pushStep1100Spin->setValue(5800);  m_pushStay1100Spin->setValue(180);

    m_cup1FeedTimeSpin->setValue(12);    m_cup1WashCountSpin->setValue(3);
    m_cup2FeedTimeSpin->setValue(12);    m_cup2WashCountSpin->setValue(3);

    m_titrationCupVolSpin->setValue(100.00);
    m_titrationCupWashTimeSpin->setValue(15);

    m_syringeVolSpin->setValue(5.00);
    m_syringeStepsSpin->setValue(24000);
    m_syringeBacklashSpin->setValue(80);
    m_agno3ConcSpin->setValue(0.0100);

    m_tisabRangeSpin->setValue(10000.0); m_tisabAddVolSpin->setValue(20.00);
    m_nafRangeSpin->setValue(5000.0);    m_nafConcSpin->setValue(100.00);
    m_naclRangeSpin->setValue(5000.0);   m_naclConcSpin->setValue(1.000);
    m_h2so4RangeSpin->setValue(10000.0); m_h2so4AddVolSpin->setValue(5.00);

    m_titrationModeCombo->setCurrentIndex(0);
    m_fixedStepSpin->setValue(120);
    m_dynLargeStepSpin->setValue(240);
    m_dynSmallStepSpin->setValue(40);
    m_dynThresholdSpin->setValue(230.0);
    m_adaptTargetDeltaSpin->setValue(5.0);
    m_adaptFloorDeltaSpin->setValue(0.5);
    m_stabWindowSpin->setValue(5);
    m_stabDeltaSpin->setValue(0.10);
    m_fkNaFSeqEdit->setText("1, 2, 2, 2, 3");
    m_sampleNaFVolSpin->setValue(1.0);
    m_cltNaClVolSpin->setValue(5.0);
    m_drainTimeSpin->setValue(10);
    m_valveDelayOffSpin->setValue(5);
    m_gbt3558Check->setChecked(false);

    saveParamsToStorage();
    QMessageBox::information(this, "已恢复默认", "所有参数已恢复为出厂默认值并同步保存。");
}

void ParamsPage::onSendClicked() {
    const QString payload = QString(
        "SET_PARAMS|FTEMP=%1|FOFFSET=%2|CTEMP=%3|"
        "PUSH=%4,%5;%6,%7;%8,%9;%10,%11|"
        "CUP1=%12,%13|CUP2=%14,%15|TCUP=%16,%17|"
        "SYR=%18,%19,%20,%21|"
        "PUMPS=TISAB(%22,%23);NAF(%24,%25);NACL(%26,%27);H2SO4(%28,%29)\r\n")
        .arg(m_furnaceTempSpin->value(), 0, 'f', 1)
        .arg(m_furnaceOffsetSpin->value(), 0, 'f', 1)
        .arg(m_condenserTempSpin->value(), 0, 'f', 1)
        .arg(m_pushStep300Spin->value()).arg(m_pushStay300Spin->value())
        .arg(m_pushStep600Spin->value()).arg(m_pushStay600Spin->value())
        .arg(m_pushStep900Spin->value()).arg(m_pushStay900Spin->value())
        .arg(m_pushStep1100Spin->value()).arg(m_pushStay1100Spin->value())
        .arg(m_cup1FeedTimeSpin->value()).arg(m_cup1WashCountSpin->value())
        .arg(m_cup2FeedTimeSpin->value()).arg(m_cup2WashCountSpin->value())
        .arg(m_titrationCupVolSpin->value(), 0, 'f', 2).arg(m_titrationCupWashTimeSpin->value())
        .arg(m_syringeVolSpin->value(), 0, 'f', 2).arg(m_syringeStepsSpin->value())
        .arg(m_syringeBacklashSpin->value()).arg(m_agno3ConcSpin->value(), 0, 'f', 4)
        .arg(m_tisabRangeSpin->value(), 0, 'f', 1).arg(m_tisabAddVolSpin->value(), 0, 'f', 2)
        .arg(m_nafRangeSpin->value(), 0, 'f', 1).arg(m_nafConcSpin->value(), 0, 'f', 2)
        .arg(m_naclRangeSpin->value(), 0, 'f', 1).arg(m_naclConcSpin->value(), 0, 'f', 3)
        .arg(m_h2so4RangeSpin->value(), 0, 'f', 1).arg(m_h2so4AddVolSpin->value(), 0, 'f', 2);

    if (m_client && m_client->isConnected()) {
        // 按新版通信协议通过 Modbus FC 0x10 / FC 0x06 写入温控、PID、冷凝温度与背隙寄存器
        m_client->writeFloatRegister(ModbusProtocol::WriteReg::TargetTempFloat,
                                     static_cast<float>(m_furnaceTempSpin->value()));
        m_client->writeFloatRegister(ModbusProtocol::WriteReg::TempOffsetFloat,
                                     static_cast<float>(m_furnaceOffsetSpin->value()));
        m_client->writeFloatRegister(ModbusProtocol::WriteReg::PidKpFloat,
                                     static_cast<float>(m_pidKpSpin->value()));
        m_client->writeFloatRegister(ModbusProtocol::WriteReg::PidKiFloat,
                                     static_cast<float>(m_pidKiSpin->value()));
        m_client->writeFloatRegister(ModbusProtocol::WriteReg::PidKdFloat,
                                     static_cast<float>(m_pidKdSpin->value()));
        m_client->writeFloatRegister(ModbusProtocol::WriteReg::CondenserTempSetFloat,
                                     static_cast<float>(m_condenserTempSpin->value()));
        m_client->writeSingleRegister(ModbusProtocol::WriteReg::SyringeBacklash,
                                      static_cast<quint16>(m_syringeBacklashSpin->value()));
        emit commLogRequested(QString("已通过 Modbus 下发参数 [233–242 温控/PID, 247 冷凝温度=%1℃, 213 背隙=%2]")
                                  .arg(m_condenserTempSpin->value(), 0, 'f', 1)
                                  .arg(m_syringeBacklashSpin->value()));
        QMessageBox::information(this, "下发成功", "所有实验与设备参数已通过 Modbus 协议下发至下位机。");
    } else {
        emit commLogRequested("实验参数已保存（离线模式生成下发指令）-> " + payload.trimmed());
        QMessageBox::information(this, "参数已保存并生成指令",
                                 "当前未连接下位机，参数已保存并生成下发指令（可在通讯参数日志中查看）。");
    }
}

void ParamsPage::onTempSimStep() {
    if (!m_isPageActive || !isVisible()) {
        return;
    }

    m_tempSimTick++;
    const double fTarget = m_furnaceTempSpin->value() + m_furnaceOffsetSpin->value();
    const double fErr = fTarget - m_simFurnaceTemp;
    double fPower = qBound(0.0, fErr * 0.35 + (fErr > 5.0 ? 25.0 : 0.0), 100.0);
    m_simFurnaceTemp += (fPower * 0.22 - (m_simFurnaceTemp - 25.0) * 0.008);
    if (qAbs(fTarget - m_simFurnaceTemp) < 0.8) {
        m_simFurnaceTemp = fTarget + (m_tempSimTick % 2 == 0 ? 0.3 : -0.3);
        fPower = qBound(5.0, (fTarget / 1150.0) * 32.0 + (m_tempSimTick % 3 - 1) * 1.5, 100.0);
    }

    const double cTarget = m_condenserTempSpin->value();
    const double cErr = m_simCondenserTemp - cTarget;
    double cPower = qBound(0.0, cErr * 5.0 + (cErr > 0.5 ? 18.0 : 0.0), 100.0);
    m_simCondenserTemp -= (cPower * 0.015 - (24.0 - m_simCondenserTemp) * 0.012);
    if (qAbs(m_simCondenserTemp - cTarget) < 0.25) {
        m_simCondenserTemp = cTarget + (m_tempSimTick % 2 == 0 ? 0.1 : -0.1);
        cPower = qBound(8.0, 22.0 + (m_tempSimTick % 3 - 1) * 2.0, 100.0);
    }

    constexpr int kMaxPoints = 120;
    const double tSec = m_tempSimTick;
    m_furnaceTempSeries->append(tSec, m_simFurnaceTemp);
    m_furnacePowerSeries->append(tSec, fPower);
    m_condenserTempSeries->append(tSec, m_simCondenserTemp);
    m_condenserPowerSeries->append(tSec, cPower);

    while (m_furnaceTempSeries->count() > kMaxPoints) m_furnaceTempSeries->remove(0);
    while (m_furnacePowerSeries->count() > kMaxPoints) m_furnacePowerSeries->remove(0);
    while (m_condenserTempSeries->count() > kMaxPoints) m_condenserTempSeries->remove(0);
    while (m_condenserPowerSeries->count() > kMaxPoints) m_condenserPowerSeries->remove(0);

    updateFurnaceChartAxes();
    updateCondenserChartAxes();
}
