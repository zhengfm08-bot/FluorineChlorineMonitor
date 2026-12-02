/**
 * @file StandardsMethodsPage.cpp
 * @brief 【标样和方法】页面实现：管理氟/氯标样（仅名称与干基真值）、分析方法与拟合曲线预览
 */

#include "StandardsMethodsPage.h"
#include "ui/ChartAxisHelper.h"
#include "db/DatabaseManager.h"

#include <QDialog>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QVBoxLayout>
#include <algorithm>

using namespace ExperimentModels;

StandardsMethodsPage::StandardsMethodsPage(QWidget *parent)
    : QWidget(parent) {
    setupUi();
    setupChart();
    initDefaultData();

    connect(m_fAddBtn, &QPushButton::clicked, this, &StandardsMethodsPage::onAddFluorineStandard);
    connect(m_fDelBtn, &QPushButton::clicked, this, &StandardsMethodsPage::onDeleteFluorineStandard);
    connect(m_clAddBtn, &QPushButton::clicked, this, &StandardsMethodsPage::onAddChlorineStandard);
    connect(m_clDelBtn, &QPushButton::clicked, this, &StandardsMethodsPage::onDeleteChlorineStandard);
    connect(m_methodAddBtn, &QPushButton::clicked, this, &StandardsMethodsPage::onAddMethod);
    connect(m_methodDelBtn, &QPushButton::clicked, this, &StandardsMethodsPage::onDeleteMethod);
    connect(m_syncFkCltBtn, &QPushButton::clicked, this, &StandardsMethodsPage::syncFkCltRequested);
    connect(m_chartModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &StandardsMethodsPage::onChartTypeChanged);

    connect(m_fStdTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_isUpdatingTables || !item) return;
        const int row = item->row();
        auto *nameItem = m_fStdTable->item(row, 0);
        auto *valItem = m_fStdTable->item(row, 1);
        if (!nameItem || !valItem) return;
        const int dbId = nameItem->data(Qt::UserRole).toInt();
        bool ok = false;
        const double val = valItem->text().toDouble(&ok);
        if (dbId > 0 && ok) {
            DatabaseManager::instance().updateFluorineStandard(dbId, nameItem->text(), val);
        }
        if (item->column() == 0) {
            emit standardsChanged(standardNames());
        }
    });

    connect(m_clStdTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_isUpdatingTables || !item) return;
        const int row = item->row();
        auto *nameItem = m_clStdTable->item(row, 0);
        auto *valItem = m_clStdTable->item(row, 1);
        if (!nameItem || !valItem) return;
        const int dbId = nameItem->data(Qt::UserRole).toInt();
        bool ok = false;
        const double val = valItem->text().toDouble(&ok);
        if (dbId > 0 && ok) {
            DatabaseManager::instance().updateChlorineStandard(dbId, nameItem->text(), val);
        }
        if (item->column() == 0) {
            emit standardsChanged(standardNames());
        }
    });

    connect(m_methodTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_isUpdatingTables || !item) return;
        const int row = item->row();
        auto *nameItem = m_methodTable->item(row, 0);
        auto *c1 = m_methodTable->item(row, 1);
        auto *c2 = m_methodTable->item(row, 2);
        auto *c3 = m_methodTable->item(row, 3);
        auto *c4 = m_methodTable->item(row, 4);
        if (!nameItem || !c1 || !c2 || !c3 || !c4) return;
        const int dbId = nameItem->data(Qt::UserRole).toInt();
        if (dbId > 0) {
            DatabaseManager::instance().updateMethod(
                dbId,
                nameItem->text().trimmed(),
                c1->text().toDouble(),
                c2->text().toDouble(),
                c3->text().toDouble(),
                c4->text().toDouble());
        }
        if (item->column() == 0) {
            emit methodsChanged(methodNames());
        }
    });
}

void StandardsMethodsPage::setupUi() {
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(14);

    // --- 顶部基准状态栏 ---
    auto *topBar = new QFrame();
    topBar->setObjectName("CardFrame");
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(16, 10, 16, 10);
    topLayout->setSpacing(12);

    auto *pageTitle = new QLabel("📐 标样和方法管理");
    pageTitle->setStyleSheet("font-size: 15px; font-weight: bold; color: #37474F;");

    m_fkCltStatusLabel = new QLabel("当前基准：Fk = 58.6 mV | Clt = 245.2 mV（等待同步）");
    m_fkCltStatusLabel->setStyleSheet(
        "background-color: #E0F2F1; color: #00695C; border: 1px solid #80CBC4; "
        "border-radius: 10px; padding: 4px 12px; font-size: 12px; font-weight: bold;");
    m_fkCltStatusLabel->setToolTip("实验界面拟合或重算时，自动带入当天或最近一次 Fk+Clt 的斜率与终点电压");

    auto *hintLbl = new QLabel("提示：请在【实验界面】选中已完成滴定的标样行点击“标样拟合”生成曲线");
    hintLbl->setStyleSheet("font-size: 12px; color: #78909C;");

    m_syncFkCltBtn = new QPushButton("🔄 同步当天/最近 Fk+Clt");
    m_syncFkCltBtn->setObjectName("SecondaryBtn");

    topLayout->addWidget(pageTitle);
    topLayout->addSpacing(6);
    topLayout->addWidget(m_fkCltStatusLabel);
    topLayout->addStretch();
    topLayout->addWidget(hintLbl);
    topLayout->addWidget(m_syncFkCltBtn);
    rootLayout->addWidget(topBar);

    // --- 上半部分：左右并排【氟标样表框】与【氯标样表框】（均不含实测值列） ---
    auto *standardsRow = new QHBoxLayout();
    standardsRow->setSpacing(14);

    // 1. 氟标样表框
    auto *fCard = new QFrame();
    fCard->setObjectName("CardFrame");
    auto *fLayout = new QVBoxLayout(fCard);
    fLayout->setContentsMargins(14, 12, 14, 12);
    fLayout->setSpacing(8);

    auto *fHeader = new QHBoxLayout();
    auto *fTitle = new QLabel("🧪 氟标样表框（名称 & 干基值 μg/g）");
    fTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #FF6D00;");
    m_fAddBtn = new QPushButton("➕ 增加");
    m_fAddBtn->setObjectName("SmallPrimaryBtn");
    m_fDelBtn = new QPushButton("🗑️ 删除");
    m_fDelBtn->setObjectName("SmallSecondaryBtn");
    fHeader->addWidget(fTitle);
    fHeader->addStretch();
    fHeader->addWidget(m_fAddBtn);
    fHeader->addWidget(m_fDelBtn);
    fLayout->addLayout(fHeader);

    m_fStdTable = new QTableWidget(0, 2);
    m_fStdTable->setHorizontalHeaderLabels({"名称", "干基值 (μg/g)"});
    m_fStdTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_fStdTable->verticalHeader()->setVisible(false);
    m_fStdTable->verticalHeader()->setDefaultSectionSize(34);
    m_fStdTable->setAlternatingRowColors(true);
    m_fStdTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_fStdTable->setSelectionMode(QAbstractItemView::SingleSelection);
    fLayout->addWidget(m_fStdTable);

    // 2. 氯标样表框
    auto *clCard = new QFrame();
    clCard->setObjectName("CardFrame");
    auto *clLayout = new QVBoxLayout(clCard);
    clLayout->setContentsMargins(14, 12, 14, 12);
    clLayout->setSpacing(8);

    auto *clHeader = new QHBoxLayout();
    auto *clTitle = new QLabel("🧪 氯标样表框（名称 & 干基值 %）");
    clTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #00897B;");
    m_clAddBtn = new QPushButton("➕ 增加");
    m_clAddBtn->setObjectName("SmallPrimaryBtn");
    m_clDelBtn = new QPushButton("🗑️ 删除");
    m_clDelBtn->setObjectName("SmallSecondaryBtn");
    clHeader->addWidget(clTitle);
    clHeader->addStretch();
    clHeader->addWidget(m_clAddBtn);
    clHeader->addWidget(m_clDelBtn);
    clLayout->addLayout(clHeader);

    m_clStdTable = new QTableWidget(0, 2);
    m_clStdTable->setHorizontalHeaderLabels({"名称", "干基值 (%)"});
    m_clStdTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_clStdTable->verticalHeader()->setVisible(false);
    m_clStdTable->verticalHeader()->setDefaultSectionSize(34);
    m_clStdTable->setAlternatingRowColors(true);
    m_clStdTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_clStdTable->setSelectionMode(QAbstractItemView::SingleSelection);
    clLayout->addWidget(m_clStdTable);

    standardsRow->addWidget(fCard, 1);
    standardsRow->addWidget(clCard, 1);
    rootLayout->addLayout(standardsRow, 1);

    // --- 下半部分：左侧【方法列框】 + 右侧【实测值-真值拟合曲线预览】 ---
    auto *bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(14);

    // 3. 方法列框
    auto *methodCard = new QFrame();
    methodCard->setObjectName("CardFrame");
    auto *methodLayout = new QVBoxLayout(methodCard);
    methodLayout->setContentsMargins(14, 12, 14, 12);
    methodLayout->setSpacing(8);

    auto *methodHeader = new QHBoxLayout();
    auto *methodTitle = new QLabel("📋 方法列框（实测值 → 真值一次拟合参数）");
    methodTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    m_methodAddBtn = new QPushButton("➕ 增加方法");
    m_methodAddBtn->setObjectName("SmallPrimaryBtn");
    m_methodDelBtn = new QPushButton("🗑️ 删除方法");
    m_methodDelBtn->setObjectName("SmallSecondaryBtn");
    methodHeader->addWidget(methodTitle);
    methodHeader->addStretch();
    methodHeader->addWidget(m_methodAddBtn);
    methodHeader->addWidget(m_methodDelBtn);
    methodLayout->addLayout(methodHeader);

    m_methodTable = new QTableWidget(0, 5);
    m_methodTable->setHorizontalHeaderLabels({
        "名称", "氟曲线一次系数", "氟曲线截距", "氯曲线一次系数", "氯曲线截距"
    });
    m_methodTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_methodTable->verticalHeader()->setVisible(false);
    m_methodTable->verticalHeader()->setDefaultSectionSize(36);
    m_methodTable->setAlternatingRowColors(true);
    m_methodTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_methodTable->setSelectionMode(QAbstractItemView::SingleSelection);
    methodLayout->addWidget(m_methodTable);

    // 4. 拟合曲线预览卡片
    auto *chartCard = new QFrame();
    chartCard->setObjectName("CardFrame");
    auto *chartLayout = new QVBoxLayout(chartCard);
    chartLayout->setContentsMargins(14, 12, 14, 12);
    chartLayout->setSpacing(8);

    auto *chartHeader = new QHBoxLayout();
    m_chartModeCombo = new QComboBox();
    m_chartModeCombo->addItems({"氟 (F) 实测值–真值拟合曲线", "氯 (Cl) 实测值–真值拟合曲线"});
    m_fitEquationLabel = new QLabel("等待从实验界面选取标样拟合");
    m_fitEquationLabel->setStyleSheet("font-size: 12px; font-weight: bold; color: #FF6D00;");
    chartHeader->addWidget(m_chartModeCombo);
    chartHeader->addStretch();
    chartHeader->addWidget(m_fitEquationLabel);
    chartLayout->addLayout(chartHeader);

    m_fitChartView = new QChartView();
    m_fitChartView->setRenderHint(QPainter::Antialiasing);
    m_fitChartView->setMinimumHeight(230);
    chartLayout->addWidget(m_fitChartView);

    bottomRow->addWidget(methodCard, 3);
    bottomRow->addWidget(chartCard, 2);
    rootLayout->addLayout(bottomRow, 1);
}

void StandardsMethodsPage::setupChart() {
    m_fitChart = new QChart();
    m_fitChart->setTitle("氟 (F) 标样实测值与真值拟合曲线");
    m_fitChart->setTitleFont(QFont("PingFang SC", 12, QFont::Bold));
    m_fitChart->setMargins(QMargins(4, 4, 4, 4));

    m_scatterSeries = new QScatterSeries();
    m_scatterSeries->setName("实验标样点 (实测, 真值)");
    m_scatterSeries->setMarkerSize(9.0);
    m_scatterSeries->setColor(QColor("#FF6D00"));
    m_scatterSeries->setBorderColor(QColor("#E65100"));

    m_fitLineSeries = new QLineSeries();
    m_fitLineSeries->setName("一次拟合直线");
    m_fitLineSeries->setPen(QPen(QColor("#00897B"), 2.2));

    m_fitChart->addSeries(m_scatterSeries);
    m_fitChart->addSeries(m_fitLineSeries);

    m_axisX = new QValueAxis();
    m_axisX->setTitleText("实验实测值");
    m_axisY = new QValueAxis();
    m_axisY->setTitleText("标样干基真值");

    m_fitChart->addAxis(m_axisX, Qt::AlignBottom);
    m_fitChart->addAxis(m_axisY, Qt::AlignLeft);

    m_scatterSeries->attachAxis(m_axisX);
    m_scatterSeries->attachAxis(m_axisY);
    m_fitLineSeries->attachAxis(m_axisX);
    m_fitLineSeries->attachAxis(m_axisY);

    m_fitChartView->setChart(m_fitChart);
}

void StandardsMethodsPage::initDefaultData() {
    m_isUpdatingTables = true;

    auto &db = DatabaseManager::instance();
    if (db.isOpen()) {
        const auto fList = db.loadFluorineStandards();
        for (const auto &rec : fList) {
            appendFluorineRow(rec.name, rec.dryValue, rec.id);
        }
        const auto clList = db.loadChlorineStandards();
        for (const auto &rec : clList) {
            appendChlorineRow(rec.name, rec.dryValue, rec.id);
        }
        const auto mList = db.loadMethods();
        for (const auto &rec : mList) {
            appendMethodRow(rec.name, rec.fSlope, rec.fIntercept, rec.clSlope, rec.clIntercept, rec.id);
        }
        if (m_methodTable->rowCount() > 0) {
            m_methodTable->selectRow(0);
        }
    } else {
        appendFluorineRow("GBW11121 煤标样-低氟", 48.0);
        appendFluorineRow("GBW11122 煤标样-中氟", 125.0);
        appendFluorineRow("GBW11123 煤标样-高氟", 268.0);

        appendChlorineRow("GBW11125 煤标样-低氯", 0.0320);
        appendChlorineRow("GBW11126 煤标样-中氯", 0.1180);
        appendChlorineRow("GBW11127 煤标样-高氯", 0.2850);

        appendMethodRow("煤炭氟氯标准方法", 1.0185, 0.3500, 1.0218, 0.0003);
        appendMethodRow("矿石精粉通用方法", 1.0000, 0.0000, 1.0000, 0.0000);
        m_methodTable->selectRow(0);
    }

    m_isUpdatingTables = false;
}

void StandardsMethodsPage::appendFluorineRow(const QString &name, double trueDryUgG, int dbId) {
    const int row = m_fStdTable->rowCount();
    m_fStdTable->insertRow(row);

    auto *nameItem = new QTableWidgetItem(name);
    nameItem->setData(Qt::UserRole, dbId);
    auto *trueItem = new QTableWidgetItem(QString::number(trueDryUgG, 'f', 2));
    nameItem->setTextAlignment(Qt::AlignCenter);
    trueItem->setTextAlignment(Qt::AlignCenter);

    m_fStdTable->setItem(row, 0, nameItem);
    m_fStdTable->setItem(row, 1, trueItem);
}

void StandardsMethodsPage::appendChlorineRow(const QString &name, double trueDryPct, int dbId) {
    const int row = m_clStdTable->rowCount();
    m_clStdTable->insertRow(row);

    auto *nameItem = new QTableWidgetItem(name);
    nameItem->setData(Qt::UserRole, dbId);
    auto *trueItem = new QTableWidgetItem(QString::number(trueDryPct, 'f', 4));
    nameItem->setTextAlignment(Qt::AlignCenter);
    trueItem->setTextAlignment(Qt::AlignCenter);

    m_clStdTable->setItem(row, 0, nameItem);
    m_clStdTable->setItem(row, 1, trueItem);
}

void StandardsMethodsPage::appendMethodRow(const QString &name, double fSlope, double fIntercept,
                                           double clSlope, double clIntercept, int dbId) {
    const int row = m_methodTable->rowCount();
    m_methodTable->insertRow(row);

    const QStringList vals = {
        name,
        QString::number(fSlope, 'f', 4),
        QString::number(fIntercept, 'f', 4),
        QString::number(clSlope, 'f', 4),
        QString::number(clIntercept, 'f', 4)
    };
    for (int c = 0; c < vals.size(); ++c) {
        auto *it = new QTableWidgetItem(vals[c]);
        if (c == 0) {
            it->setData(Qt::UserRole, dbId);
        }
        it->setTextAlignment(Qt::AlignCenter);
        m_methodTable->setItem(row, c, it);
    }
}

bool StandardsMethodsPage::findFluorineStandard(const QString &name, double &outDryUgG) const {
    const QString target = name.trimmed();
    for (int r = 0; r < m_fStdTable->rowCount(); ++r) {
        if (m_fStdTable->item(r, 0) && m_fStdTable->item(r, 0)->text().trimmed() == target) {
            bool ok = false;
            const double val = m_fStdTable->item(r, 1)->text().toDouble(&ok);
            if (ok) {
                outDryUgG = val;
                return true;
            }
        }
    }
    return false;
}

bool StandardsMethodsPage::findChlorineStandard(const QString &name, double &outDryPct) const {
    const QString target = name.trimmed();
    for (int r = 0; r < m_clStdTable->rowCount(); ++r) {
        if (m_clStdTable->item(r, 0) && m_clStdTable->item(r, 0)->text().trimmed() == target) {
            bool ok = false;
            const double val = m_clStdTable->item(r, 1)->text().toDouble(&ok);
            if (ok) {
                outDryPct = val;
                return true;
            }
        }
    }
    return false;
}

QStringList StandardsMethodsPage::methodNames() const {
    QStringList list;
    for (int r = 0; r < m_methodTable->rowCount(); ++r) {
        if (m_methodTable->item(r, 0)) {
            list.append(m_methodTable->item(r, 0)->text().trimmed());
        }
    }
    return list;
}

QStringList StandardsMethodsPage::standardNames() const {
    QStringList list;
    for (int r = 0; r < m_fStdTable->rowCount(); ++r) {
        if (auto *it = m_fStdTable->item(r, 0)) {
            const QString n = it->text().trimmed();
            if (!n.isEmpty() && !list.contains(n)) {
                list.append(n);
            }
        }
    }
    for (int r = 0; r < m_clStdTable->rowCount(); ++r) {
        if (auto *it = m_clStdTable->item(r, 0)) {
            const QString n = it->text().trimmed();
            if (!n.isEmpty() && !list.contains(n)) {
                list.append(n);
            }
        }
    }
    return list;
}

AnalysisMethodParams StandardsMethodsPage::methodParams(const QString &name) const {
    AnalysisMethodParams params;
    const QString target = name.trimmed();
    for (int r = 0; r < m_methodTable->rowCount(); ++r) {
        auto *c0 = m_methodTable->item(r, 0);
        auto *c1 = m_methodTable->item(r, 1);
        auto *c2 = m_methodTable->item(r, 2);
        auto *c3 = m_methodTable->item(r, 3);
        auto *c4 = m_methodTable->item(r, 4);
        if (c0 && c1 && c2 && c3 && c4 && c0->text().trimmed() == target) {
            params.name = target;
            params.fSlope = c1->text().toDouble();
            params.fIntercept = c2->text().toDouble();
            params.clSlope = c3->text().toDouble();
            params.clIntercept = c4->text().toDouble();
            params.valid = true;
            return params;
        }
    }
    return params;
}

QString StandardsMethodsPage::selectedMethodName() const {
    int row = m_methodTable->currentRow();
    if (row < 0 && m_methodTable->rowCount() > 0) row = 0;
    if (row >= 0 && m_methodTable->item(row, 0)) {
        return m_methodTable->item(row, 0)->text().trimmed();
    }
    return QString();
}

AnalysisMethodParams StandardsMethodsPage::fitFromExperimentSamples(
    const QString &targetMethodName,
    const QList<QPointF> &fPoints,
    const QList<QPointF> &clPoints) {

    int methodRow = -1;
    for (int r = 0; r < m_methodTable->rowCount(); ++r) {
        if (m_methodTable->item(r, 0) && m_methodTable->item(r, 0)->text().trimmed() == targetMethodName.trimmed()) {
            methodRow = r;
            break;
        }
    }
    if (methodRow < 0) methodRow = m_methodTable->currentRow();
    if (methodRow < 0 && m_methodTable->rowCount() > 0) methodRow = 0;
    if (methodRow < 0) return AnalysisMethodParams();

    m_methodTable->selectRow(methodRow);

    const LinearFitResult fFit = fitLinearRegression(fPoints);
    const LinearFitResult clFit = fitLinearRegression(clPoints);

    m_isUpdatingTables = true;
    if (fFit.valid) {
        m_methodTable->item(methodRow, 1)->setText(QString::number(fFit.slope, 'f', 4));
        m_methodTable->item(methodRow, 2)->setText(QString::number(fFit.intercept, 'f', 4));
        m_lastFittedFPoints = fPoints;
    }
    if (clFit.valid) {
        m_methodTable->item(methodRow, 3)->setText(QString::number(clFit.slope, 'f', 4));
        m_methodTable->item(methodRow, 4)->setText(QString::number(clFit.intercept, 'f', 4));
        m_lastFittedClPoints = clPoints;
    }
    m_isUpdatingTables = false;

    const int dbId = m_methodTable->item(methodRow, 0)->data(Qt::UserRole).toInt();
    if (dbId > 0) {
        DatabaseManager::instance().updateMethod(
            dbId,
            m_methodTable->item(methodRow, 0)->text().trimmed(),
            m_methodTable->item(methodRow, 1)->text().toDouble(),
            m_methodTable->item(methodRow, 2)->text().toDouble(),
            m_methodTable->item(methodRow, 3)->text().toDouble(),
            m_methodTable->item(methodRow, 4)->text().toDouble());
    }

    if (fFit.valid && !clFit.valid) {
        m_chartModeCombo->setCurrentIndex(0);
    } else if (!fFit.valid && clFit.valid) {
        m_chartModeCombo->setCurrentIndex(1);
    }
    updateFitChartPreview();

    return methodParams(m_methodTable->item(methodRow, 0)->text());
}

void StandardsMethodsPage::applyFkCltRecord(const FkCltRecord &record) {
    m_activeFkClt = record;
    if (record.valid) {
        const QString tag = record.isToday ? "当天测试" : "最近测试";
        m_fkCltStatusLabel->setText(
            QString("当前基准：Fk = %1 mV | Clt = %2 mV（%3：%4）")
                .arg(record.fkSlopeMv, 0, 'f', 1)
                .arg(record.cltEndpointMv, 0, 'f', 1)
                .arg(tag, record.testTime));
    } else {
        m_fkCltStatusLabel->setText("当前基准：暂无已完成 Fk+Clt，使用默认 Fk = 58.6 mV | Clt = 245.2 mV");
    }
}

void StandardsMethodsPage::onAddFluorineStandard() {
    QDialog dlg(this);
    dlg.setWindowTitle("新增氟标样");
    dlg.setFixedWidth(340);

    auto *layout = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();
    auto *nameEdit = new QLineEdit();
    nameEdit->setPlaceholderText("例如：GBW11124 煤标样");

    auto *trueSpin = new QDoubleSpinBox();
    trueSpin->setRange(0.01, 100000.0);
    trueSpin->setDecimals(2);
    trueSpin->setValue(100.00);
    trueSpin->setSuffix(" μg/g");

    form->addRow("名称:", nameEdit);
    form->addRow("干基值 (μg/g):", trueSpin);
    layout->addLayout(form);

    auto *btnRow = new QHBoxLayout();
    auto *cancelBtn = new QPushButton("取消");
    cancelBtn->setObjectName("SecondaryBtn");
    auto *okBtn = new QPushButton("确认添加");
    okBtn->setObjectName("PrimaryBtn");
    btnRow->addStretch();
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    layout->addLayout(btnRow);

    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

    if (dlg.exec() == QDialog::Accepted) {
        QString name = nameEdit->text().trimmed();
        if (name.isEmpty()) name = QString("氟标样-%1").arg(m_fStdTable->rowCount() + 1);
        const int dbId = DatabaseManager::instance().addFluorineStandard(name, trueSpin->value());
        if (DatabaseManager::instance().isOpen() && dbId < 0) {
            QMessageBox::warning(this, "添加失败", QString("氟标样「%1」已存在或写入数据库失败！").arg(name));
            return;
        }
        m_isUpdatingTables = true;
        appendFluorineRow(name, trueSpin->value(), dbId);
        m_isUpdatingTables = false;
        emit standardsChanged(standardNames());
    }
}

void StandardsMethodsPage::onDeleteFluorineStandard() {
    const int row = m_fStdTable->currentRow();
    if (row < 0) {
        QMessageBox::information(this, "提示", "请先选中要删除的氟标样行！");
        return;
    }
    if (auto *item = m_fStdTable->item(row, 0)) {
        const int dbId = item->data(Qt::UserRole).toInt();
        if (dbId > 0) {
            DatabaseManager::instance().deleteFluorineStandard(dbId);
        }
    }
    m_fStdTable->removeRow(row);
    emit standardsChanged(standardNames());
}

void StandardsMethodsPage::onAddChlorineStandard() {
    QDialog dlg(this);
    dlg.setWindowTitle("新增氯标样");
    dlg.setFixedWidth(340);

    auto *layout = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();
    auto *nameEdit = new QLineEdit();
    nameEdit->setPlaceholderText("例如：GBW11128 煤标样");

    auto *trueSpin = new QDoubleSpinBox();
    trueSpin->setRange(0.0001, 100.0);
    trueSpin->setDecimals(4);
    trueSpin->setValue(0.1500);
    trueSpin->setSuffix(" %");

    form->addRow("名称:", nameEdit);
    form->addRow("干基值 (%):", trueSpin);
    layout->addLayout(form);

    auto *btnRow = new QHBoxLayout();
    auto *cancelBtn = new QPushButton("取消");
    cancelBtn->setObjectName("SecondaryBtn");
    auto *okBtn = new QPushButton("确认添加");
    okBtn->setObjectName("PrimaryBtn");
    btnRow->addStretch();
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    layout->addLayout(btnRow);

    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

    if (dlg.exec() == QDialog::Accepted) {
        QString name = nameEdit->text().trimmed();
        if (name.isEmpty()) name = QString("氯标样-%1").arg(m_clStdTable->rowCount() + 1);
        const int dbId = DatabaseManager::instance().addChlorineStandard(name, trueSpin->value());
        if (DatabaseManager::instance().isOpen() && dbId < 0) {
            QMessageBox::warning(this, "添加失败", QString("氯标样「%1」已存在或写入数据库失败！").arg(name));
            return;
        }
        m_isUpdatingTables = true;
        appendChlorineRow(name, trueSpin->value(), dbId);
        m_isUpdatingTables = false;
        emit standardsChanged(standardNames());
    }
}

void StandardsMethodsPage::onDeleteChlorineStandard() {
    const int row = m_clStdTable->currentRow();
    if (row < 0) {
        QMessageBox::information(this, "提示", "请先选中要删除的氯标样行！");
        return;
    }
    if (auto *item = m_clStdTable->item(row, 0)) {
        const int dbId = item->data(Qt::UserRole).toInt();
        if (dbId > 0) {
            DatabaseManager::instance().deleteChlorineStandard(dbId);
        }
    }
    m_clStdTable->removeRow(row);
    emit standardsChanged(standardNames());
}

void StandardsMethodsPage::onAddMethod() {
    QDialog dlg(this);
    dlg.setWindowTitle("新增分析方法");
    dlg.setFixedWidth(340);

    auto *layout = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();
    auto *nameEdit = new QLineEdit();
    nameEdit->setPlaceholderText("例如：高氯煤样校准方法");
    form->addRow("方法名称:", nameEdit);
    layout->addLayout(form);

    auto *btnRow = new QHBoxLayout();
    auto *cancelBtn = new QPushButton("取消");
    cancelBtn->setObjectName("SecondaryBtn");
    auto *okBtn = new QPushButton("确认添加");
    okBtn->setObjectName("PrimaryBtn");
    btnRow->addStretch();
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    layout->addLayout(btnRow);

    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

    if (dlg.exec() == QDialog::Accepted) {
        QString name = nameEdit->text().trimmed();
        if (name.isEmpty()) name = QString("自定义方法-%1").arg(m_methodTable->rowCount() + 1);
        const int dbId = DatabaseManager::instance().addMethod(name, 1.0, 0.0, 1.0, 0.0);
        if (DatabaseManager::instance().isOpen() && dbId < 0) {
            QMessageBox::warning(this, "添加失败", QString("方法「%1」已存在或写入数据库失败！").arg(name));
            return;
        }
        m_isUpdatingTables = true;
        appendMethodRow(name, 1.0, 0.0, 1.0, 0.0, dbId);
        m_methodTable->selectRow(m_methodTable->rowCount() - 1);
        m_isUpdatingTables = false;
        emit methodsChanged(methodNames());
    }
}

void StandardsMethodsPage::onDeleteMethod() {
    const int row = m_methodTable->currentRow();
    if (row < 0) {
        QMessageBox::information(this, "提示", "请先选中要删除的方法行！");
        return;
    }
    if (m_methodTable->rowCount() <= 1) {
        QMessageBox::warning(this, "提示", "至少保留一个分析方法！");
        return;
    }
    if (auto *item = m_methodTable->item(row, 0)) {
        const int dbId = item->data(Qt::UserRole).toInt();
        if (dbId > 0) {
            DatabaseManager::instance().deleteMethod(dbId);
        }
    }
    m_methodTable->removeRow(row);
    emit methodsChanged(methodNames());
}

void StandardsMethodsPage::onChartTypeChanged(int) {
    updateFitChartPreview();
}

void StandardsMethodsPage::updateFitChartPreview() {
    const bool isFluorine = (m_chartModeCombo->currentIndex() == 0);
    const QList<QPointF> &pts = isFluorine ? m_lastFittedFPoints : m_lastFittedClPoints;

    m_scatterSeries->clear();
    m_fitLineSeries->clear();

    if (pts.isEmpty()) {
        m_fitEquationLabel->setText("等待从实验界面选取标样拟合");
        m_fitChart->setTitle(isFluorine
                                 ? "氟 (F) 标样实测值与真值拟合曲线"
                                 : "氯 (Cl) 标样实测值与真值拟合曲线");
        return;
    }

    double minX = pts.first().x(), maxX = pts.first().x();
    double minY = pts.first().y(), maxY = pts.first().y();
    for (const QPointF &pt : pts) {
        m_scatterSeries->append(pt);
        minX = std::min(minX, pt.x());
        maxX = std::max(maxX, pt.x());
        minY = std::min(minY, pt.y());
        maxY = std::max(maxY, pt.y());
    }

    const LinearFitResult fit = fitLinearRegression(pts);
    if (fit.valid) {
        const double span = std::max(1e-4, maxX - minX);
        const double x1 = minX - span * 0.1;
        const double x2 = maxX + span * 0.1;
        const double y1 = fit.slope * x1 + fit.intercept;
        const double y2 = fit.slope * x2 + fit.intercept;
        m_fitLineSeries->append(x1, y1);
        m_fitLineSeries->append(x2, y2);
        minY = std::min({minY, y1, y2});
        maxY = std::max({maxY, y1, y2});

        const QString sign = (fit.intercept >= 0.0) ? "+" : "-";
        m_fitEquationLabel->setText(
            QString("y = %1x %2 %3 | R² = %4")
                .arg(fit.slope, 0, 'f', 4)
                .arg(sign)
                .arg(qAbs(fit.intercept), 0, 'f', 4)
                .arg(fit.rSquared, 0, 'f', 4));
    } else {
        m_fitEquationLabel->setText("需至少 2 个不同标样点");
    }

    m_fitChart->setTitle(isFluorine
                             ? "氟 (F) 标样实测值与真值拟合曲线"
                             : "氯 (Cl) 标样实测值与真值拟合曲线");
    m_axisX->setTitleText(isFluorine ? "实验实测值 (μg/g)" : "实验实测值 (%)");
    m_axisY->setTitleText(isFluorine ? "标样干基真值 (μg/g)" : "标样干基真值 (%)");

    const double minSpan = isFluorine ? 1.0 : 0.005;
    ChartAxisHelper::autoScaleAxis(m_axisX, {m_scatterSeries, m_fitLineSeries}, true, 0.12, minSpan, false);
    ChartAxisHelper::autoScaleAxis(m_axisY, {m_scatterSeries, m_fitLineSeries}, false, 0.12, minSpan, false);
}
