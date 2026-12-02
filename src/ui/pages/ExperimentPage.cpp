/**
 * @file ExperimentPage.cpp
 * @brief 【实验界面】实现：负责样品任务表内联编辑（含测试项/标样/方法/集液杯下拉框）、
 *        标样拟合与重算、氟/氯双曲线绘制及下位机遥测刷新
 */

#include "ExperimentPage.h"
#include "db/DatabaseManager.h"
#include "ui/ChartAxisHelper.h"
#include "ui/pages/ParamsPage.h"
#include "ui/pages/StandardsMethodsPage.h"

#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSet>
#include <QStyle>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>

using namespace ExperimentModels;

namespace {
constexpr int kMaxExperimentCurvePoints = 600;

bool isCalibTestType(const QString &testType) {
    return testType == "Fk+Clt" || testType == "仅Fk" || testType == "仅Clt";
}

bool isSampleOrStandardTestType(const QString &testType) {
    return testType == "样品测试" || testType == "标样测试";
}
} // namespace

ExperimentPage::ExperimentPage(ModbusClient *client, QWidget *parent)
    : QWidget(parent), m_client(client), m_titrationWorkflow(new TitrationWorkflow(client, this)) {
    setupUi();
    setupCharts();
    setupConnections();
}

void ExperimentPage::setStandardsMethodsPage(StandardsMethodsPage *page) {
    m_standardsPage = page;
    if (m_standardsPage) {
        syncMethodChoices(m_standardsPage->methodNames());
        syncStandardChoices(m_standardsPage->standardNames());
    }
}

void ExperimentPage::setParamsPage(ParamsPage *page) {
    m_paramsPage = page;
}

QStringList ExperimentPage::currentMethodNames() const {
    QStringList methods = m_standardsPage ? m_standardsPage->methodNames() : QStringList();
    if (methods.isEmpty()) {
        const auto dbMethods = DatabaseManager::instance().loadMethods();
        for (const auto &m : dbMethods) {
            if (!m.name.trimmed().isEmpty() && !methods.contains(m.name.trimmed())) {
                methods.append(m.name.trimmed());
            }
        }
    }
    if (methods.isEmpty()) {
        methods << "煤炭氟氯标准方法" << "矿石精粉通用方法";
    }
    return methods;
}

QStringList ExperimentPage::currentStandardNames() const {
    QStringList stds = m_standardsPage ? m_standardsPage->standardNames() : QStringList();
    if (stds.isEmpty()) {
        const auto fList = DatabaseManager::instance().loadFluorineStandards();
        for (const auto &s : fList) {
            if (!s.name.trimmed().isEmpty() && !stds.contains(s.name.trimmed())) {
                stds.append(s.name.trimmed());
            }
        }
        const auto clList = DatabaseManager::instance().loadChlorineStandards();
        for (const auto &s : clList) {
            if (!s.name.trimmed().isEmpty() && !stds.contains(s.name.trimmed())) {
                stds.append(s.name.trimmed());
            }
        }
    }
    if (stds.isEmpty()) {
        stds << "GBW11121 煤标样-低氟"
             << "GBW11122 煤标样-中氟"
             << "GBW11123 煤标样-高氟"
             << "GBW11125 煤标样-低氯"
             << "GBW11126 煤标样-中氯"
             << "GBW11127 煤标样-高氯";
    }
    return stds;
}

void ExperimentPage::syncMethodChoices(const QStringList &methodNames) {
    if (!m_resultTable || methodNames.isEmpty()) return;
    for (int r = 0; r < m_resultTable->rowCount(); ++r) {
        if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(r, ColMethod))) {
            const QString current = cb->currentText();
            cb->blockSignals(true);
            cb->clear();
            cb->addItems(methodNames);
            const int idx = cb->findText(current);
            cb->setCurrentIndex(idx >= 0 ? idx : 0);
            if (auto *it = m_resultTable->item(r, ColMethod)) {
                m_isUpdatingTable = true;
                it->setText(cb->currentText());
                m_isUpdatingTable = false;
            }
            cb->blockSignals(false);
        }
    }
}

void ExperimentPage::syncStandardChoices(const QStringList &standardNames) {
    if (!m_resultTable || standardNames.isEmpty()) return;
    for (int r = 0; r < m_resultTable->rowCount(); ++r) {
        if (rowTestType(r) != "标样测试") continue;
        if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(r, ColSampleName))) {
            const QString current = cb->currentText().trimmed();
            cb->blockSignals(true);
            cb->clear();
            cb->addItems(standardNames);
            int idx = cb->findText(current);
            if (idx < 0 && !current.isEmpty()) {
                cb->addItem(current);
                idx = cb->findText(current);
            }
            cb->setCurrentIndex(idx >= 0 ? idx : 0);
            if (auto *it = m_resultTable->item(r, ColSampleName)) {
                m_isUpdatingTable = true;
                it->setText(cb->currentText());
                m_isUpdatingTable = false;
            }
            cb->blockSignals(false);
        }
    }
}

void ExperimentPage::setupUi() {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    // --- 顶部操作栏 ---
    auto *topBar = new QFrame();
    topBar->setObjectName("CardFrame");
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(16, 12, 16, 12);
    topLayout->setSpacing(10);

    m_startStopBtn = new QPushButton("▶ 开始实验");
    m_startStopBtn->setObjectName("PrimaryBtn");

    m_heatCoolBtn = new QPushButton("🌡️ 启动升温");
    m_heatCoolBtn->setObjectName("SecondaryBtn");

    m_initBtn = new QPushButton("🔄 初始化");
    m_initBtn->setObjectName("SecondaryBtn");

    QFrame *btnDivider1 = createDivider();

    m_addSampleBtn = new QPushButton("➕ 增加样品");
    m_addSampleBtn->setObjectName("PrimaryBtn");
    m_addSampleBtn->setToolTip("直接在表格末尾新增一行，默认继承上一个样品的名称与水份");

    m_delSampleBtn = new QPushButton("🗑️ 删除样品");
    m_delSampleBtn->setObjectName("SecondaryBtn");

    QFrame *btnDivider2 = createDivider();

    m_recalcBtn = new QPushButton("🧮 重新计算");
    m_recalcBtn->setObjectName("PrimaryBtn");
    m_recalcBtn->setToolTip("更换方法后，选取样品行按所选方法及当天/最近 Fk、Clt 重新计算结果");

    m_fitStdBtn = new QPushButton("📈 标样拟合");
    m_fitStdBtn->setObjectName("SecondaryBtn");
    m_fitStdBtn->setToolTip("选取已完成滴定的标样行拟合方法曲线，并用计算值替代实测值");

    m_simDemoBtn = new QPushButton("⚡ 模拟波形");
    m_simDemoBtn->setObjectName("SecondaryBtn");

    topLayout->addWidget(m_startStopBtn);
    topLayout->addWidget(m_heatCoolBtn);
    topLayout->addWidget(m_initBtn);
    topLayout->addWidget(btnDivider1);
    topLayout->addWidget(m_addSampleBtn);
    topLayout->addWidget(m_delSampleBtn);
    topLayout->addWidget(btnDivider2);
    topLayout->addWidget(m_recalcBtn);
    topLayout->addWidget(m_fitStdBtn);
    topLayout->addStretch();
    topLayout->addWidget(m_simDemoBtn);
    layout->addWidget(topBar);

    // --- 中部数据表 ---
    auto *tableCard = new QFrame();
    tableCard->setObjectName("CardFrame");
    auto *tableLayout = new QVBoxLayout(tableCard);
    tableLayout->setContentsMargins(12, 12, 12, 12);

    auto *tableHeaderRow = new QHBoxLayout();
    auto *tableTitle = new QLabel("📋 样品检测任务与结果数据表（含空干基 / 干基含量）");
    tableTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    auto *tableHint = new QLabel("提示：点击“增加样品”直接在表格内填写名称、重量、水份（测试项选“标样测试”时可下拉选标样）；按住 Command/Shift 可多选行");
    tableHint->setStyleSheet("font-size: 12px; color: #90A4AE;");
    tableHeaderRow->addWidget(tableTitle);
    tableHeaderRow->addStretch();
    tableHeaderRow->addWidget(tableHint);
    tableLayout->addLayout(tableHeaderRow);

    m_resultTable = new QTableWidget(0, ColCount);
    const QStringList headers = {
        "序号", "测试项", "方法", "状态", "集液杯", "样品名称", "重量 (mg)", "水份 (%)",
        "F空干基 / 氟斜率", "F干基 (mg/kg)",
        "Cl空干基 / 终点电压", "Cl干基 (mg/kg)",
        "Fk电压1 (mV)", "Fk电压2 (mV)", "Fk电压3 (mV)", "Fk电压4 (mV)", "Fk电压5 (mV)",
        "F电压1 (mV)", "F电压2 (mV)", "AgNO₃消耗量 (mL)", "Cl电压 (mV)",
        "测试时间", "操作员", "备注"
    };
    m_resultTable->setHorizontalHeaderLabels(headers);

    QHeaderView *hHeader = m_resultTable->horizontalHeader();
    hHeader->setSectionResizeMode(QHeaderView::Interactive);
    hHeader->setStretchLastSection(false);
    hHeader->setContextMenuPolicy(Qt::CustomContextMenu);

    m_resultTable->setColumnWidth(ColId, 56);
    m_resultTable->setColumnWidth(ColTestType, 102);
    m_resultTable->setColumnWidth(ColMethod, 155);
    m_resultTable->setColumnWidth(ColStatus, 100);
    m_resultTable->setColumnWidth(ColCupChannel, 76);
    m_resultTable->setColumnWidth(ColSampleName, 175);
    m_resultTable->setColumnWidth(ColWeight, 92);
    m_resultTable->setColumnWidth(ColWater, 84);
    m_resultTable->setColumnWidth(ColFAirDried, 136);
    m_resultTable->setColumnWidth(ColFDry, 116);
    m_resultTable->setColumnWidth(ColClAirDried, 140);
    m_resultTable->setColumnWidth(ColClDry, 116);
    m_resultTable->setColumnWidth(ColFkV1, 96);
    m_resultTable->setColumnWidth(ColFkV2, 96);
    m_resultTable->setColumnWidth(ColFkV3, 96);
    m_resultTable->setColumnWidth(ColFkV4, 96);
    m_resultTable->setColumnWidth(ColFkV5, 96);
    m_resultTable->setColumnWidth(ColSampleFE1, 96);
    m_resultTable->setColumnWidth(ColSampleFE2, 96);
    m_resultTable->setColumnWidth(ColClAgno3Vol, 122);
    m_resultTable->setColumnWidth(ColClEndpointMv, 96);
    m_resultTable->setColumnWidth(ColTestTime, 156);
    m_resultTable->setColumnWidth(ColOperator, 82);
    m_resultTable->setColumnWidth(ColRemark, 150);

    m_resultTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_resultTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_resultTable->verticalHeader()->setVisible(false);
    m_resultTable->verticalHeader()->setDefaultSectionSize(38);
    m_resultTable->setAlternatingRowColors(true);
    m_resultTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_resultTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_resultTable->setEditTriggers(QAbstractItemView::DoubleClicked |
                                   QAbstractItemView::SelectedClicked |
                                   QAbstractItemView::EditKeyPressed |
                                   QAbstractItemView::AnyKeyPressed);
    m_resultTable->setContextMenuPolicy(Qt::CustomContextMenu);

    loadRecordsFromDatabase();

    tableLayout->addWidget(m_resultTable);
    layout->addWidget(tableCard, 3);

    // --- 下部并排双曲线区 + 右侧设备状态参数区 ---
    auto *chartsRow = new QHBoxLayout();
    chartsRow->setSpacing(14);

    auto *fCard = new QFrame();
    fCard->setObjectName("CardFrame");
    fCard->setMinimumHeight(230);
    fCard->setMaximumHeight(290);
    auto *fLayout = new QVBoxLayout(fCard);
    fLayout->setContentsMargins(8, 8, 8, 8);
    m_fChartView = new QChartView();
    m_fChartView->setRenderHint(QPainter::Antialiasing);
    fLayout->addWidget(m_fChartView);

    auto *clCard = new QFrame();
    clCard->setObjectName("CardFrame");
    clCard->setMinimumHeight(230);
    clCard->setMaximumHeight(290);
    auto *clLayout = new QVBoxLayout(clCard);
    clLayout->setContentsMargins(8, 8, 8, 8);
    m_clChartView = new QChartView();
    m_clChartView->setRenderHint(QPainter::Antialiasing);
    clLayout->addWidget(m_clChartView);

    auto *statusPanelCard = new QFrame();
    statusPanelCard->setObjectName("CardFrame");
    statusPanelCard->setFixedWidth(260);
    statusPanelCard->setMinimumHeight(230);
    statusPanelCard->setMaximumHeight(320);
    auto *spLayout = new QVBoxLayout(statusPanelCard);
    spLayout->setContentsMargins(12, 10, 12, 10);
    spLayout->setSpacing(6);

    auto *spTitle = new QLabel("📊 设备运行状态");
    spTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    spLayout->addWidget(spTitle);

    m_furnaceTempLabel   = createStatusItem("🔥 炉膛温度:", "25.0 ℃ (待机)");
    m_o2FlowLabel        = createStatusItem("💨 氧气流量:", "0.0 mL/min");
    m_carrierFlowLabel   = createStatusItem("🌬️ 载气流量:", "0.0 mL/min");
    m_pumpPosLabel       = createStatusItem("💉 硝酸银注射泵:", "0.000 mL (0 步)");
    m_stirrerSpeedLabel  = createStatusItem("🌀 搅拌转速:", "0 rpm");
    m_electrodeLiveLabel = createStatusItem("⚡ 电极电位:", "F 0.0 / Cl 0.0 mV");
    m_workflowStepLabel  = createStatusItem("🔄 滴定流程:", "待机");

    m_furnaceTempLabel->setToolTip("Modbus 保持寄存器 115–116 (炉温 ℃) & 117 (占空比 %)");
    m_pumpPosLabel->setToolTip("Modbus 保持寄存器 108 (AgNO3注射泵当前步数)");
    m_stirrerSpeedLabel->setToolTip("Modbus 保持寄存器 107 (搅拌电机转速 rpm)");
    m_electrodeLiveLabel->setToolTip("Modbus 保持寄存器 101–102 (F电极 mV) & 103–104 (Cl电极 mV)");

    auto addStatusBox = [spLayout](QLabel *lbl) {
        auto *box = new QFrame();
        box->setObjectName("StatusMetricBox");
        auto *boxLayout = new QHBoxLayout(box);
        boxLayout->setContentsMargins(8, 5, 8, 5);
        boxLayout->addWidget(lbl);
        spLayout->addWidget(box);
    };

    addStatusBox(m_furnaceTempLabel);
    addStatusBox(m_o2FlowLabel);
    addStatusBox(m_carrierFlowLabel);
    addStatusBox(m_pumpPosLabel);
    addStatusBox(m_stirrerSpeedLabel);
    addStatusBox(m_electrodeLiveLabel);
    addStatusBox(m_workflowStepLabel);
    spLayout->addStretch();

    chartsRow->addWidget(fCard, 1);
    chartsRow->addWidget(clCard, 1);
    chartsRow->addWidget(statusPanelCard);
    layout->addLayout(chartsRow, 2);
}

void ExperimentPage::setupCharts() {
    m_fChart = new QChart();
    m_fChart->setTitle("氟 (F) 测量曲线：时间 - 电压");
    m_fChart->setTitleFont(QFont("PingFang SC", 13, QFont::Bold));
    m_fChart->setMargins(QMargins(5, 5, 5, 5));

    m_fVoltageSeries = new QLineSeries();
    m_fVoltageSeries->setName("电极电压 (mV)");
    m_fVoltageSeries->setPen(QPen(QColor("#FF6D00"), 2.5));

    m_fCalibScatterSeries = new QScatterSeries();
    m_fCalibScatterSeries->setName("实测标样点 (lgC, E)");
    m_fCalibScatterSeries->setMarkerSize(10.0);
    m_fCalibScatterSeries->setColor(QColor("#FF6D00"));
    m_fCalibScatterSeries->setBorderColor(QColor("#E65100"));
    m_fCalibScatterSeries->setVisible(false);

    m_fCalibFitSeries = new QLineSeries();
    m_fCalibFitSeries->setName("线性拟合曲线");
    m_fCalibFitSeries->setPen(QPen(QColor("#00897B"), 2.5));
    m_fCalibFitSeries->setVisible(false);

    m_fChart->addSeries(m_fVoltageSeries);
    m_fChart->addSeries(m_fCalibScatterSeries);
    m_fChart->addSeries(m_fCalibFitSeries);

    m_fAxisX = new QValueAxis();
    m_fAxisX->setTitleText("时间 (s)");
    m_fAxisX->setRange(0, 100);

    m_fAxisY = new QValueAxis();
    m_fAxisY->setTitleText("电压 (mV)");
    m_fAxisY->setRange(-300, 100);

    m_fChart->addAxis(m_fAxisX, Qt::AlignBottom);
    m_fChart->addAxis(m_fAxisY, Qt::AlignLeft);

    m_fVoltageSeries->attachAxis(m_fAxisX);
    m_fVoltageSeries->attachAxis(m_fAxisY);
    m_fCalibScatterSeries->attachAxis(m_fAxisX);
    m_fCalibScatterSeries->attachAxis(m_fAxisY);
    m_fCalibFitSeries->attachAxis(m_fAxisX);
    m_fCalibFitSeries->attachAxis(m_fAxisY);
    m_fChartView->setChart(m_fChart);

    auto *clChart = new QChart();
    clChart->setTitle("氯 (Cl) 滴定曲线：AgNO₃体积 - 电压 & 一阶微商");
    clChart->setTitleFont(QFont("PingFang SC", 13, QFont::Bold));
    clChart->setMargins(QMargins(5, 5, 5, 5));

    m_clVoltageSeries = new QLineSeries();
    m_clVoltageSeries->setName("滴定电压 E (mV)");
    m_clVoltageSeries->setPen(QPen(QColor("#FF6D00"), 2.5));

    m_clDerivativeSeries = new QLineSeries();
    m_clDerivativeSeries->setName("一阶微商 dE/dV");
    m_clDerivativeSeries->setPen(QPen(QColor("#00897B"), 2.0, Qt::DashLine));

    clChart->addSeries(m_clVoltageSeries);
    clChart->addSeries(m_clDerivativeSeries);

    m_clAxisX = new QValueAxis();
    m_clAxisX->setTitleText("硝酸银消耗体积 V (mL)");
    m_clAxisX->setRange(0, 5.0);

    m_clAxisYVoltage = new QValueAxis();
    m_clAxisYVoltage->setTitleText("电压 E (mV)");
    m_clAxisYVoltage->setRange(50, 450);
    m_clAxisYVoltage->setLabelsColor(QColor("#FF6D00"));

    m_clAxisYDeriv = new QValueAxis();
    m_clAxisYDeriv->setTitleText("一阶微商 dE/dV");
    m_clAxisYDeriv->setRange(0, 300);
    m_clAxisYDeriv->setLabelsColor(QColor("#00897B"));

    clChart->addAxis(m_clAxisX, Qt::AlignBottom);
    clChart->addAxis(m_clAxisYVoltage, Qt::AlignLeft);
    clChart->addAxis(m_clAxisYDeriv, Qt::AlignRight);

    m_clVoltageSeries->attachAxis(m_clAxisX);
    m_clVoltageSeries->attachAxis(m_clAxisYVoltage);
    m_clDerivativeSeries->attachAxis(m_clAxisX);
    m_clDerivativeSeries->attachAxis(m_clAxisYDeriv);
    m_clChartView->setChart(clChart);
}

void ExperimentPage::setupConnections() {
    connect(m_startStopBtn, &QPushButton::clicked, this, [this]() {
        if (m_isRunning) {
            m_isRunning = false;
            m_workflowTargetRow = -1;
            m_titrationWorkflow->stopTask();
            m_startStopBtn->setText("▶ 开始实验");
            m_startStopBtn->setObjectName("PrimaryBtn");
            m_startStopBtn->style()->unpolish(m_startStopBtn);
            m_startStopBtn->style()->polish(m_startStopBtn);
            return;
        }

        const int targetRow = findNextPendingRow();
        if (targetRow < 0) {
            QMessageBox::information(this, "提示", "当前没有待测试的样品或标定任务，请先“增加样品”！");
            return;
        }

        m_isRunning = true;
        m_workflowTargetRow = targetRow;
        m_resultTable->selectRow(targetRow);
        setRowStatus(targetRow, "滴定中");

        m_startStopBtn->setText("⏹ 停止实验");
        m_startStopBtn->setObjectName("DangerBtn");
        m_startStopBtn->style()->unpolish(m_startStopBtn);
        m_startStopBtn->style()->polish(m_startStopBtn);

        // 清空并准备曲线视图
        m_fVoltageSeries->clear();
        switchFChartToMeasurementMode();
        m_clVoltageSeries->clear();
        m_clDerivativeSeries->clear();

        const QString testType = rowTestType(targetRow);
        TitrationTaskType taskType = TitrationTaskType::SampleTitration;
        if (testType == "Fk+Clt") taskType = TitrationTaskType::FkAndClt;
        else if (testType == "仅Fk") taskType = TitrationTaskType::FkOnly;
        else if (testType == "仅Clt") taskType = TitrationTaskType::CltOnly;

        bool okW = false;
        auto *weightItem = m_resultTable->item(targetRow, ColWeight);
        double weightMg = weightItem ? weightItem->text().toDouble(&okW) : 0.0;
        if (!okW || weightMg <= 0.0) weightMg = 500.0;

        const TitrationConfig cfg = m_paramsPage ? m_paramsPage->titrationConfig() : TitrationConfig();
        const FkCltRecord fkClt = latestFkCltRecord(QDate::currentDate());

        int cupCh = 1;
        if (taskType == TitrationTaskType::SampleTitration) {
            const QString cupStr = rowCupChannel(targetRow);
            if (cupStr == "2号") {
                cupCh = 2;
            } else if (cupStr == "1号") {
                cupCh = 1;
            } else {
                cupCh = m_nextCupChannel;
                m_nextCupChannel = (m_nextCupChannel == 1) ? 2 : 1; // 1号/2号集液杯双通道交替
                setRowCupChannel(targetRow, QString("%1号").arg(cupCh));
            }
        }

        m_titrationWorkflow->startTask(taskType, cfg, weightMg,
                                       fkClt.fkSlopeMv, fkClt.cltEndpointMv, cupCh);
    });

    // 滴定流程状态机信号绑定
    connect(m_titrationWorkflow, &TitrationWorkflow::stepChanged, this,
            [this](const QString &stepCode, const QString &desc, int cupChannel) {
        if (m_workflowStepLabel) {
            m_workflowStepLabel->setText(
                QString("🔄 流程 [%1]: <b>%2 (%3号杯)</b>").arg(stepCode, desc).arg(cupChannel));
        }
    });

    connect(m_titrationWorkflow, &TitrationWorkflow::fluorinePointRecorded, this,
            [this](double timeSec, double voltageMv) {
        if (m_fVoltageSeries->count() >= kMaxExperimentCurvePoints) {
            m_fVoltageSeries->remove(0);
        }
        m_fVoltageSeries->append(timeSec, voltageMv);
        updateFChartAxes();
    });

    connect(m_titrationWorkflow, &TitrationWorkflow::fluorineNernstFitted, this,
            [this](double, const QList<QPointF> &lgCPoints) {
        switchFChartToCalibrationMode(lgCPoints);
    });

    connect(m_titrationWorkflow, &TitrationWorkflow::chlorinePointRecorded, this,
            [this](double volumeMl, double voltageMv, double deriv) {
        if (m_clVoltageSeries->count() >= kMaxExperimentCurvePoints) {
            m_clVoltageSeries->remove(0);
        }
        if (m_clDerivativeSeries->count() >= kMaxExperimentCurvePoints) {
            m_clDerivativeSeries->remove(0);
        }
        m_clVoltageSeries->append(volumeMl, voltageMv);
        m_clDerivativeSeries->append(volumeMl, deriv);
        updateClChartAxes();
        m_pumpPosLabel->setText(QString("💉 硝酸银注射泵: <b>%1 mL</b>").arg(volumeMl, 0, 'f', 3));
    });

    connect(m_titrationWorkflow, &TitrationWorkflow::workflowFinished, this,
            [this](bool, double fAirRaw, double clAirRaw, double fkSlopeMv, double cltEndpointMv, const QString &) {
        m_isRunning = false;
        m_startStopBtn->setText("▶ 开始实验");
        m_startStopBtn->setObjectName("PrimaryBtn");
        m_startStopBtn->style()->unpolish(m_startStopBtn);
        m_startStopBtn->style()->polish(m_startStopBtn);

        if (m_workflowStepLabel) {
            m_workflowStepLabel->setText("🔄 滴定流程: <b>已完成 (已清洗复位)</b>");
        }

        const int row = m_workflowTargetRow;
        m_workflowTargetRow = -1;
        if (row < 0 || row >= m_resultTable->rowCount()) return;

        m_isUpdatingTable = true;
        setRowStatus(row, "滴定完成");
        const QString nowStr = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
        m_resultTable->item(row, ColTestTime)->setText(nowStr);

        const QString testType = rowTestType(row);
        if (isCalibTestType(testType)) {
            m_resultTable->item(row, ColFAirDried)->setText(
                testType == "仅Clt" ? "-" : QString("斜率: %1 mV").arg(fkSlopeMv, 0, 'f', 1));
            m_resultTable->item(row, ColFDry)->setText("-");
            m_resultTable->item(row, ColClAirDried)->setText(
                testType == "仅Fk" ? "-" : QString("终点: %1 mV").arg(cltEndpointMv, 0, 'f', 1));
            m_resultTable->item(row, ColClDry)->setText("-");

            if (testType != "仅Clt") {
                const QList<double> fkVs = m_titrationWorkflow->fkVoltagesMv();
                const int fkCols[5] = {ColFkV1, ColFkV2, ColFkV3, ColFkV4, ColFkV5};
                for (int i = 0; i < 5; ++i) {
                    m_resultTable->item(row, fkCols[i])->setText(
                        i < fkVs.size() ? QString::number(fkVs[i], 'f', 1) : "-");
                }
            }
            if (testType != "仅Fk") {
                m_resultTable->item(row, ColClAgno3Vol)->setText(
                    QString::number(m_titrationWorkflow->clAgno3VolMl(), 'f', 3));
                m_resultTable->item(row, ColClEndpointMv)->setText(
                    QString::number(cltEndpointMv, 'f', 1));
            }
            m_isUpdatingTable = false;
            emit fkCltChanged(latestFkCltRecord());
        } else {
            bool okM = false;
            double moisture = m_resultTable->item(row, ColWater)->text().toDouble(&okM);
            if (!okM || moisture >= 99.9) moisture = 0.0;

            m_resultTable->item(row, ColFAirDried)->setData(Qt::UserRole, fAirRaw);
            m_resultTable->item(row, ColClAirDried)->setData(Qt::UserRole, clAirRaw);

            double fAirDisp = fAirRaw;
            double fDryDisp = fAirRaw * 100.0 / (100.0 - moisture);
            double clAirDisp = clAirRaw;
            double clDryDisp = clAirRaw * 100.0 / (100.0 - moisture);

            // 若关联了分析方法，则应用该方法的一次校准系数与截距
            if (m_standardsPage) {
                const AnalysisMethodParams mp = m_standardsPage->methodParams(rowMethodName(row));
                if (mp.valid) {
                    fDryDisp = mp.fSlope * fDryDisp + mp.fIntercept;
                    fAirDisp = fDryDisp * (100.0 - moisture) / 100.0;
                    const double clDryPct = mp.clSlope * (clDryDisp / 10000.0) + mp.clIntercept;
                    clDryDisp = clDryPct * 10000.0;
                    clAirDisp = clDryDisp * (100.0 - moisture) / 100.0;
                }
            }

            setRowCupChannel(row, QString("%1号").arg(m_titrationWorkflow->currentCupChannel()));
            m_resultTable->item(row, ColFAirDried)->setText(QString::number(fAirDisp, 'f', 1));
            m_resultTable->item(row, ColFDry)->setText(QString::number(fDryDisp, 'f', 1));
            m_resultTable->item(row, ColClAirDried)->setText(QString::number(clAirDisp, 'f', 1));
            m_resultTable->item(row, ColClDry)->setText(QString::number(clDryDisp, 'f', 1));
            m_resultTable->item(row, ColSampleFE1)->setText(
                QString::number(m_titrationWorkflow->sampleFE1Mv(), 'f', 1));
            m_resultTable->item(row, ColSampleFE2)->setText(
                QString::number(m_titrationWorkflow->sampleFE2Mv(), 'f', 1));
            m_resultTable->item(row, ColClAgno3Vol)->setText(
                QString::number(m_titrationWorkflow->clAgno3VolMl(), 'f', 3));
            m_resultTable->item(row, ColClEndpointMv)->setText(
                QString::number(m_titrationWorkflow->clEndpointMv(), 'f', 1));
            m_isUpdatingTable = false;
        }
        syncRowToDatabase(row);
        if (testType != "仅Fk") {
            const int dbId = m_resultTable->item(row, ColId)->data(Qt::UserRole).toInt();
            if (dbId > 0) {
                const QList<QPointF> &clPts = m_titrationWorkflow->clCurvePoints();
                const QList<double> &clDerivs = m_titrationWorkflow->clCurveDerivs();
                QList<ClTitrationPoint> dbPts;
                dbPts.reserve(clPts.size());
                for (int i = 0; i < clPts.size(); ++i) {
                    const double d = (i < clDerivs.size()) ? clDerivs[i] : 0.0;
                    dbPts.append({i + 1, clPts[i].x(), clPts[i].y(), d});
                }
                DatabaseManager::instance().saveClTitrationPoints(dbId, dbPts);
            }
        }
    });

    connect(m_titrationWorkflow, &TitrationWorkflow::workflowAborted, this, [this](const QString &reason) {
        m_isRunning = false;
        m_workflowTargetRow = -1;
        m_startStopBtn->setText("▶ 开始实验");
        m_startStopBtn->setObjectName("PrimaryBtn");
        m_startStopBtn->style()->unpolish(m_startStopBtn);
        m_startStopBtn->style()->polish(m_startStopBtn);
        if (m_workflowStepLabel) {
            m_workflowStepLabel->setText(QString("🔄 滴定流程: <b>已中止 (%1)</b>").arg(reason));
        }
    });

    connect(m_heatCoolBtn, &QPushButton::clicked, this, [this]() {
        m_isHeating = !m_isHeating;
        if (m_client && m_client->isConnected()) {
            // 寄存器 232：0 停止升温，1 开始升温
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::HeatingEnable, m_isHeating ? 1 : 0);
        }
        if (m_isHeating) {
            m_heatCoolBtn->setText("❄️ 降温");
            m_furnaceTempLabel->setText("🔥 炉膛温度: 升温中 -> 1050.0 ℃");
            m_furnaceTempLabel->setStyleSheet("color: #FF6D00; font-weight: bold;");
        } else {
            m_heatCoolBtn->setText("🌡️ 升温");
            m_furnaceTempLabel->setText("🔥 炉膛温度: 降温中 (当前 620.0 ℃)");
            m_furnaceTempLabel->setStyleSheet("color: #2C3E50; font-weight: bold;");
        }
    });

    connect(m_initBtn, &QPushButton::clicked, this, [this]() {
        m_simTimer->stop();
        m_activeTestRow = -1;
        m_simDemoBtn->setText("⚡ 模拟波形");
        m_simTick = 0;
        m_simClPoints.clear();
        if (m_isRunning) {
            m_isRunning = false;
            m_workflowTargetRow = -1;
            m_titrationWorkflow->stopTask();
            m_startStopBtn->setText("▶ 开始实验");
            m_startStopBtn->setObjectName("PrimaryBtn");
            m_startStopBtn->style()->unpolish(m_startStopBtn);
            m_startStopBtn->style()->polish(m_startStopBtn);
        }
        m_fVoltageSeries->clear();
        switchFChartToMeasurementMode();
        m_clVoltageSeries->clear();
        m_clDerivativeSeries->clear();
        m_furnaceTempLabel->setText("🔥 炉膛温度: 25.0 ℃ (已就绪)");
        m_o2FlowLabel->setText("💨 氧气流量: 120.0 mL/min");
        m_carrierFlowLabel->setText("🌬️ 载气流量: 200.0 mL/min");
        m_pumpPosLabel->setText("💉 硝酸银注射泵位置: 0.000 mL (已回零)");
    });

    connect(m_addSampleBtn, &QPushButton::clicked, this, &ExperimentPage::onAddSampleClicked);
    connect(m_delSampleBtn, &QPushButton::clicked, this, &ExperimentPage::onDeleteSampleClicked);
    connect(m_recalcBtn, &QPushButton::clicked, this, &ExperimentPage::onRecalculateClicked);
    connect(m_fitStdBtn, &QPushButton::clicked, this, &ExperimentPage::onFitStandardsClicked);
    connect(m_resultTable, &QTableWidget::customContextMenuRequested, this, &ExperimentPage::onTableContextMenu);
    connect(m_resultTable->horizontalHeader(), &QHeaderView::customContextMenuRequested,
            this, &ExperimentPage::onHeaderContextMenu);

    // 表格单元格内联编辑同步数据库（样品名称、重量、水份、操作员、备注）
    connect(m_resultTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_isLoadingFromDb || m_isUpdatingTable || !item) return;
        const int row = item->row();
        const int col = item->column();
        if (row < 0 || row >= m_resultTable->rowCount()) return;

        const QString testType = rowTestType(row);
        m_isUpdatingTable = true;

        if (col == ColWeight && isSampleOrStandardTestType(testType)) {
            bool ok = false;
            const double val = item->text().trimmed().toDouble(&ok);
            if (ok && val > 0.0) {
                item->setText(QString::number(val, 'f', 2));
            } else if (item->text().trimmed().isEmpty()) {
                item->setText("500.00");
            }
        } else if (col == ColWater && isSampleOrStandardTestType(testType)) {
            bool ok = false;
            const double moisture = item->text().trimmed().toDouble(&ok);
            if (ok && moisture >= 0.0 && moisture < 99.9) {
                item->setText(QString::number(moisture, 'f', 2));
                // 若已完成测试，修改水份后即时联动更新干基显示值
                if (auto *fAirIt = m_resultTable->item(row, ColFAirDried)) {
                    bool okF = false;
                    const double fAir = fAirIt->text().toDouble(&okF);
                    if (okF && m_resultTable->item(row, ColFDry)) {
                        m_resultTable->item(row, ColFDry)->setText(formatDryBasis(fAir, moisture));
                    }
                }
                if (auto *clAirIt = m_resultTable->item(row, ColClAirDried)) {
                    bool okCl = false;
                    const double clAir = clAirIt->text().toDouble(&okCl);
                    if (okCl && m_resultTable->item(row, ColClDry)) {
                        m_resultTable->item(row, ColClDry)->setText(formatDryBasis(clAir, moisture));
                    }
                }
            } else if (item->text().trimmed().isEmpty()) {
                item->setText("0.00");
            }
        } else if (col == ColSampleName || col == ColOperator || col == ColRemark) {
            item->setText(item->text().trimmed());
        }

        m_isUpdatingTable = false;
        syncRowToDatabase(row);
    });

    connect(m_resultTable, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (m_simTimer->isActive()) return;
        if (row < 0 || row >= m_resultTable->rowCount()) return;
        auto *statusItem = m_resultTable->item(row, ColStatus);
        if (!statusItem) return;
        const QString testType = rowTestType(row);
        const QString status = statusItem->data(Qt::UserRole).toString();
        if (testType == "Fk+Clt" && status == "滴定完成") {
            switchFChartToCalibrationMode(defaultCalibrationPoints(58.6));
        }
    });

    m_simTimer = new QTimer(this);
    connect(m_simTimer, &QTimer::timeout, this, &ExperimentPage::onSimulateStep);
    connect(m_simDemoBtn, &QPushButton::clicked, this, [this]() {
        if (m_simTimer->isActive()) {
            m_simTimer->stop();
            m_simDemoBtn->setText("⚡ 模拟波形");
        } else {
            m_activeTestRow = findNextPendingRow();
            if (m_activeTestRow < 0) {
                onAddSampleClicked();
                m_activeTestRow = m_resultTable->rowCount() - 1;
            }
            m_resultTable->selectRow(m_activeTestRow);

            m_simTick = 0;
            m_simClPoints.clear();
            m_fVoltageSeries->clear();
            switchFChartToMeasurementMode();
            m_clVoltageSeries->clear();
            m_clDerivativeSeries->clear();
            m_o2FlowLabel->setText("💨 氧气流量: 150.0 mL/min");
            m_carrierFlowLabel->setText("🌬️ 载气流量: 250.0 mL/min");
            m_simTimer->start(100);
            m_simDemoBtn->setText("⏸ 停止模拟");
        }
    });
}

void ExperimentPage::updateTelemetry(int sampleTick, const ModbusTelemetry &telemetry,
                                     double syringeTotalVolMl, int syringeTotalSteps) {
    Q_UNUSED(sampleTick);
    if (m_titrationWorkflow) {
        m_titrationWorkflow->onTelemetryUpdated(telemetry);
    }
    if (m_electrodeLiveLabel) {
        m_electrodeLiveLabel->setText(QString("⚡ 电极电位: <b>F %1 / Cl %2 mV</b>")
                                          .arg(telemetry.fVoltageMv, 0, 'f', 1)
                                          .arg(telemetry.clVoltageMv, 0, 'f', 1));
    }
    if (m_stirrerSpeedLabel) {
        m_stirrerSpeedLabel->setText(QString("🌀 搅拌转速: <b>%1 rpm</b>").arg(telemetry.stirrerRpm));
    }

    const double totalSteps = (syringeTotalSteps > 0) ? syringeTotalSteps : 24000.0;
    const double pumpVol = (telemetry.syringeSteps / totalSteps) * syringeTotalVolMl;
    if (m_pumpPosLabel) {
        m_pumpPosLabel->setText(QString("💉 硝酸银注射泵: <b>%1 mL (%2 步)</b>")
                                    .arg(pumpVol, 0, 'f', 3)
                                    .arg(telemetry.syringeSteps));
    }
    if (m_furnaceTempLabel) {
        m_furnaceTempLabel->setText(QString("🔥 炉膛温度: <b>%1 ℃ (占空比 %2%)</b>")
                                        .arg(telemetry.furnaceTempC, 0, 'f', 1)
                                        .arg(telemetry.heatDutyPct));
    }
    if (m_o2FlowLabel) {
        m_o2FlowLabel->setText(QString("💨 氧气流量: <b>%1 mL/min (%2 kPa)</b>")
                                   .arg(telemetry.o2FlowMlMin, 0, 'f', 1)
                                   .arg(telemetry.o2PressureKpa, 0, 'f', 1));
    }
    if (m_carrierFlowLabel) {
        m_carrierFlowLabel->setText(QString("🌬️ 载气流量: <b>%1 mL/min</b>")
                                        .arg(telemetry.carrierFlowMlMin, 0, 'f', 1));
    }
}

QLabel* ExperimentPage::createStatusItem(const QString &title, const QString &initVal) {
    auto *lbl = new QLabel(QString("%1 <b>%2</b>").arg(title, initVal));
    lbl->setWordWrap(true);
    lbl->setStyleSheet("font-size: 13px; color: #37474F;");
    return lbl;
}

QFrame* ExperimentPage::createDivider() {
    auto *line = new QFrame();
    line->setFrameShape(QFrame::VLine);
    line->setStyleSheet("color: #E0E6ED;");
    return line;
}

QWidget* ExperimentPage::createStatusBadge(const QString &status) {
    auto *container = new QWidget();
    container->setStyleSheet("background: transparent;");
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->setAlignment(Qt::AlignCenter);

    auto *badge = new QLabel(status);
    badge->setAlignment(Qt::AlignCenter);

    QString badgeStyle;
    if (status == "分解中") {
        badgeStyle = "background-color: #FFF3E0; color: #E65100; border: 1px solid #FFB74D;";
    } else if (status == "滴定中") {
        badgeStyle = "background-color: #E3F2FD; color: #1565C0; border: 1px solid #64B5F6;";
    } else if (status == "滴定完成") {
        badgeStyle = "background-color: #E8F5E9; color: #2E7D32; border: 1px solid #81C784;";
    } else {
        badgeStyle = "background-color: #ECEFF1; color: #546E7A; border: 1px solid #CFD8DC;";
    }

    badge->setStyleSheet(badgeStyle + " border-radius: 10px; padding: 2px 10px; font-size: 12px; font-weight: bold;");
    layout->addWidget(badge);
    return container;
}

void ExperimentPage::setRowStatus(int row, const QString &status) {
    if (row < 0 || row >= m_resultTable->rowCount()) return;
    QTableWidgetItem *statusItem = m_resultTable->item(row, ColStatus);
    if (!statusItem) return;

    const QString testType = rowTestType(row);
    QString effectiveStatus = status.trimmed();
    if (isCalibTestType(testType) && effectiveStatus == "分解中") {
        effectiveStatus = "滴定中";
    }

    const bool prevUpdating = m_isUpdatingTable;
    m_isUpdatingTable = true;
    statusItem->setData(Qt::UserRole, effectiveStatus);
    statusItem->setText("");
    m_isUpdatingTable = prevUpdating;

    if (effectiveStatus.isEmpty()) {
        m_resultTable->setCellWidget(row, ColStatus, nullptr);
    } else {
        m_resultTable->setCellWidget(row, ColStatus, createStatusBadge(effectiveStatus));
    }

    if (!m_isLoadingFromDb) {
        if (auto *idItem = m_resultTable->item(row, ColId)) {
            const int dbId = idItem->data(Qt::UserRole).toInt();
            if (dbId > 0) {
                DatabaseManager::instance().updateExperimentStatus(dbId, effectiveStatus);
            }
        }
    }
}

int ExperimentPage::findNextPendingRow() const {
    const int currentRow = m_resultTable->currentRow();
    if (currentRow >= 0 && currentRow < m_resultTable->rowCount()) {
        QTableWidgetItem *st = m_resultTable->item(currentRow, ColStatus);
        if (st && st->data(Qt::UserRole).toString().isEmpty()) {
            return currentRow;
        }
    }
    for (int i = 0; i < m_resultTable->rowCount(); ++i) {
        QTableWidgetItem *st = m_resultTable->item(i, ColStatus);
        if (st && st->data(Qt::UserRole).toString().isEmpty()) {
            return i;
        }
    }
    return -1;
}

void ExperimentPage::loadRecordsFromDatabase() {
    m_isLoadingFromDb = true;
    m_resultTable->setRowCount(0);

    auto &db = DatabaseManager::instance();
    if (db.isOpen()) {
        const QList<ExperimentRecord> records = db.loadExperimentRecords();
        for (const ExperimentRecord &rec : records) {
            appendTableRow(rec);
        }
    } else {
        ExperimentRecord fallback;
        fallback.seqNo = 1;
        fallback.testType = "Fk+Clt";
        fallback.methodName = "-";
        fallback.status = "滴定完成";
        fallback.sampleName = "NaF + 5mL NaCl标液";
        fallback.weightStr = "-";
        fallback.waterStr = "-";
        fallback.fAirVal = "斜率: 58.6 mV";
        fallback.fDryVal = "-";
        fallback.clAirVal = "终点: 245.2 mV";
        fallback.clDryVal = "-";
        fallback.testTime = "2026-11-26 09:15:00";
        fallback.operatorName = "张工";
        appendTableRow(fallback);
    }
    m_isLoadingFromDb = false;
}

void ExperimentPage::syncRowToDatabase(int row) const {
    if (m_isLoadingFromDb || row < 0 || row >= m_resultTable->rowCount()) return;
    auto *idItem = m_resultTable->item(row, ColId);
    if (!idItem) return;
    const int dbId = idItem->data(Qt::UserRole).toInt();
    if (dbId <= 0) return;

    ExperimentRecord rec;
    rec.id = dbId;
    rec.seqNo = idItem->text().toInt();
    rec.testType = rowTestType(row);
    rec.methodName = rowMethodName(row);
    rec.status = m_resultTable->item(row, ColStatus)->data(Qt::UserRole).toString();
    rec.cupChannel = rowCupChannel(row);
    rec.sampleName = rowSampleName(row);
    rec.weightStr = m_resultTable->item(row, ColWeight)->text();
    rec.waterStr = m_resultTable->item(row, ColWater)->text();
    rec.fAirVal = m_resultTable->item(row, ColFAirDried)->text();
    rec.fDryVal = m_resultTable->item(row, ColFDry)->text();
    rec.clAirVal = m_resultTable->item(row, ColClAirDried)->text();
    rec.clDryVal = m_resultTable->item(row, ColClDry)->text();
    rec.fkV1 = m_resultTable->item(row, ColFkV1)->text();
    rec.fkV2 = m_resultTable->item(row, ColFkV2)->text();
    rec.fkV3 = m_resultTable->item(row, ColFkV3)->text();
    rec.fkV4 = m_resultTable->item(row, ColFkV4)->text();
    rec.fkV5 = m_resultTable->item(row, ColFkV5)->text();
    rec.sampleFE1 = m_resultTable->item(row, ColSampleFE1)->text();
    rec.sampleFE2 = m_resultTable->item(row, ColSampleFE2)->text();
    rec.clAgno3Vol = m_resultTable->item(row, ColClAgno3Vol)->text();
    rec.clEndpointMv = m_resultTable->item(row, ColClEndpointMv)->text();

    const QVariant fRawVar = m_resultTable->item(row, ColFAirDried)->data(Qt::UserRole);
    if (fRawVar.isValid()) {
        rec.hasFRaw = true;
        rec.fRawAir = fRawVar.toDouble();
    }
    const QVariant clRawVar = m_resultTable->item(row, ColClAirDried)->data(Qt::UserRole);
    if (clRawVar.isValid()) {
        rec.hasClRaw = true;
        rec.clRawAir = clRawVar.toDouble();
    }

    rec.testTime = m_resultTable->item(row, ColTestTime)->text();
    rec.operatorName = m_resultTable->item(row, ColOperator)->text();
    rec.remark = m_resultTable->item(row, ColRemark)->text();
    DatabaseManager::instance().updateExperimentRecord(rec);
}

void ExperimentPage::editRowRemark(int row) {
    if (row < 0 || row >= m_resultTable->rowCount()) return;
    auto *remarkItem = m_resultTable->item(row, ColRemark);
    if (!remarkItem) return;

    bool ok = false;
    const QString newRemark = QInputDialog::getText(
        this,
        "编辑备注",
        QString("样品「%1」备注：").arg(rowSampleName(row)),
        QLineEdit::Normal,
        remarkItem->text(),
        &ok);
    if (!ok) return;

    const QString trimmed = newRemark.trimmed();
    m_isUpdatingTable = true;
    remarkItem->setText(trimmed);
    m_isUpdatingTable = false;
    if (auto *idItem = m_resultTable->item(row, ColId)) {
        const int dbId = idItem->data(Qt::UserRole).toInt();
        if (dbId > 0) {
            DatabaseManager::instance().updateExperimentRemark(dbId, trimmed);
        }
    }
}

int ExperimentPage::findWidgetRow(QWidget *w, int col) const {
    if (!m_resultTable || !w) return -1;
    for (int r = 0; r < m_resultTable->rowCount(); ++r) {
        if (m_resultTable->cellWidget(r, col) == w) {
            return r;
        }
    }
    return -1;
}

void ExperimentPage::applyRowTestTypeWidgets(int row, const QString &testType, bool isInteractiveChange) {
    if (!m_resultTable || row < 0 || row >= m_resultTable->rowCount()) return;

    const bool prevUpdating = m_isUpdatingTable;
    m_isUpdatingTable = true;

    const bool isCalib = isCalibTestType(testType);
    const bool isStdTest = (testType == "标样测试");

    if (auto *typeItem = m_resultTable->item(row, ColTestType)) {
        typeItem->setText(testType);
    }

    auto setItemEditable = [this, row](int col, bool editable) {
        if (auto *it = m_resultTable->item(row, col)) {
            Qt::ItemFlags flags = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
            if (editable) flags |= Qt::ItemIsEditable;
            it->setFlags(flags);
        }
    };

    // 1. 方法列（样品测试/标样测试 使用下拉框，标液校准显示 "-"）
    if (isCalib) {
        m_resultTable->setCellWidget(row, ColMethod, nullptr);
        if (auto *it = m_resultTable->item(row, ColMethod)) {
            it->setText("-");
        }
        setItemEditable(ColMethod, false);
    } else {
        auto *methodCb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColMethod));
        const QString prevMethod = methodCb ? methodCb->currentText()
                                            : (m_resultTable->item(row, ColMethod)
                                                   ? m_resultTable->item(row, ColMethod)->text()
                                                   : QString());
        if (!methodCb) {
            methodCb = new QComboBox();
            methodCb->setStyleSheet("padding: 2px 6px; font-size: 12px;");
            const QStringList methods = currentMethodNames();
            methodCb->addItems(methods);
            const int idx = methodCb->findText(prevMethod);
            methodCb->setCurrentIndex(idx >= 0 ? idx : 0);
            connect(methodCb, &QComboBox::currentTextChanged, this, [this, methodCb](const QString &newMethod) {
                const int r = findWidgetRow(methodCb, ColMethod);
                if (r < 0) return;
                if (auto *it = m_resultTable->item(r, ColMethod)) {
                    const bool prev = m_isUpdatingTable;
                    m_isUpdatingTable = true;
                    it->setText(newMethod);
                    m_isUpdatingTable = prev;
                }
                syncRowToDatabase(r);
            });
            m_resultTable->setCellWidget(row, ColMethod, methodCb);
        }
        if (auto *it = m_resultTable->item(row, ColMethod)) {
            it->setText(methodCb->currentText());
        }
        setItemEditable(ColMethod, false);
    }

    // 2. 集液杯列（样品测试/标样测试 可下拉选 1号/2号，标液校准显示 "-"）
    if (isCalib) {
        m_resultTable->setCellWidget(row, ColCupChannel, nullptr);
        if (auto *it = m_resultTable->item(row, ColCupChannel)) {
            it->setText("-");
        }
        setItemEditable(ColCupChannel, false);
    } else {
        auto *cupCb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColCupChannel));
        QString prevCup = cupCb ? cupCb->currentText()
                                : (m_resultTable->item(row, ColCupChannel)
                                       ? m_resultTable->item(row, ColCupChannel)->text().trimmed()
                                       : QString());
        if (prevCup != "1号" && prevCup != "2号") {
            prevCup = "1号";
        }
        if (!cupCb) {
            cupCb = new QComboBox();
            cupCb->setStyleSheet("padding: 2px 4px; font-size: 12px;");
            cupCb->addItems({"1号", "2号"});
            cupCb->setCurrentIndex(prevCup == "2号" ? 1 : 0);
            connect(cupCb, &QComboBox::currentTextChanged, this, [this, cupCb](const QString &newCup) {
                const int r = findWidgetRow(cupCb, ColCupChannel);
                if (r < 0) return;
                if (auto *it = m_resultTable->item(r, ColCupChannel)) {
                    const bool prev = m_isUpdatingTable;
                    m_isUpdatingTable = true;
                    it->setText(newCup);
                    m_isUpdatingTable = prev;
                }
                syncRowToDatabase(r);
            });
            m_resultTable->setCellWidget(row, ColCupChannel, cupCb);
        }
        if (auto *it = m_resultTable->item(row, ColCupChannel)) {
            it->setText(cupCb->currentText());
        }
        setItemEditable(ColCupChannel, false);
    }

    // 3. 样品名称列：若测试项为“标样测试”，使用下拉框选取氟/氯标样；否则直接在单元格中填写
    if (isStdTest) {
        QString curName = m_resultTable->item(row, ColSampleName)
                              ? m_resultTable->item(row, ColSampleName)->text().trimmed()
                              : QString();
        auto *stdCb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColSampleName));
        if (!stdCb) {
            stdCb = new QComboBox();
            stdCb->setStyleSheet("padding: 2px 6px; font-size: 12px;");
            const QStringList stds = currentStandardNames();
            stdCb->addItems(stds);
            int idx = stdCb->findText(curName);
            if (idx < 0 && !curName.isEmpty() && !isInteractiveChange) {
                stdCb->addItem(curName);
                idx = stdCb->findText(curName);
            }
            stdCb->setCurrentIndex(idx >= 0 ? idx : 0);
            connect(stdCb, &QComboBox::currentTextChanged, this, [this, stdCb](const QString &newStd) {
                const int r = findWidgetRow(stdCb, ColSampleName);
                if (r < 0) return;
                if (auto *it = m_resultTable->item(r, ColSampleName)) {
                    const bool prev = m_isUpdatingTable;
                    m_isUpdatingTable = true;
                    it->setText(newStd);
                    m_isUpdatingTable = prev;
                }
                syncRowToDatabase(r);
            });
            m_resultTable->setCellWidget(row, ColSampleName, stdCb);
        }
        if (auto *it = m_resultTable->item(row, ColSampleName)) {
            it->setText(stdCb->currentText());
        }
        setItemEditable(ColSampleName, false);
    } else {
        QString curName = rowSampleName(row);
        m_resultTable->setCellWidget(row, ColSampleName, nullptr);
        if (isInteractiveChange) {
            if (isCalib) {
                if (testType == "Fk+Clt") curName = "NaF + 5mL NaCl标液";
                else if (testType == "仅Fk") curName = "NaF标准液";
                else if (testType == "仅Clt") curName = "5mL NaCl标准液";
            } else if (curName.isEmpty() || curName.contains("NaCl标") || curName.contains("NaF标")) {
                curName = "待测样品";
            }
        }
        if (auto *it = m_resultTable->item(row, ColSampleName)) {
            it->setText(curName);
        }
        setItemEditable(ColSampleName, true);
    }

    // 4. 重量与水份列（样品测试/标样测试 直接在表格中编辑，标液校准为只读 "-"）
    if (isCalib) {
        if (isInteractiveChange) {
            if (auto *wIt = m_resultTable->item(row, ColWeight)) wIt->setText("-");
            if (auto *mIt = m_resultTable->item(row, ColWater)) mIt->setText("-");
        }
        setItemEditable(ColWeight, false);
        setItemEditable(ColWater, false);
    } else {
        if (auto *wIt = m_resultTable->item(row, ColWeight)) {
            if (wIt->text().trimmed().isEmpty() || wIt->text().trimmed() == "-") {
                wIt->setText("500.00");
            }
        }
        if (auto *mIt = m_resultTable->item(row, ColWater)) {
            if (mIt->text().trimmed().isEmpty() || mIt->text().trimmed() == "-") {
                QString inheritedWater = "0.00";
                for (int r = row - 1; r >= 0; --r) {
                    if (isSampleOrStandardTestType(rowTestType(r))) {
                        const QString wStr = m_resultTable->item(r, ColWater)->text().trimmed();
                        if (!wStr.isEmpty() && wStr != "-") {
                            inheritedWater = wStr;
                            break;
                        }
                    }
                }
                mIt->setText(inheritedWater);
            }
        }
        setItemEditable(ColWeight, true);
        setItemEditable(ColWater, true);
    }

    // 5. 若是用户在表格内切换了尚未测试的行的测试项，同步更新待测占位符
    if (isInteractiveChange) {
        const QString st = m_resultTable->item(row, ColStatus)
                               ? m_resultTable->item(row, ColStatus)->data(Qt::UserRole).toString()
                               : QString();
        if (st.isEmpty()) {
            m_resultTable->item(row, ColFAirDried)->setText(testType == "仅Clt" ? "-" : "待测");
            m_resultTable->item(row, ColFDry)->setText(isCalib ? "-" : "待测");
            m_resultTable->item(row, ColClAirDried)->setText(testType == "仅Fk" ? "-" : "待测");
            m_resultTable->item(row, ColClDry)->setText(isCalib ? "-" : "待测");

            const QString fkPlace = (testType == "Fk+Clt" || testType == "仅Fk") ? "待测" : "-";
            m_resultTable->item(row, ColFkV1)->setText(fkPlace);
            m_resultTable->item(row, ColFkV2)->setText(fkPlace);
            m_resultTable->item(row, ColFkV3)->setText(fkPlace);
            m_resultTable->item(row, ColFkV4)->setText(fkPlace);
            m_resultTable->item(row, ColFkV5)->setText(fkPlace);

            const QString sampleFPlace = isCalib ? "-" : "待测";
            m_resultTable->item(row, ColSampleFE1)->setText(sampleFPlace);
            m_resultTable->item(row, ColSampleFE2)->setText(sampleFPlace);

            const QString clPlace = (testType == "仅Fk") ? "-" : "待测";
            m_resultTable->item(row, ColClAgno3Vol)->setText(clPlace);
            m_resultTable->item(row, ColClEndpointMv)->setText(clPlace);
        }
    }

    m_isUpdatingTable = prevUpdating;
}

void ExperimentPage::appendTableRow(const ExperimentRecord &rec) {
    const bool prevUpdating = m_isUpdatingTable;
    m_isUpdatingTable = true;

    const int row = m_resultTable->rowCount();
    m_resultTable->insertRow(row);
    const QString idStr = QString("%1").arg(rec.seqNo, 3, 10, QChar('0'));

    // 若历史记录为“样品测试”但名称属于已登记标样，自动识别为“标样测试”以启用标样下拉框
    QString effectiveTestType = rec.testType.trimmed();
    if (effectiveTestType.isEmpty()) {
        effectiveTestType = "样品测试";
    } else if (effectiveTestType == "样品测试" &&
               currentStandardNames().contains(rec.sampleName.trimmed())) {
        effectiveTestType = "标样测试";
    }

    const QStringList rowData = {
        idStr, effectiveTestType, rec.methodName, "", rec.cupChannel, rec.sampleName,
        rec.weightStr, rec.waterStr, rec.fAirVal, rec.fDryVal, rec.clAirVal, rec.clDryVal,
        rec.fkV1, rec.fkV2, rec.fkV3, rec.fkV4, rec.fkV5,
        rec.sampleFE1, rec.sampleFE2, rec.clAgno3Vol, rec.clEndpointMv,
        rec.testTime, rec.operatorName, rec.remark
    };
    for (int col = 0; col < rowData.size(); ++col) {
        auto *item = new QTableWidgetItem(rowData[col]);
        item->setTextAlignment(Qt::AlignCenter);

        // 仅允许样品名称、重量、水份、操作员、备注列直接编辑，其余列只读
        Qt::ItemFlags flags = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
        if (col == ColSampleName || col == ColWeight || col == ColWater ||
            col == ColOperator || col == ColRemark) {
            flags |= Qt::ItemIsEditable;
        }
        item->setFlags(flags);

        if (col == ColId) {
            item->setData(Qt::UserRole, rec.id);
        }
        // 在 UserRole 中保留原始未校准实测值，用于后续更换方法重算或标样拟合
        if (col == ColFAirDried) {
            if (rec.hasFRaw) {
                item->setData(Qt::UserRole, rec.fRawAir);
            } else {
                bool ok = false;
                const double rawVal = rowData[col].toDouble(&ok);
                if (ok) item->setData(Qt::UserRole, rawVal);
            }
        } else if (col == ColClAirDried) {
            if (rec.hasClRaw) {
                item->setData(Qt::UserRole, rec.clRawAir);
            } else {
                bool ok = false;
                const double rawVal = rowData[col].toDouble(&ok);
                if (ok) item->setData(Qt::UserRole, rawVal);
            }
        }
        m_resultTable->setItem(row, col, item);
    }

    // 测试项下拉框（支持切换“样品测试” / “标样测试” / “Fk+Clt” / “仅Fk” / “仅Clt”）
    auto *typeCb = new QComboBox();
    typeCb->addItems({"样品测试", "标样测试", "Fk+Clt", "仅Fk", "仅Clt"});
    const int typeIdx = typeCb->findText(effectiveTestType);
    typeCb->setCurrentIndex(typeIdx >= 0 ? typeIdx : 0);
    typeCb->setStyleSheet("padding: 2px 6px; font-size: 12px;");
    connect(typeCb, &QComboBox::currentTextChanged, this, [this, typeCb](const QString &newType) {
        const int r = findWidgetRow(typeCb, ColTestType);
        if (r < 0) return;
        applyRowTestTypeWidgets(r, newType, true);
        syncRowToDatabase(r);
        emit fkCltChanged(latestFkCltRecord());
    });
    m_resultTable->setCellWidget(row, ColTestType, typeCb);

    applyRowTestTypeWidgets(row, typeCb->currentText(), false);
    setRowStatus(row, rec.status);

    m_isUpdatingTable = prevUpdating;
}

QString ExperimentPage::rowTestType(int row) const {
    if (row < 0 || row >= m_resultTable->rowCount()) return QString();
    if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColTestType))) {
        return cb->currentText().trimmed();
    }
    if (auto *it = m_resultTable->item(row, ColTestType)) {
        return it->text().trimmed();
    }
    return QString();
}

QString ExperimentPage::rowSampleName(int row) const {
    if (row < 0 || row >= m_resultTable->rowCount()) return QString();
    if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColSampleName))) {
        return cb->currentText().trimmed();
    }
    if (auto *it = m_resultTable->item(row, ColSampleName)) {
        return it->text().trimmed();
    }
    return QString();
}

QString ExperimentPage::rowCupChannel(int row) const {
    if (row < 0 || row >= m_resultTable->rowCount()) return QString();
    if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColCupChannel))) {
        return cb->currentText().trimmed();
    }
    if (auto *it = m_resultTable->item(row, ColCupChannel)) {
        return it->text().trimmed();
    }
    return QString();
}

void ExperimentPage::setRowCupChannel(int row, const QString &cupText) {
    if (row < 0 || row >= m_resultTable->rowCount()) return;
    if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColCupChannel))) {
        const int idx = cb->findText(cupText);
        if (idx >= 0) cb->setCurrentIndex(idx);
    }
    if (auto *it = m_resultTable->item(row, ColCupChannel)) {
        const bool prev = m_isUpdatingTable;
        m_isUpdatingTable = true;
        it->setText(cupText);
        m_isUpdatingTable = prev;
    }
}

QString ExperimentPage::rowMethodName(int row) const {
    if (row < 0 || row >= m_resultTable->rowCount()) return QString();
    if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColMethod))) {
        return cb->currentText().trimmed();
    }
    if (auto *it = m_resultTable->item(row, ColMethod)) {
        return it->text().trimmed();
    }
    return QString();
}

void ExperimentPage::setRowMethodName(int row, const QString &methodName) {
    if (row < 0 || row >= m_resultTable->rowCount()) return;
    if (auto *cb = qobject_cast<QComboBox*>(m_resultTable->cellWidget(row, ColMethod))) {
        const int idx = cb->findText(methodName);
        if (idx >= 0) cb->setCurrentIndex(idx);
    }
    if (auto *it = m_resultTable->item(row, ColMethod)) {
        const bool prev = m_isUpdatingTable;
        m_isUpdatingTable = true;
        it->setText(methodName);
        m_isUpdatingTable = prev;
    }
}

QList<int> ExperimentPage::selectedRowsSorted() const {
    QSet<int> rowSet;
    for (const QTableWidgetSelectionRange &range : m_resultTable->selectedRanges()) {
        for (int r = range.topRow(); r <= range.bottomRow(); ++r) {
            rowSet.insert(r);
        }
    }
    QList<int> rows = rowSet.values();
    std::sort(rows.begin(), rows.end());
    return rows;
}

void ExperimentPage::reindexTableRows() {
    const bool prevUpdating = m_isUpdatingTable;
    m_isUpdatingTable = true;
    QList<QPair<int, int>> idSeqPairs;
    for (int i = 0; i < m_resultTable->rowCount(); ++i) {
        const QString newId = QString("%1").arg(i + 1, 3, 10, QChar('0'));
        if (auto *idItem = m_resultTable->item(i, ColId)) {
            idItem->setText(newId);
            const int dbId = idItem->data(Qt::UserRole).toInt();
            if (dbId > 0) {
                idSeqPairs.append(qMakePair(dbId, i + 1));
            }
        }
    }
    m_isUpdatingTable = prevUpdating;
    if (!idSeqPairs.isEmpty()) {
        DatabaseManager::instance().updateExperimentSeqNumbers(idSeqPairs);
    }
}

void ExperimentPage::switchFChartToMeasurementMode() {
    m_fCalibScatterSeries->clear();
    m_fCalibFitSeries->clear();
    m_fCalibScatterSeries->setVisible(false);
    m_fCalibFitSeries->setVisible(false);
    m_fVoltageSeries->setVisible(true);

    m_fChart->setTitle("氟 (F) 测量曲线：时间 - 电压");
    m_fAxisX->setTitleText("时间 (s)");
    m_fAxisX->setRange(0, 100);
    m_fAxisY->setTitleText("电压 (mV)");
    m_fAxisY->setRange(-300, 100);
}

double ExperimentPage::switchFChartToCalibrationMode(const QList<QPointF> &calibPoints) {
    if (calibPoints.isEmpty()) return 0.0;

    m_fVoltageSeries->clear();
    m_fVoltageSeries->setVisible(false);
    m_fCalibScatterSeries->clear();
    m_fCalibFitSeries->clear();

    double sumX = 0.0, sumY = 0.0;
    double minX = calibPoints.first().x(), maxX = calibPoints.first().x();
    double minY = calibPoints.first().y(), maxY = calibPoints.first().y();

    for (const QPointF &pt : calibPoints) {
        m_fCalibScatterSeries->append(pt);
        sumX += pt.x();
        sumY += pt.y();
        minX = std::min(minX, pt.x());
        maxX = std::max(maxX, pt.x());
        minY = std::min(minY, pt.y());
        maxY = std::max(maxY, pt.y());
    }

    const int n = calibPoints.size();
    const double meanX = sumX / n;
    const double meanY = sumY / n;

    double sxx = 0.0, sxy = 0.0, syy = 0.0;
    for (const QPointF &pt : calibPoints) {
        const double dx = pt.x() - meanX;
        const double dy = pt.y() - meanY;
        sxx += dx * dx;
        sxy += dx * dy;
        syy += dy * dy;
    }

    const double slope = (sxx > 1e-12) ? (sxy / sxx) : 0.0;
    const double intercept = meanY - slope * meanX;

    double sse = 0.0;
    for (const QPointF &pt : calibPoints) {
        const double pred = slope * pt.x() + intercept;
        const double err = pt.y() - pred;
        sse += err * err;
    }
    const double r2 = (syy > 1e-12) ? (1.0 - sse / syy) : 1.0;

    const double fitX1 = minX - 0.3;
    const double fitX2 = maxX + 0.3;
    const double fitY1 = slope * fitX1 + intercept;
    const double fitY2 = slope * fitX2 + intercept;

    m_fCalibFitSeries->append(fitX1, fitY1);
    m_fCalibFitSeries->append(fitX2, fitY2);
    m_fCalibFitSeries->setName(QString("拟合曲线 (斜率: %1 mV, R²=%2)")
                                   .arg(qAbs(slope), 0, 'f', 1)
                                   .arg(r2, 0, 'f', 4));

    m_fCalibScatterSeries->setVisible(true);
    m_fCalibFitSeries->setVisible(true);

    m_fChart->setTitle("氟 (F) 电极斜率校准曲线：lgC - 电压");
    m_fAxisX->setTitleText("lgC (C为F⁻离子浓度, μg/mL)");
    m_fAxisY->setTitleText("电压 (mV)");
    ChartAxisHelper::autoScaleAxis(m_fAxisX, {m_fCalibScatterSeries, m_fCalibFitSeries}, true, 0.12, 0.2, false);
    ChartAxisHelper::autoScaleAxis(m_fAxisY, {m_fCalibScatterSeries, m_fCalibFitSeries}, false, 0.12, 5.0, false);

    return qAbs(slope);
}

void ExperimentPage::updateFChartAxes() {
    if (m_fVoltageSeries && m_fVoltageSeries->isVisible()) {
        ChartAxisHelper::autoScaleAxis(m_fAxisX, {m_fVoltageSeries}, true, 0.05, 1.0, true);
        ChartAxisHelper::autoScaleAxis(m_fAxisY, {m_fVoltageSeries}, false, 0.10, 2.0, false);
    }
}

void ExperimentPage::updateClChartAxes() {
    ChartAxisHelper::autoScaleAxis(m_clAxisX, {m_clVoltageSeries, m_clDerivativeSeries}, true, 0.05, 0.1, true);
    ChartAxisHelper::autoScaleAxis(m_clAxisYVoltage, {m_clVoltageSeries}, false, 0.10, 2.0, false);
    ChartAxisHelper::autoScaleAxis(m_clAxisYDeriv, {m_clDerivativeSeries}, false, 0.10, 1.0, true);
}

void ExperimentPage::onAddSampleClicked() {
    // 直接在表格末尾新增一行，默认继承上一个样品（或上一行）的名称、水份、测试项与分析方法
    const int rowCount = m_resultTable->rowCount();
    const int nextSeq = rowCount + 1;

    const QStringList methods = currentMethodNames();
    QString inheritedType = "样品测试";
    QString inheritedMethod = methods.first();
    QString inheritedCup = "1号";
    QString inheritedName = "煤样-01";
    QString inheritedWater = "0.00";
    QString inheritedOperator = "张工";

    // 优先向上查找最近一行样品/标样记录继承名称和水份
    bool foundSampleRow = false;
    for (int r = rowCount - 1; r >= 0; --r) {
        const QString rType = rowTestType(r);
        if (isSampleOrStandardTestType(rType)) {
            inheritedType = rType;
            const QString mName = rowMethodName(r);
            if (!mName.isEmpty() && mName != "-") {
                inheritedMethod = mName;
            }
            const QString prevCup = rowCupChannel(r);
            inheritedCup = (prevCup == "1号") ? "2号" : "1号";

            const QString sName = rowSampleName(r);
            if (!sName.isEmpty() && sName != "-") {
                inheritedName = sName;
            }
            if (auto *waterIt = m_resultTable->item(r, ColWater)) {
                const QString wStr = waterIt->text().trimmed();
                if (!wStr.isEmpty() && wStr != "-") {
                    inheritedWater = wStr;
                }
            }
            if (auto *opIt = m_resultTable->item(r, ColOperator)) {
                const QString opStr = opIt->text().trimmed();
                if (!opStr.isEmpty()) {
                    inheritedOperator = opStr;
                }
            }
            foundSampleRow = true;
            break;
        }
    }

    // 若表格中仅有标液校准行，仍尝试从最后一行继承名称与操作员
    if (!foundSampleRow && rowCount > 0) {
        const int lastRow = rowCount - 1;
        const QString sName = rowSampleName(lastRow);
        if (!sName.isEmpty() && sName != "-") {
            inheritedName = sName;
        }
        if (auto *waterIt = m_resultTable->item(lastRow, ColWater)) {
            const QString wStr = waterIt->text().trimmed();
            if (!wStr.isEmpty() && wStr != "-") {
                inheritedWater = wStr;
            }
        }
        if (auto *opIt = m_resultTable->item(lastRow, ColOperator)) {
            const QString opStr = opIt->text().trimmed();
            if (!opStr.isEmpty()) {
                inheritedOperator = opStr;
            }
        }
    }

    ExperimentRecord rec;
    rec.seqNo = nextSeq;
    rec.testType = inheritedType;
    rec.methodName = inheritedMethod;
    rec.status = "";
    rec.cupChannel = inheritedCup;
    rec.sampleName = inheritedName;
    rec.weightStr = "500.00";
    rec.waterStr = inheritedWater;
    rec.fAirVal = "待测";
    rec.fDryVal = "待测";
    rec.clAirVal = "待测";
    rec.clDryVal = "待测";
    rec.fkV1 = "-";
    rec.fkV2 = "-";
    rec.fkV3 = "-";
    rec.fkV4 = "-";
    rec.fkV5 = "-";
    rec.sampleFE1 = "待测";
    rec.sampleFE2 = "待测";
    rec.clAgno3Vol = "待测";
    rec.clEndpointMv = "待测";
    rec.testTime = "等待运行";
    rec.operatorName = inheritedOperator;
    rec.remark = "";
    rec.id = DatabaseManager::instance().addExperimentRecord(rec);

    appendTableRow(rec);

    const int newRow = m_resultTable->rowCount() - 1;
    m_resultTable->scrollToBottom();
    m_resultTable->selectRow(newRow);
    // 默认聚焦到“重量 (mg)”单元格，方便继承名称和水份后直接录入新样称重
    if (auto *weightItem = m_resultTable->item(newRow, ColWeight)) {
        m_resultTable->setCurrentItem(weightItem);
        m_resultTable->editItem(weightItem);
    }
}

void ExperimentPage::onDeleteSampleClicked() {
    const int currentRow = m_resultTable->currentRow();
    if (currentRow < 0) {
        QMessageBox::information(this, "提示", "请先在数据表中点击选中要删除的样品行！");
        return;
    }
    if (m_isRunning && currentRow == m_workflowTargetRow) {
        QMessageBox::warning(this, "无法删除", "该样品当前正在执行滴定实验，请先停止实验后再删除！");
        return;
    }
    if (m_workflowTargetRow >= 0 && currentRow < m_workflowTargetRow) {
        m_workflowTargetRow--;
    }
    if (currentRow == m_activeTestRow) {
        m_simTimer->stop();
        m_simDemoBtn->setText("⚡ 模拟波形");
        m_activeTestRow = -1;
    } else if (m_activeTestRow >= 0 && currentRow < m_activeTestRow) {
        m_activeTestRow--;
    }
    if (auto *idItem = m_resultTable->item(currentRow, ColId)) {
        const int dbId = idItem->data(Qt::UserRole).toInt();
        if (dbId > 0) {
            DatabaseManager::instance().deleteExperimentRecord(dbId);
        }
    }
    m_resultTable->removeRow(currentRow);
    reindexTableRows();
    emit fkCltChanged(latestFkCltRecord());
}

void ExperimentPage::onRecalculateClicked() {
    if (!m_standardsPage) return;

    const QList<int> rows = selectedRowsSorted();
    if (rows.isEmpty()) {
        QMessageBox::information(this, "提示", "请先在数据表中选取要重新计算的样品行！");
        return;
    }

    int recalcCount = 0;
    QString lastUsedInfo;
    for (int row : rows) {
        if (!isSampleOrStandardTestType(rowTestType(row))) continue;

        QTableWidgetItem *fAirItem = m_resultTable->item(row, ColFAirDried);
        QTableWidgetItem *clAirItem = m_resultTable->item(row, ColClAirDried);

        // 获取水份含量
        bool okM = false;
        double moisture = m_resultTable->item(row, ColWater)->text().toDouble(&okM);
        if (!okM || moisture >= 99.9) moisture = 0.0;

        // 获取当前行所选方法参数
        const QString methodName = rowMethodName(row);
        const AnalysisMethodParams mp = m_standardsPage->methodParams(methodName);
        if (!mp.valid) continue;

        // 带入当天或最近一次 Fk 斜率与 Clt 终点电压
        const QDate rowDate = QDateTime::fromString(
            m_resultTable->item(row, ColTestTime)->text(), "yyyy-MM-dd HH:mm:ss").date();
        const FkCltRecord fkClt = latestFkCltRecord(rowDate.isValid() ? rowDate : QDate::currentDate());

        bool rowUpdated = false;
        m_isUpdatingTable = true;

        // 重新计算氟含量
        bool okF = false;
        double fRawAir = fAirItem->data(Qt::UserRole).isValid()
                             ? fAirItem->data(Qt::UserRole).toDouble(&okF)
                             : fAirItem->text().toDouble(&okF);
        if (okF) {
            fAirItem->setData(Qt::UserRole, fRawAir);
            const double fAirAdj = fRawAir * (58.6 / qMax(1.0, fkClt.fkSlopeMv));
            const double fDryRaw = fAirAdj * 100.0 / (100.0 - moisture);
            const double fDryCalc = mp.fSlope * fDryRaw + mp.fIntercept;
            const double fAirCalc = fDryCalc * (100.0 - moisture) / 100.0;
            fAirItem->setText(QString::number(fAirCalc, 'f', 1));
            m_resultTable->item(row, ColFDry)->setText(QString::number(fDryCalc, 'f', 1));
            rowUpdated = true;
        }

        // 重新计算氯含量（方法斜率/截距单位为 %，与 mg/kg 换算关系为 1% = 10000 mg/kg）
        bool okCl = false;
        double clRawAir = clAirItem->data(Qt::UserRole).isValid()
                              ? clAirItem->data(Qt::UserRole).toDouble(&okCl)
                              : clAirItem->text().toDouble(&okCl);
        if (okCl) {
            clAirItem->setData(Qt::UserRole, clRawAir);
            const double clAirAdj = clRawAir * (fkClt.cltEndpointMv / 245.2);
            const double clDryRawMgKg = clAirAdj * 100.0 / (100.0 - moisture);
            const double clDryCalcPct = mp.clSlope * (clDryRawMgKg / 10000.0) + mp.clIntercept;
            const double clDryCalcMgKg = clDryCalcPct * 10000.0;
            const double clAirCalcMgKg = clDryCalcMgKg * (100.0 - moisture) / 100.0;
            clAirItem->setText(QString::number(clAirCalcMgKg, 'f', 1));
            m_resultTable->item(row, ColClDry)->setText(QString::number(clDryCalcMgKg, 'f', 1));
            rowUpdated = true;
        }

        m_isUpdatingTable = false;

        if (rowUpdated) {
            syncRowToDatabase(row);
            recalcCount++;
            lastUsedInfo = QString("方法「%1」 | Fk=%2 mV, Clt=%3 mV")
                               .arg(mp.name)
                               .arg(fkClt.fkSlopeMv, 0, 'f', 1)
                               .arg(fkClt.cltEndpointMv, 0, 'f', 1);
        }
    }

    if (recalcCount == 0) {
        QMessageBox::warning(this, "无法重新计算", "所选行中没有有效实测数据的“样品测试 / 标样测试”记录！");
    } else {
        QMessageBox::information(this, "重新计算完成",
                                 QString("已完成 %1 行样品结果的重新计算。\n最近基准：%2")
                                     .arg(recalcCount).arg(lastUsedInfo));
    }
}

void ExperimentPage::onFitStandardsClicked() {
    if (!m_standardsPage) return;

    const QList<int> rows = selectedRowsSorted();
    if (rows.isEmpty()) {
        QMessageBox::information(this, "提示", "请先在数据表中选中已完成滴定的标样行（按住 Command/Shift 可多选）！");
        return;
    }

    struct FitRowInfo {
        int row;
        double rawDryVal;
        double moisture;
    };

    QStringList invalidReasons;
    QList<QPointF> fPoints;
    QList<QPointF> clPoints;
    QList<FitRowInfo> fTargetRows;
    QList<FitRowInfo> clTargetRows;

    for (int row : rows) {
        const QString id = m_resultTable->item(row, ColId)->text();
        const QString testType = rowTestType(row);
        const QString status = m_resultTable->item(row, ColStatus)->data(Qt::UserRole).toString();
        const QString name = rowSampleName(row);

        if (!isSampleOrStandardTestType(testType)) {
            invalidReasons << QString("第 %1 行（%2）：测试项为 %3，非标样测试记录").arg(id, name, testType);
            continue;
        }
        if (status != "滴定完成") {
            invalidReasons << QString("第 %1 行（%2）：当前状态为“%3”，尚未完成滴定")
                                  .arg(id, name, status.isEmpty() ? "待测试" : status);
            continue;
        }

        double fTrueUgG = 0.0;
        double clTruePct = 0.0;
        const bool isFStd = m_standardsPage->findFluorineStandard(name, fTrueUgG);
        const bool isClStd = m_standardsPage->findChlorineStandard(name, clTruePct);

        if (!isFStd && !isClStd) {
            invalidReasons << QString("第 %1 行（%2）：未在【标样和方法】的氟/氯标样表中登记，属于非标样")
                                  .arg(id, name);
            continue;
        }

        bool okM = false;
        double moisture = m_resultTable->item(row, ColWater)->text().toDouble(&okM);
        if (!okM || moisture >= 99.9) moisture = 0.0;

        const QDate rowDate = QDateTime::fromString(
            m_resultTable->item(row, ColTestTime)->text(), "yyyy-MM-dd HH:mm:ss").date();
        const FkCltRecord fkClt = latestFkCltRecord(rowDate.isValid() ? rowDate : QDate::currentDate());

        if (isFStd) {
            QTableWidgetItem *fAirItem = m_resultTable->item(row, ColFAirDried);
            bool okF = false;
            const double fRawAir = fAirItem->data(Qt::UserRole).isValid()
                                       ? fAirItem->data(Qt::UserRole).toDouble(&okF)
                                       : fAirItem->text().toDouble(&okF);
            if (!okF) {
                invalidReasons << QString("第 %1 行（%2）：缺少有效氟实测数值").arg(id, name);
                continue;
            }
            fAirItem->setData(Qt::UserRole, fRawAir);
            const double fDryRaw = (fRawAir * (58.6 / qMax(1.0, fkClt.fkSlopeMv))) * 100.0 / (100.0 - moisture);
            fPoints.append(QPointF(fDryRaw, fTrueUgG));
            fTargetRows.append({row, fDryRaw, moisture});
        }

        if (isClStd) {
            QTableWidgetItem *clAirItem = m_resultTable->item(row, ColClAirDried);
            bool okCl = false;
            const double clRawAir = clAirItem->data(Qt::UserRole).isValid()
                                        ? clAirItem->data(Qt::UserRole).toDouble(&okCl)
                                        : clAirItem->text().toDouble(&okCl);
            if (!okCl) {
                invalidReasons << QString("第 %1 行（%2）：缺少有效氯实测数值").arg(id, name);
                continue;
            }
            clAirItem->setData(Qt::UserRole, clRawAir);
            const double clDryRawMgKg = (clRawAir * (fkClt.cltEndpointMv / 245.2)) * 100.0 / (100.0 - moisture);
            const double clDryRawPct = clDryRawMgKg / 10000.0;
            clPoints.append(QPointF(clDryRawPct, clTruePct));
            clTargetRows.append({row, clDryRawPct, moisture});
        }
    }

    // 若选入非标样或未完成滴定记录，立即报错提示
    if (!invalidReasons.isEmpty()) {
        QMessageBox::warning(this, "标样拟合校验失败",
                             "以下所选行不是已完成滴定的标样，请取消勾选后重试：\n\n• "
                                 + invalidReasons.join("\n• "));
        return;
    }

    if (fPoints.size() < 2 && clPoints.size() < 2) {
        QMessageBox::warning(this, "标样数量不足",
                             "至少需要选中 2 个已完成滴定的同类型标样（氟标样或氯标样）才能进行一次曲线拟合！");
        return;
    }

    // 确定目标拟合方法（优先使用标样和方法页当前选中方法，否则取第一选中行的方法）
    QString targetMethod = m_standardsPage->selectedMethodName();
    if (targetMethod.isEmpty()) {
        targetMethod = rowMethodName(rows.first());
    }

    const AnalysisMethodParams fitted = m_standardsPage->fitFromExperimentSamples(targetMethod, fPoints, clPoints);
    if (!fitted.valid) {
        QMessageBox::warning(this, "拟合失败", "未能更新方法参数，请检查【标样和方法】中的方法列表！");
        return;
    }

    // 拟合完成后，用计算后的值替代实验界面的实测显示值（原始实测值保留在 UserRole）
    m_isUpdatingTable = true;
    for (const FitRowInfo &info : fTargetRows) {
        const double fDryCalc = fitted.fSlope * info.rawDryVal + fitted.fIntercept;
        const double fAirCalc = fDryCalc * (100.0 - info.moisture) / 100.0;
        m_resultTable->item(info.row, ColFAirDried)->setText(QString::number(fAirCalc, 'f', 1));
        m_resultTable->item(info.row, ColFDry)->setText(QString::number(fDryCalc, 'f', 1));
        setRowMethodName(info.row, fitted.name);
        syncRowToDatabase(info.row);
    }

    for (const FitRowInfo &info : clTargetRows) {
        const double clDryCalcPct = fitted.clSlope * info.rawDryVal + fitted.clIntercept;
        const double clDryCalcMgKg = clDryCalcPct * 10000.0;
        const double clAirCalcMgKg = clDryCalcMgKg * (100.0 - info.moisture) / 100.0;
        m_resultTable->item(info.row, ColClAirDried)->setText(QString::number(clAirCalcMgKg, 'f', 1));
        m_resultTable->item(info.row, ColClDry)->setText(QString::number(clDryCalcMgKg, 'f', 1));
        setRowMethodName(info.row, fitted.name);
        syncRowToDatabase(info.row);
    }
    m_isUpdatingTable = false;

    QString summary = QString("已拟合方法「%1」，并用拟合计算值替代了所选标样实测值：\n").arg(fitted.name);
    if (fPoints.size() >= 2) {
        summary += QString("• 氟曲线（%1 点）：k = %2, b = %3\n")
                       .arg(fPoints.size())
                       .arg(fitted.fSlope, 0, 'f', 4)
                       .arg(fitted.fIntercept, 0, 'f', 4);
    }
    if (clPoints.size() >= 2) {
        summary += QString("• 氯曲线（%1 点）：k = %2, b = %3\n")
                       .arg(clPoints.size())
                       .arg(fitted.clSlope, 0, 'f', 4)
                       .arg(fitted.clIntercept, 0, 'f', 4);
    }
    QMessageBox::information(this, "标样拟合完成", summary.trimmed());
}

void ExperimentPage::onHeaderContextMenu(const QPoint &pos) {
    QMenu menu(this);
    int visibleCount = 0;
    for (int col = 0; col < ColCount; ++col) {
        if (!m_resultTable->isColumnHidden(col)) visibleCount++;
    }

    for (int col = 0; col < ColCount; ++col) {
        QTableWidgetItem *headerItem = m_resultTable->horizontalHeaderItem(col);
        const QString colTitle = headerItem ? headerItem->text() : QString("列 %1").arg(col + 1);
        QAction *act = menu.addAction(colTitle);
        act->setCheckable(true);
        const bool isVisible = !m_resultTable->isColumnHidden(col);
        act->setChecked(isVisible);
        if (isVisible && visibleCount <= 1) {
            act->setEnabled(false);
        }
        connect(act, &QAction::toggled, [this, col](bool checked) {
            m_resultTable->setColumnHidden(col, !checked);
        });
    }

    menu.addSeparator();
    QAction *showAllAct = menu.addAction("显示全部列");
    connect(showAllAct, &QAction::triggered, [this]() {
        for (int col = 0; col < ColCount; ++col) {
            m_resultTable->setColumnHidden(col, false);
        }
    });

    menu.exec(m_resultTable->horizontalHeader()->mapToGlobal(pos));
}

void ExperimentPage::onTableContextMenu(const QPoint &pos) {
    QTableWidgetItem *clickedItem = m_resultTable->itemAt(pos);
    if (!clickedItem) return;
    const int row = clickedItem->row();
    if (!m_resultTable->selectionModel()->isRowSelected(row, QModelIndex())) {
        m_resultTable->selectRow(row);
    }

    const QString testType = rowTestType(row);
    QMenu menu(this);

    QAction *clearAct = menu.addAction("清除标记（待测试）");
    connect(clearAct, &QAction::triggered, [this, row, testType]() {
        setRowStatus(row, "");
        if (testType == "Fk+Clt") emit fkCltChanged(latestFkCltRecord());
    });
    menu.addSeparator();

    if (isCalibTestType(testType)) {
        QAction *titratingAct = menu.addAction("标记为：滴定中");
        QAction *doneAct = menu.addAction("标记为：滴定完成");
        connect(titratingAct, &QAction::triggered, [this, row]() {
            setRowStatus(row, "滴定中");
            emit fkCltChanged(latestFkCltRecord());
        });
        connect(doneAct, &QAction::triggered, [this, row, testType]() {
            m_isUpdatingTable = true;
            setRowStatus(row, "滴定完成");
            const QList<QPointF> pts = defaultCalibrationPoints(58.9);
            const double fittedSlope = (testType == "仅Clt") ? 58.9 : switchFChartToCalibrationMode(pts);
            m_resultTable->item(row, ColFAirDried)->setText(
                testType == "仅Clt" ? "-" : QString("斜率: %1 mV").arg(fittedSlope, 0, 'f', 1));
            m_resultTable->item(row, ColFDry)->setText("-");
            m_resultTable->item(row, ColClAirDried)->setText(testType == "仅Fk" ? "-" : "终点: 248.5 mV");
            m_resultTable->item(row, ColClDry)->setText("-");
            if (testType != "仅Clt" && pts.size() >= 5) {
                m_resultTable->item(row, ColFkV1)->setText(QString::number(pts[0].y(), 'f', 1));
                m_resultTable->item(row, ColFkV2)->setText(QString::number(pts[1].y(), 'f', 1));
                m_resultTable->item(row, ColFkV3)->setText(QString::number(pts[2].y(), 'f', 1));
                m_resultTable->item(row, ColFkV4)->setText(QString::number(pts[3].y(), 'f', 1));
                m_resultTable->item(row, ColFkV5)->setText(QString::number(pts[4].y(), 'f', 1));
            }
            if (testType != "仅Fk") {
                m_resultTable->item(row, ColClAgno3Vol)->setText("2.500");
                m_resultTable->item(row, ColClEndpointMv)->setText("248.5");
            }
            m_resultTable->item(row, ColTestTime)->setText(
                QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
            m_isUpdatingTable = false;
            syncRowToDatabase(row);
            emit fkCltChanged(latestFkCltRecord());
        });
    } else {
        QAction *decompAct = menu.addAction("标记为：分解中");
        QAction *titratingAct = menu.addAction("标记为：滴定中");
        QAction *doneAct = menu.addAction("标记为：滴定完成");
        connect(decompAct, &QAction::triggered, [this, row]() { setRowStatus(row, "分解中"); });
        connect(titratingAct, &QAction::triggered, [this, row]() { setRowStatus(row, "滴定中"); });
        connect(doneAct, &QAction::triggered, [this, row]() { setRowStatus(row, "滴定完成"); });
    }

    menu.addSeparator();
    QAction *remarkAct = menu.addAction("编辑备注");
    connect(remarkAct, &QAction::triggered, [this, row]() { editRowRemark(row); });

    menu.exec(m_resultTable->viewport()->mapToGlobal(pos));
}

void ExperimentPage::onSimulateStep() {
    m_simTick++;
    const QString activeType = (m_activeTestRow >= 0 && m_activeTestRow < m_resultTable->rowCount())
                                   ? rowTestType(m_activeTestRow)
                                   : "样品测试";

    if (m_activeTestRow >= 0 && m_activeTestRow < m_resultTable->rowCount()) {
        if (isCalibTestType(activeType)) {
            if (m_simTick == 1) setRowStatus(m_activeTestRow, "滴定中");
        } else {
            if (m_simTick == 1) setRowStatus(m_activeTestRow, "分解中");
            else if (m_simTick == 41) setRowStatus(m_activeTestRow, "滴定中");
        }
    }

    if (m_simTick > 100) {
        m_simTimer->stop();
        m_simDemoBtn->setText("⚡ 模拟波形");
        const QString nowStr = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
        if (m_activeTestRow >= 0 && m_activeTestRow < m_resultTable->rowCount()) {
            m_isUpdatingTable = true;
            setRowStatus(m_activeTestRow, "滴定完成");
            m_resultTable->item(m_activeTestRow, ColTestTime)->setText(nowStr);
            if (isCalibTestType(activeType)) {
                const QList<QPointF> pts = defaultCalibrationPoints(58.9);
                const double fittedSlope = (activeType == "仅Clt") ? 58.9 : switchFChartToCalibrationMode(pts);
                m_resultTable->item(m_activeTestRow, ColFAirDried)->setText(
                    activeType == "仅Clt" ? "-" : QString("斜率: %1 mV").arg(fittedSlope, 0, 'f', 1));
                m_resultTable->item(m_activeTestRow, ColFDry)->setText("-");
                m_resultTable->item(m_activeTestRow, ColClAirDried)->setText(
                    activeType == "仅Fk" ? "-" : "终点: 248.5 mV");
                m_resultTable->item(m_activeTestRow, ColClDry)->setText("-");
                if (activeType != "仅Clt" && pts.size() >= 5) {
                    m_resultTable->item(m_activeTestRow, ColFkV1)->setText(QString::number(pts[0].y(), 'f', 1));
                    m_resultTable->item(m_activeTestRow, ColFkV2)->setText(QString::number(pts[1].y(), 'f', 1));
                    m_resultTable->item(m_activeTestRow, ColFkV3)->setText(QString::number(pts[2].y(), 'f', 1));
                    m_resultTable->item(m_activeTestRow, ColFkV4)->setText(QString::number(pts[3].y(), 'f', 1));
                    m_resultTable->item(m_activeTestRow, ColFkV5)->setText(QString::number(pts[4].y(), 'f', 1));
                }
                if (activeType != "仅Fk") {
                    m_resultTable->item(m_activeTestRow, ColClAgno3Vol)->setText("2.500");
                    m_resultTable->item(m_activeTestRow, ColClEndpointMv)->setText("248.5");
                }
                m_isUpdatingTable = false;
                emit fkCltChanged(latestFkCltRecord());
            } else {
                // 计算样品含量时，自动带入当天或最近一次 Fk 斜率与 Clt 终点电压及所选方法
                const FkCltRecord fkClt = latestFkCltRecord(QDate::currentDate());
                bool ok = false;
                double moisture = m_resultTable->item(m_activeTestRow, ColWater)->text().toDouble(&ok);
                if (!ok) moisture = 0.0;

                const double fRawAir = 86.5;
                const double clRawAir = 254.0;
                m_resultTable->item(m_activeTestRow, ColFAirDried)->setData(Qt::UserRole, fRawAir);
                m_resultTable->item(m_activeTestRow, ColClAirDried)->setData(Qt::UserRole, clRawAir);

                const double fAirAdj = fRawAir * (58.6 / qMax(1.0, fkClt.fkSlopeMv));
                const double clAirAdj = clRawAir * (fkClt.cltEndpointMv / 245.2);
                m_resultTable->item(m_activeTestRow, ColFAirDried)->setText(QString::number(fAirAdj, 'f', 1));
                m_resultTable->item(m_activeTestRow, ColFDry)->setText(formatDryBasis(fAirAdj, moisture));
                m_resultTable->item(m_activeTestRow, ColClAirDried)->setText(QString::number(clAirAdj, 'f', 1));
                m_resultTable->item(m_activeTestRow, ColClDry)->setText(formatDryBasis(clAirAdj, moisture));
                const QString cupText = rowCupChannel(m_activeTestRow);
                if (cupText.isEmpty() || cupText == "-") {
                    setRowCupChannel(m_activeTestRow, "1号");
                }
                m_resultTable->item(m_activeTestRow, ColSampleFE1)->setText("-118.4");
                m_resultTable->item(m_activeTestRow, ColSampleFE2)->setText("-149.2");
                m_resultTable->item(m_activeTestRow, ColClAgno3Vol)->setText("1.450");
                m_resultTable->item(m_activeTestRow, ColClEndpointMv)->setText(QString::number(fkClt.cltEndpointMv, 'f', 1));
                m_isUpdatingTable = false;
            }
            syncRowToDatabase(m_activeTestRow);
            if (activeType != "仅Fk") {
                const int dbId = m_resultTable->item(m_activeTestRow, ColId)->data(Qt::UserRole).toInt();
                if (dbId > 0 && !m_simClPoints.isEmpty()) {
                    DatabaseManager::instance().saveClTitrationPoints(dbId, m_simClPoints);
                }
            }
        }
        m_activeTestRow = -1;
        return;
    }

    const double t = m_simTick;
    const double fVolt = -50.0 - 180.0 * (1.0 - qExp(-t / 25.0));
    m_fVoltageSeries->append(t, fVolt);
    updateFChartAxes();

    const double vol = (m_simTick / 100.0) * 5.0;
    const double clVolt = 120.0 + 260.0 / (1.0 + qExp(-(vol - 2.5) * 4.5));
    const double deriv = 260.0 * qExp(-qPow((vol - 2.5) / 0.35, 2));

    m_clVoltageSeries->append(vol, clVolt);
    m_clDerivativeSeries->append(vol, deriv);
    updateClChartAxes();
    m_simClPoints.append({m_simTick, vol, clVolt, deriv});

    m_pumpPosLabel->setText(QString("💉 硝酸银注射泵位置: <b>%1 mL</b>").arg(vol, 0, 'f', 3));
}

FkCltRecord ExperimentPage::latestFkCltRecord(const QDate &targetDate) const {
    FkCltRecord bestToday;
    FkCltRecord bestRecent;
    QDateTime bestTodayDt;
    QDateTime bestRecentDt;

    const QRegularExpression numRe(R"((-?\d+(?:\.\d+)?))");
    for (int r = 0; r < m_resultTable->rowCount(); ++r) {
        if (rowTestType(r) != "Fk+Clt") continue;
        const QString status = m_resultTable->item(r, ColStatus)->data(Qt::UserRole).toString();
        if (status != "滴定完成") continue;

        const QString fText = m_resultTable->item(r, ColFAirDried)->text();
        const QString clText = m_resultTable->item(r, ColClAirDried)->text();
        const QRegularExpressionMatch fMatch = numRe.match(fText);
        const QRegularExpressionMatch clMatch = numRe.match(clText);
        if (!fMatch.hasMatch() || !clMatch.hasMatch()) continue;

        const double fkVal = fMatch.captured(1).toDouble();
        const double cltVal = clMatch.captured(1).toDouble();
        const QString timeStr = m_resultTable->item(r, ColTestTime)->text();
        QDateTime dt = QDateTime::fromString(timeStr, "yyyy-MM-dd HH:mm:ss");
        if (!dt.isValid()) dt = QDateTime::fromSecsSinceEpoch(r);

        if (dt.date() == targetDate && (!bestToday.valid || dt >= bestTodayDt)) {
            bestToday.fkSlopeMv = fkVal;
            bestToday.cltEndpointMv = cltVal;
            bestToday.testTime = timeStr;
            bestToday.isToday = true;
            bestToday.valid = true;
            bestTodayDt = dt;
        }
        if (!bestRecent.valid || dt >= bestRecentDt) {
            bestRecent.fkSlopeMv = fkVal;
            bestRecent.cltEndpointMv = cltVal;
            bestRecent.testTime = timeStr;
            bestRecent.isToday = (dt.date() == targetDate);
            bestRecent.valid = true;
            bestRecentDt = dt;
        }
    }
    return bestToday.valid ? bestToday : bestRecent;
}
