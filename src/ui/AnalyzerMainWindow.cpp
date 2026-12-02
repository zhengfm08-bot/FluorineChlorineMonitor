/**
 * @file AnalyzerMainWindow.cpp
 * @brief 智能氟氯元素分析仪上位机主窗口实现
 */

#include "AnalyzerMainWindow.h"
#include "style/AppStyle.h"
#include "ui/pages/CommPage.h"
#include "ui/pages/DebugPage.h"
#include "ui/pages/ExperimentPage.h"
#include "ui/pages/ParamsPage.h"
#include "ui/pages/PlaceholderPage.h"
#include "ui/pages/StandardsMethodsPage.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

AnalyzerMainWindow::AnalyzerMainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_modbusClient(new ModbusClient(this)) {
    setWindowTitle("智能氟氯元素分析仪上位机系统");
    resize(1420, 860);

    // 应用全局样式表
    setStyleSheet(AppStyle::mainStyleSheet());

    setupUi();
    setupConnections();
}

void AnalyzerMainWindow::setupUi() {
    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ================= 1. 左侧菜单导航栏 =================
    auto *sidebar = new QWidget();
    sidebar->setFixedWidth(180);
    sidebar->setStyleSheet("background-color: #FFFFFF;");
    auto *sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->setSpacing(0);

    auto *logoLabel = new QLabel("🧪 氟氯分析仪");
    logoLabel->setFixedHeight(60);
    logoLabel->setAlignment(Qt::AlignCenter);
    logoLabel->setStyleSheet("font-size: 17px; font-weight: bold; color: #FF6D00; border-bottom: 1px solid #EEEEEE;");
    sideLayout->addWidget(logoLabel);

    m_navList = new QListWidget();
    m_navList->addItems({
        "  实验界面",
        "  通讯参数",
        "  参数设置",
        "  硬件调试",
        "  标样和方法",
        "  记录查询"
    });
    m_navList->setCurrentRow(0);
    sideLayout->addWidget(m_navList);

    // ================= 2. 右侧主内容区 =================
    auto *rightContainer = new QWidget();
    auto *rightMainLayout = new QVBoxLayout(rightContainer);
    rightMainLayout->setContentsMargins(0, 0, 0, 0);
    rightMainLayout->setSpacing(0);

    // 实例化各业务子页面
    m_experimentPage = new ExperimentPage(m_modbusClient, this);
    m_commPage = new CommPage(m_modbusClient, this);
    m_paramsPage = new ParamsPage(m_modbusClient, this);
    m_debugPage = new DebugPage(m_modbusClient, this);
    m_standardsMethodsPage = new StandardsMethodsPage(this);

    // 按导航菜单顺序加入堆栈窗口
    m_pageStack = new QStackedWidget();
    m_pageStack->addWidget(m_experimentPage);       // Index 0: 实验界面
    m_pageStack->addWidget(m_commPage);             // Index 1: 通讯参数
    m_pageStack->addWidget(m_paramsPage);           // Index 2: 参数设置
    m_pageStack->addWidget(m_debugPage);            // Index 3: 硬件调试
    m_pageStack->addWidget(m_standardsMethodsPage); // Index 4: 标样和方法
    m_pageStack->addWidget(new PlaceholderPage("历史记录查询", "按日期、样品编号或操作员检索历史测试数据及导出报表", this)); // Index 5

    rightMainLayout->addWidget(m_pageStack, 1);

    rootLayout->addWidget(sidebar);
    rootLayout->addWidget(rightContainer, 1);
}

void AnalyzerMainWindow::setupConnections() {
    // 左侧导航菜单项切换右侧页面
    connect(m_navList, &QListWidget::currentRowChanged, m_pageStack, &QStackedWidget::setCurrentIndex);

    // 仅当切换至【参数设置】界面时才记录温控波形，离开后立即清空波形数据防内存溢出
    connect(m_pageStack, &QStackedWidget::currentChanged, this, [this](int index) {
        m_paramsPage->setPageActive(m_pageStack->widget(index) == m_paramsPage);
    });
    m_paramsPage->setPageActive(m_pageStack->currentWidget() == m_paramsPage);

    // 下位机遥测数据与异常日志广播至主窗口/通讯日志
    connect(m_modbusClient, &ModbusClient::telemetryUpdated,
            this, &AnalyzerMainWindow::onTelemetryUpdated);
    connect(m_modbusClient, &ModbusClient::logMessage,
            m_commPage, &CommPage::appendLog);

    // 参数设置与硬件调试页面生成的指令日志统一同步显示到通讯日志区
    connect(m_paramsPage, &ParamsPage::commLogRequested,
            m_commPage, &CommPage::appendLog);
    connect(m_debugPage, &DebugPage::commLogRequested,
            m_commPage, &CommPage::appendLog);

    // 同步实验界面与“标样和方法”、“参数设置”页面的关联
    m_experimentPage->setStandardsMethodsPage(m_standardsMethodsPage);
    m_experimentPage->setParamsPage(m_paramsPage);
    connect(m_standardsMethodsPage, &StandardsMethodsPage::methodsChanged,
            m_experimentPage, &ExperimentPage::syncMethodChoices);
    connect(m_standardsMethodsPage, &StandardsMethodsPage::standardsChanged,
            m_experimentPage, &ExperimentPage::syncStandardChoices);
    connect(m_experimentPage, &ExperimentPage::fkCltChanged,
            m_standardsMethodsPage, &StandardsMethodsPage::applyFkCltRecord);
    connect(m_standardsMethodsPage, &StandardsMethodsPage::syncFkCltRequested, this, [this]() {
        m_standardsMethodsPage->applyFkCltRecord(m_experimentPage->latestFkCltRecord());
    });
    m_standardsMethodsPage->applyFkCltRecord(m_experimentPage->latestFkCltRecord());
}

void AnalyzerMainWindow::onTelemetryUpdated(const ModbusTelemetry &telemetry) {
    m_modbusSampleTick++;

    // 分发遥测数据到通讯状态、硬件调试、温控曲线和实验状态面板
    m_commPage->updateTelemetry(telemetry);
    m_debugPage->updateTelemetry(telemetry);
    m_paramsPage->updateTelemetry(m_modbusSampleTick, telemetry);
    m_experimentPage->updateTelemetry(
        m_modbusSampleTick,
        telemetry,
        m_paramsPage->syringeTotalVolMl(),
        m_paramsPage->syringeTotalSteps()
    );
}
