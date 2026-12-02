/**
 * @file DebugPage.cpp
 * @brief 【硬件调试】页面实现：基于原理图的阀泵多选联动预设与确认执行控制
 */

#include "DebugPage.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStringList>
#include <QVBoxLayout>

namespace {

struct ValveMeta {
    QString nodeId;
    QString tag;
    QString fullName;
    quint16 bitMask;
    bool isThreeWay;
    QPointF pos;
};

const QList<ValveMeta> &hydroValveMetas() {
    static const QList<ValveMeta> list = {
        {"TEC1_CP1", "CP1",   "冷凝循环泵 CP1 [209.b9]",          ModbusProtocol::Reg209Bit::CondenserCircPump, false, QPointF(112, 175)},
        {"PV1",      "PV1",   "气密性夹管阀1 PV1 [209.b3]",       ModbusProtocol::Reg209Bit::PinchValve1,       false, QPointF(305, 165)},
        {"SV1",      "SV1",   "氧气总阀 SV1 [209.b0]",            ModbusProtocol::Reg209Bit::O2MainValve,       false, QPointF(965, 530)},
        {"SV3",      "SV3",   "2号集液杯推送阀 SV3 [209.b2]",     ModbusProtocol::Reg209Bit::Cup2PushValve,     false, QPointF(485, 445)},
        {"SV2",      "SV2",   "1号集液杯推送阀 SV2 [209.b1]",     ModbusProtocol::Reg209Bit::Cup1PushValve,     false, QPointF(485, 505)},
        {"TWV2",     "TWV2",  "收集切换阀 TWV2 [209.b11]",        ModbusProtocol::Reg209Bit::ThreeWayCupCollect,true,  QPointF(300, 415)},
        {"TWV3",     "TWV3",  "推送切换阀 TWV3 [209.b12]",        ModbusProtocol::Reg209Bit::ThreeWayCupPush,   true,  QPointF(78, 575)},
        {"TWV1",     "TWV1",  "清洗切换阀 TWV1 [209.b10]",        ModbusProtocol::Reg209Bit::ThreeWayCupWash,   true,  QPointF(260, 622)},
        {"DP1",      "DP1",   "集液杯清洗泵 DP1 [209.b7]",        ModbusProtocol::Reg209Bit::CupWashPump,       false, QPointF(260, 658)}
    };
    return list;
}

const QList<ValveMeta> &titraValveMetas() {
    static const QList<ValveMeta> list = {
        {"PV2", "PV2", "滴定池排废阀 PV2 [209.b4]",     ModbusProtocol::Reg209Bit::DrainValve,        false, QPointF(512, 505)},
        {"VP1", "VP1", "真空泵(抽气) VP1 [209.b6]",     ModbusProtocol::Reg209Bit::VacuumPump,        false, QPointF(690, 565)},
        {"PV3", "PV3", "缓冲瓶排气阀 PV3 [209.b5]",     ModbusProtocol::Reg209Bit::BufferVentValve,   false, QPointF(745, 535)},
        {"DP2", "DP2", "滴定池清洗泵 DP2 [209.b8]",     ModbusProtocol::Reg209Bit::TitrationWashPump, false, QPointF(765, 445)}
    };
    return list;
}

const QList<ValveMeta> &allValveMetas() {
    static const QList<ValveMeta> list = hydroValveMetas() + titraValveMetas();
    return list;
}

struct MotorMeta {
    QString nodeId;
    QString tag;
    QString fullName;
    quint16 fwdReg;
    quint16 revReg;
    quint16 spdReg;
    int spdMin;
    int spdMax;
    int spdDefault;
    QString stopCmd;
    quint16 initBit118;
    quint16 inpBit118;
    bool isLidMotor;
};

const QList<MotorMeta> &motorMetas() {
    static const QList<MotorMeta> list = {
        {"STM3", "STM3 X轴",   "X轴步进电机 [222/223/228]", ModbusProtocol::WriteReg::XAxisFwdSteps,  ModbusProtocol::WriteReg::XAxisRevSteps,  ModbusProtocol::WriteReg::XYZAxisSpeed,   100, 2000, 500, "AXIS_X_STOP",  ModbusProtocol::Reg118Bit::XAxisInit,  ModbusProtocol::Reg118Bit::XAxisInPos,  false},
        {"STM4", "STM4 Y轴",   "Y轴步进电机 [224/225/228]", ModbusProtocol::WriteReg::YAxisFwdSteps,  ModbusProtocol::WriteReg::YAxisRevSteps,  ModbusProtocol::WriteReg::XYZAxisSpeed,   100, 2000, 500, "AXIS_Y_STOP",  ModbusProtocol::Reg118Bit::YAxisInit,  ModbusProtocol::Reg118Bit::YAxisInPos,  false},
        {"STM5", "STM5 Z轴",   "Z轴步进电机 [226/227/228]", ModbusProtocol::WriteReg::ZAxisFwdSteps,  ModbusProtocol::WriteReg::ZAxisRevSteps,  ModbusProtocol::WriteReg::XYZAxisSpeed,   100, 2000, 500, "AXIS_Z_STOP",  ModbusProtocol::Reg118Bit::ZAxisInit,  ModbusProtocol::Reg118Bit::ZAxisInPos,  false},
        {"STM2", "STM2 开盖",  "开盖电机 [217/218/219]",    ModbusProtocol::WriteReg::LidMotorFwdSteps,ModbusProtocol::WriteReg::LidMotorRevSteps,ModbusProtocol::WriteReg::LidPusherSpeed, 300, 600,  450, "INJECTOR_STOP",ModbusProtocol::Reg118Bit::LidInit,    ModbusProtocol::Reg118Bit::LidInPos,    true},
        {"STM1", "STM1 送样",  "送样推杆 [220/221/219]",    ModbusProtocol::WriteReg::PusherFwdSteps, ModbusProtocol::WriteReg::PusherRevSteps, ModbusProtocol::WriteReg::LidPusherSpeed, 300, 600,  450, "PUSHER_STOP",  ModbusProtocol::Reg118Bit::PusherInit, ModbusProtocol::Reg118Bit::PusherInPos, false},
        {"PP1",  "PP1 推水泵", "推水蠕动泵 [214/215/216]",  ModbusProtocol::WriteReg::WaterPumpFwdSteps,ModbusProtocol::WriteReg::WaterPumpRevSteps,ModbusProtocol::WriteReg::WaterPumpSpeed,300, 600,  400, "",             0,                                  0,                                   false}
    };
    return list;
}

struct PlungerMeta {
    QString nodeId;
    QString tag;
    QString fullName;
    quint16 regAddr;
    quint16 initBit106;
    quint16 runBit106;
};

const QList<PlungerMeta> &plungerMetas() {
    static const QList<PlungerMeta> list = {
        {"PLP4", "PLP4 NaCl",  "NaCl 溶液柱塞泵 [Reg 203]",      ModbusProtocol::WriteReg::NaClPumpTurns,   ModbusProtocol::Reg106Bit::NaClPumpInit,   ModbusProtocol::Reg106Bit::NaFPumpRun},
        {"PLP1", "PLP1 TISAB", "TISAB 缓冲液柱塞泵 [Reg 200]",   ModbusProtocol::WriteReg::BufferPumpTurns, ModbusProtocol::Reg106Bit::BufferPumpInit, ModbusProtocol::Reg106Bit::BufferPumpRun},
        {"PLP3", "PLP3 H2SO4", "H2SO4 溶液柱塞泵 [Reg 201]",     ModbusProtocol::WriteReg::H2SO4PumpTurns,  ModbusProtocol::Reg106Bit::H2SO4PumpInit,  ModbusProtocol::Reg106Bit::AgNO3SyringeRun},
        {"PLP2", "PLP2 NaF",   "NaF 溶液柱塞泵 [Reg 202]",       ModbusProtocol::WriteReg::NaFPumpTurns,    ModbusProtocol::Reg106Bit::NaFPumpInit,    ModbusProtocol::Reg106Bit::H2SO4PumpRun}
    };
    return list;
}

} // namespace

DebugPage::DebugPage(ModbusClient *client, QWidget *parent)
    : QWidget(parent), m_client(client) {
    setupUi();
    populateHydroNodes();
    populateTitrationNodes();
    refreshAllValveDisplays();
}

quint16 DebugPage::committedValveState() const {
    return (m_client && m_client->isConnected())
               ? m_client->cachedValveState()
               : m_simValveState209;
}

void DebugPage::setupUi() {
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(14, 14, 14, 14);
    rootLayout->setSpacing(10);

    // =========================================================================
    // 1. 顶部工具栏：模块切换、寄存器状态徽章、联动确认执行按钮与全局操作
    // =========================================================================
    auto *topBar = new QFrame();
    topBar->setObjectName("CardFrame");
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(14, 8, 14, 8);
    topLayout->setSpacing(8);

    auto *pageTitle = new QLabel("🔧 原理图交互式硬件调试");
    pageTitle->setStyleSheet("font-size: 15px; font-weight: bold; color: #37474F;");

    m_hydroTabBtn = new QPushButton("🌊 水解模块原理图");
    m_titraTabBtn = new QPushButton("⚗️ 滴定模块原理图");
    m_hydroTabBtn->setCheckable(true);
    m_titraTabBtn->setCheckable(true);
    m_hydroTabBtn->setChecked(true);

    const QString tabBtnStyle =
        "QPushButton { background: #FFFFFF; color: #546E7A; border: 1.5px solid #CFD8DC; "
        "border-radius: 6px; padding: 5px 12px; font-size: 13px; font-weight: bold; }"
        "QPushButton:hover { border-color: #FF6D00; color: #FF6D00; }"
        "QPushButton:checked { background: #FF6D00; color: #FFFFFF; border-color: #FF6D00; }";
    m_hydroTabBtn->setStyleSheet(tabBtnStyle);
    m_titraTabBtn->setStyleSheet(tabBtnStyle);

    auto *tabGroup = new QButtonGroup(this);
    tabGroup->setExclusive(true);
    tabGroup->addButton(m_hydroTabBtn, 0);
    tabGroup->addButton(m_titraTabBtn, 1);

    auto makeBadge = [](const QString &txt) {
        auto *lbl = new QLabel(txt);
        lbl->setStyleSheet("background-color: #ECEFF1; color: #455A64; border: 1px solid #CFD8DC; "
                           "border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: bold;");
        return lbl;
    };
    m_reg106Label = makeBadge("106: 0x0000");
    m_reg118Label = makeBadge("118: 0x0000");
    m_reg209Label = makeBadge("209: 0x0000");

    // 联动确认执行按钮与取消待选按钮
    m_confirmExecBtn = new QPushButton("✅ 确认执行联动");
    m_confirmExecBtn->setCursor(Qt::PointingHandCursor);
    m_confirmExecBtn->setToolTip("将所有已选中/切换的阀和泵一次性统一下发启动");

    m_cancelPendingBtn = new QPushButton("↩ 撤销待选");
    m_cancelPendingBtn->setObjectName("SmallSecondaryBtn");
    m_cancelPendingBtn->setCursor(Qt::PointingHandCursor);
    m_cancelPendingBtn->setToolTip("撤销所有未确认下发的阀和泵选中状态");

    auto *fitBtn     = new QPushButton("适合窗口");
    auto *zoomInBtn  = new QPushButton("放大 +");
    auto *zoomOutBtn = new QPushButton("缩小 -");
    fitBtn->setObjectName("SmallSecondaryBtn");
    zoomInBtn->setObjectName("SmallSecondaryBtn");
    zoomOutBtn->setObjectName("SmallSecondaryBtn");

    auto *refreshSigBtn = new QPushButton("🔄 刷新信号");
    refreshSigBtn->setObjectName("SmallSecondaryBtn");
    auto *stopAllBtn = new QPushButton("⏹ 全部停止 / 复位");
    stopAllBtn->setObjectName("DangerBtn");
    stopAllBtn->setStyleSheet("padding: 5px 12px; font-size: 12px;");

    topLayout->addWidget(pageTitle);
    topLayout->addSpacing(4);
    topLayout->addWidget(m_hydroTabBtn);
    topLayout->addWidget(m_titraTabBtn);
    topLayout->addStretch();
    topLayout->addWidget(m_reg106Label);
    topLayout->addWidget(m_reg118Label);
    topLayout->addWidget(m_reg209Label);
    topLayout->addWidget(m_confirmExecBtn);
    topLayout->addWidget(m_cancelPendingBtn);
    topLayout->addSpacing(4);
    topLayout->addWidget(fitBtn);
    topLayout->addWidget(zoomInBtn);
    topLayout->addWidget(zoomOutBtn);
    topLayout->addWidget(refreshSigBtn);
    topLayout->addWidget(stopAllBtn);
    rootLayout->addWidget(topBar);

    // =========================================================================
    // 2. 中部主区：左侧交互式原理图 + 右侧选中器件控制检查器
    // =========================================================================
    auto *midRow = new QHBoxLayout();
    midRow->setSpacing(12);

    auto *canvasCard = new QFrame();
    canvasCard->setObjectName("CardFrame");
    auto *canvasLayout = new QVBoxLayout(canvasCard);
    canvasLayout->setContentsMargins(6, 6, 6, 6);

    m_canvasStack = new QStackedWidget();
    m_hydroView = new SchematicView(":/schematics/hydro_module.png", this);
    m_titraView = new SchematicView(":/schematics/titration_module.png", this);
    m_canvasStack->addWidget(m_hydroView);
    m_canvasStack->addWidget(m_titraView);
    canvasLayout->addWidget(m_canvasStack);

    // 右侧控制检查器卡片
    auto *inspCard = new QFrame();
    inspCard->setObjectName("CardFrame");
    inspCard->setFixedWidth(325);
    auto *inspLayout = new QVBoxLayout(inspCard);
    inspLayout->setContentsMargins(14, 14, 14, 14);
    inspLayout->setSpacing(8);

    m_inspTitleLabel = new QLabel("原理图器件操作面板");
    m_inspTitleLabel->setStyleSheet("font-size: 15px; font-weight: bold; color: #FF6D00;");
    m_inspTitleLabel->setWordWrap(true);

    m_inspSubLabel = new QLabel("请点击左侧原理图中的阀、泵或器件进行预设与控制");
    m_inspSubLabel->setStyleSheet("font-size: 12px; color: #607D8B;");
    m_inspSubLabel->setWordWrap(true);

    inspLayout->addWidget(m_inspTitleLabel);
    inspLayout->addWidget(m_inspSubLabel);

    auto *divider = new QFrame();
    divider->setFrameShape(QFrame::HLine);
    divider->setStyleSheet("color: #ECEFF1;");
    inspLayout->addWidget(divider);

    m_inspStack = new QStackedWidget();
    setupInspectorPages();
    inspLayout->addWidget(m_inspStack, 1);

    midRow->addWidget(canvasCard, 1);
    midRow->addWidget(inspCard);
    rootLayout->addLayout(midRow, 1);

    // =========================================================================
    // 3. 底部紧凑型调试日志区
    // =========================================================================
    auto *logCard = new QFrame();
    logCard->setObjectName("CardFrame");
    auto *logLayout = new QVBoxLayout(logCard);
    logLayout->setContentsMargins(12, 8, 12, 8);
    logLayout->setSpacing(4);

    auto *logHeader = new QHBoxLayout();
    auto *logTitle = new QLabel("📜 硬件调试指令与信号反馈日志");
    logTitle->setStyleSheet("font-size: 12px; font-weight: bold; color: #37474F;");
    auto *clearLogBtn = new QPushButton("清空日志");
    clearLogBtn->setObjectName("SmallSecondaryBtn");
    logHeader->addWidget(logTitle);
    logHeader->addStretch();
    logHeader->addWidget(clearLogBtn);
    logLayout->addLayout(logHeader);

    m_debugLogEdit = new QPlainTextEdit();
    m_debugLogEdit->setReadOnly(true);
    m_debugLogEdit->setMaximumBlockCount(1500);
    m_debugLogEdit->setFixedHeight(88);
    m_debugLogEdit->setStyleSheet("background-color: #FAFBFC; border: 1px solid #E4E7ED; border-radius: 5px; "
                                  "font-family: Menlo, Monaco, monospace; font-size: 11px; color: #37474F;");
    logLayout->addWidget(m_debugLogEdit);
    connect(clearLogBtn, &QPushButton::clicked, m_debugLogEdit, &QPlainTextEdit::clear);
    rootLayout->addWidget(logCard);

    // =========================================================================
    // 4. 信号连接
    // =========================================================================
    connect(m_hydroTabBtn, &QPushButton::clicked, this, [this]() {
        m_canvasStack->setCurrentIndex(0);
        m_hydroView->fitSchematic();
    });
    connect(m_titraTabBtn, &QPushButton::clicked, this, [this]() {
        m_canvasStack->setCurrentIndex(1);
        m_titraView->fitSchematic();
    });
    connect(fitBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvasStack->currentIndex() == 0) m_hydroView->fitSchematic();
        else m_titraView->fitSchematic();
    });
    connect(zoomInBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvasStack->currentIndex() == 0) m_hydroView->zoomInView();
        else m_titraView->zoomInView();
    });
    connect(zoomOutBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvasStack->currentIndex() == 0) m_hydroView->zoomOutView();
        else m_titraView->zoomOutView();
    });

    connect(m_hydroView, &SchematicView::nodeClicked, this, [this](const QString &id) {
        onSchematicNodeClicked("hydro", id);
    });
    connect(m_titraView, &SchematicView::nodeClicked, this, [this](const QString &id) {
        onSchematicNodeClicked("titra", id);
    });

    connect(m_confirmExecBtn, &QPushButton::clicked, this, &DebugPage::commitPendingLinkage);
    connect(m_cancelPendingBtn, &QPushButton::clicked, this, &DebugPage::cancelPendingLinkage);

    connect(refreshSigBtn, &QPushButton::clicked, this, [this]() {
        if (m_client && m_client->isConnected()) {
            m_client->pollHoldingRegisters();
            appendLog("[Modbus] 已触发保持寄存器 100–127 立即刷新");
        } else {
            sendDebugCommand("QUERY_ALL_SIGNALS", "刷新所有限位开关、传感器与柱塞泵复位信号");
        }
    });

    connect(stopAllBtn, &QPushButton::clicked, this, [this]() {
        m_simValveState209 = 0;
        m_pendingValveState209 = 0;
        m_pendingPlungerActions.clear();
        if (m_client && m_client->isConnected()) {
            m_client->clearAllValveStates();
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::SyringeCmd, 4);
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::HeatingEnable, 0);
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::StartFixedVol, 0);
        }
        refreshAllValveDisplays();
        sendDebugCommand("EMERGENCY_STOP_AND_RESET", "已关闭 209 全部阀态、清空待选队列、暂停注射泵、停止定容与升温");
    });
}

void DebugPage::populateHydroNodes() {
    // 1. 开关阀与循环/清洗泵（单击预选待执行状态，不直接启动）
    for (const auto &v : hydroValveMetas()) {
        m_hydroView->addNode(v.nodeId, v.tag,
                             v.fullName + "（单击选中/切换待执行状态，点【确认执行】统一启动）",
                             v.pos, true);
    }

    // 2. 制冷器 TEC1 与 冷凝温度 PT100-1、水位 LS5
    m_hydroView->addNode("TEC1", "TEC1", "制冷器温度设置 [Reg 247–248]（单击设置目标温度）", QPointF(112, 132));
    m_hydroView->updateNode("TEC1", "设温度", SchematicNodeState::Off);

    m_hydroView->addNode("PT100_1", "PT100-1", "冷凝温度传感器 [Reg 122–123]", QPointF(140, 232));
    m_hydroView->updateNode("PT100_1", "-- ℃", SchematicNodeState::Info);

    m_hydroView->addNode("LS5", "LS5", "冷凝模块通道水位 [Reg 106.b7]", QPointF(165, 270));
    m_hydroView->updateNode("LS5", "无水", SchematicNodeState::Off);

    // 3. 高温炉热电偶 FT1（含手动温控 Reg 230–232）
    m_hydroView->addNode("FT1", "FT1 炉温", "高温炉温度 [Reg 115–116] & 手动温控 [230–232]（单击调试占空比与升温）", QPointF(540, 128));
    m_hydroView->updateNode("FT1", "-- ℃", SchematicNodeState::Info);

    // 4. 三轴进样器 STM3/4/5、夹爪 GRP1、开盖 STM2、送样 STM1
    m_hydroView->addNode("STM3", "STM3 X轴", "X轴电机 [222/223/228] | 限位 [118.b4/b5]", QPointF(965, 50));
    m_hydroView->updateNode("STM3", "待机", SchematicNodeState::Off);

    m_hydroView->addNode("STM4", "STM4 Y轴", "Y轴电机 [224/225/228] | 限位 [118.b6/b7]", QPointF(965, 82));
    m_hydroView->updateNode("STM4", "待机", SchematicNodeState::Off);

    m_hydroView->addNode("STM5", "STM5 Z轴", "Z轴电机 [226/227/228] | 限位 [118.b8/b9]", QPointF(955, 138));
    m_hydroView->updateNode("STM5", "待机", SchematicNodeState::Off);

    m_hydroView->addNode("GRP1", "GRP1 夹爪", "机械夹爪（单击在右侧面板操作开/合）", QPointF(875, 120), false);
    m_hydroView->updateNode("GRP1", "已打开", SchematicNodeState::On);

    m_hydroView->addNode("STM2", "STM2 开盖", "开盖电机 [217/218/219] | 限位 [118.b2/b3]", QPointF(775, 200));
    m_hydroView->updateNode("STM2", "待机", SchematicNodeState::Off);

    m_hydroView->addNode("STM1", "STM1 送样", "送样推杆 [220/221/219] | 限位 [118.b0/b1]", QPointF(945, 190));
    m_hydroView->updateNode("STM1", "待机", SchematicNodeState::Off);

    // 5. 水蒸气通道水位 LS3、推水蠕动泵 PP1
    m_hydroView->addNode("LS3", "LS3", "水蒸气通道水位 [Reg 106.b5]", QPointF(695, 265));
    m_hydroView->updateNode("LS3", "无水", SchematicNodeState::Off);

    m_hydroView->addNode("PP1", "PP1 推水", "推水蠕动泵 [214/215/216]（单击调节步数与速度）", QPointF(695, 305));
    m_hydroView->updateNode("PP1", "待机", SchematicNodeState::Off);

    // 6. 气路流量计 MFM1/2、比例阀 FPV1/2、氧气压力 PT1
    m_hydroView->addNode("MFM2", "MFM2 载气", "载气流量计 [Reg 126–127]", QPointF(885, 272));
    m_hydroView->updateNode("MFM2", "-- mL/m", SchematicNodeState::Info);

    m_hydroView->addNode("FPV2", "FPV2", "载气比例阀设置 [Reg 245–246]（单击设置载气流量）", QPointF(885, 318));
    m_hydroView->updateNode("FPV2", "设流量", SchematicNodeState::Off);

    m_hydroView->addNode("MFM1", "MFM1 氧气", "氧气流量计 [Reg 124–125]", QPointF(995, 272));
    m_hydroView->updateNode("MFM1", "-- mL/m", SchematicNodeState::Info);

    m_hydroView->addNode("FPV1", "FPV1", "氧气比例阀设置 [Reg 243–244]（单击设置氧气流量）", QPointF(995, 318));
    m_hydroView->updateNode("FPV1", "设流量", SchematicNodeState::Off);

    m_hydroView->addNode("PT1", "PT1 氧压", "氧气压力传感器 [Reg 120–121]", QPointF(1022, 502));
    m_hydroView->updateNode("PT1", "-- kPa", SchematicNodeState::Info);

    // 7. 水解通道水位 LS4
    m_hydroView->addNode("LS4", "LS4", "水解模块通道水位 [Reg 106.b6]", QPointF(262, 692));
    m_hydroView->updateNode("LS4", "无水", SchematicNodeState::Off);
}

void DebugPage::populateTitrationNodes() {
    // 1. 开关阀与清洗/真空泵（单击预选待执行状态，不直接启动）
    for (const auto &v : titraValveMetas()) {
        m_titraView->addNode(v.nodeId, v.tag,
                             v.fullName + "（单击选中/切换待执行状态，点【确认执行】统一启动）",
                             v.pos, true);
    }

    // 2. 四路试剂柱塞泵 PLP1–PLP4 与 AgNO3 注射泵 SP1
    m_titraView->addNode("PLP4", "PLP4", "NaCl 柱塞泵 [Reg 203 | 106.b3]（可加入联动待执行队列）",  QPointF(84, 480));
    m_titraView->updateNode("PLP4", "未复位", SchematicNodeState::Off);

    m_titraView->addNode("PLP1", "PLP1", "TISAB 柱塞泵 [Reg 200 | 106.b0]（可加入联动待执行队列）", QPointF(142, 430));
    m_titraView->updateNode("PLP1", "未复位", SchematicNodeState::Off);

    m_titraView->addNode("PLP3", "PLP3", "H2SO4 柱塞泵 [Reg 201 | 106.b2]（可加入联动待执行队列）", QPointF(198, 480));
    m_titraView->updateNode("PLP3", "未复位", SchematicNodeState::Off);

    m_titraView->addNode("SP1",  "SP1",  "AgNO3 注射泵 [210–212 | 108]",     QPointF(252, 430));
    m_titraView->updateNode("SP1",  "0 步",   SchematicNodeState::Off);

    m_titraView->addNode("PLP2", "PLP2", "NaF 柱塞泵 [Reg 202 | 106.b1]（可加入联动待执行队列）",   QPointF(308, 480));
    m_titraView->updateNode("PLP2", "未复位", SchematicNodeState::Off);

    // 3. 电极组、定容超声 LS1、定容蠕动泵 PP2、搅拌电机 BLDC1、水位 LS2
    m_titraView->addNode("ELECTRODE", "F / Cl 电极", "电极切换 [Reg 208] | F/Cl 电压 [101/103]（单击切换电极）", QPointF(492, 212));
    m_titraView->updateNode("ELECTRODE", "断开", SchematicNodeState::Off);

    m_titraView->addNode("LS1", "LS1 定容", "定容超声波 [Reg 109] & 定容启停 [207]", QPointF(585, 240));
    m_titraView->updateNode("LS1", "未定容", SchematicNodeState::Off);

    m_titraView->addNode("BLDC1", "BLDC1 搅拌", "搅拌电机 [Reg 205 | 107]", QPointF(545, 458));
    m_titraView->updateNode("BLDC1", "0 rpm", SchematicNodeState::Off);

    m_titraView->addNode("PP2", "PP2 定容泵", "定容蠕动泵速度 [Reg 204] & 启停 [207]", QPointF(945, 325));
    m_titraView->updateNode("PP2", "定容控制", SchematicNodeState::Off);

    m_titraView->addNode("LS2", "LS2", "滴定模块通道水位 [Reg 106.b4]", QPointF(995, 575));
    m_titraView->updateNode("LS2", "无水", SchematicNodeState::Off);
}

void DebugPage::setupInspectorPages() {
    auto makeBtn = [](const QString &txt, const QString &obj = "SmallSecondaryBtn") {
        auto *b = new QPushButton(txt);
        b->setObjectName(obj);
        return b;
    };

    // Page 0: 默认引导页
    auto *p0 = new QWidget();
    auto *l0 = new QVBoxLayout(p0);
    l0->setContentsMargins(0, 8, 0, 0);
    auto *guide = new QLabel(
        "💡 <b>阀与泵多选联动操作说明</b><br><br>"
        "1. <b>多选预设（点击不直接启动）</b>：<br>"
        "   单击原理图上的任意<b>电磁阀、夹管阀、三通阀、隔膜泵、循环泵、真空泵</b>，仅将其加入<b>待执行（紫色高亮）</b>状态，不会立即动作。<br><br>"
        "2. <b>确认执行统一启动</b>：<br>"
        "   选中多个需要联动的阀和泵后，点击顶部或右侧面板的<b>【✅ 确认执行联动】</b>按钮，系统将一次性打包下发启动。<br><br>"
        "3. <b>柱塞泵 / 电机 / 比例阀 / 温控</b>：<br>"
        "   单击对应器件可在右侧面板设置参数或加入联动待执行队列。"
    );
    guide->setWordWrap(true);
    guide->setStyleSheet("font-size: 12px; color: #546E7A; line-height: 1.5;");
    auto *openLinkageBtn = makeBtn("📋 打开阀与泵联动勾选列表", "SmallPrimaryBtn");
    connect(openLinkageBtn, &QPushButton::clicked, [this]() {
        m_inspTitleLabel->setText("阀与泵多选联动测试");
        m_inspSubLabel->setText("勾选或在原理图点击多个阀/泵后，点击【确认执行】统一下发");
        m_inspStack->setCurrentIndex(1);
    });
    l0->addWidget(guide);
    l0->addSpacing(8);
    l0->addWidget(openLinkageBtn);
    l0->addStretch();
    m_inspStack->addWidget(p0); // 0

    // Page 1: 开关阀 / 泵多选联动控制面板 (Reg 209)
    auto *p1 = new QWidget();
    auto *l1 = new QVBoxLayout(p1);
    l1->setContentsMargins(0, 2, 0, 0);
    l1->setSpacing(6);

    m_valveInfoLabel = new QLabel("请点击原理图或勾选下方阀/泵进行联动预设");
    m_valveInfoLabel->setWordWrap(true);
    m_valveInfoLabel->setStyleSheet("font-size: 12px; font-weight: bold; color: #37474F; "
                                    "background: #F5F7FA; padding: 6px 8px; border-radius: 5px;");
    l1->addWidget(m_valveInfoLabel);

    auto *vBtnRow = new QHBoxLayout();
    m_valveOpenBtn  = makeBtn("预设: 开启 / 2号杯", "SmallPrimaryBtn");
    m_valveCloseBtn = makeBtn("预设: 关闭 / 1号杯");
    vBtnRow->addWidget(m_valveOpenBtn);
    vBtnRow->addWidget(m_valveCloseBtn);
    l1->addLayout(vBtnRow);

    connect(m_valveOpenBtn, &QPushButton::clicked, this, [this]() {
        for (const auto &v : allValveMetas()) {
            if (v.nodeId == m_activeValveNodeId) {
                setPendingValveBit(v.nodeId, v.bitMask, true);
                break;
            }
        }
    });
    connect(m_valveCloseBtn, &QPushButton::clicked, this, [this]() {
        for (const auto &v : allValveMetas()) {
            if (v.nodeId == m_activeValveNodeId) {
                setPendingValveBit(v.nodeId, v.bitMask, false);
                break;
            }
        }
    });

    // 全部阀与泵多选联动勾选区
    auto *listTitle = new QLabel("全部阀与泵联动勾选（勾选后需点确认执行）：");
    listTitle->setStyleSheet("font-size: 11px; font-weight: bold; color: #546E7A;");
    l1->addWidget(listTitle);

    auto *scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background: #FAFBFC; border: 1px solid #CFD8DC; border-radius: 6px; }");

    auto *listContainer = new QWidget();
    auto *listGrid = new QGridLayout(listContainer);
    listGrid->setContentsMargins(6, 6, 6, 6);
    listGrid->setHorizontalSpacing(6);
    listGrid->setVerticalSpacing(4);

    int row = 0;
    auto *hydroHdr = new QLabel("🌊 水解模块阀泵");
    hydroHdr->setStyleSheet("font-size: 11px; font-weight: bold; color: #1976D2;");
    listGrid->addWidget(hydroHdr, row++, 0, 1, 2);

    int col = 0;
    for (const auto &v : hydroValveMetas()) {
        const QString labelTxt = v.isThreeWay ? (v.tag + " (勾=2号杯)") : v.tag;
        auto *cb = new QCheckBox(labelTxt);
        cb->setToolTip(v.fullName);
        cb->setStyleSheet("font-size: 11px; color: #37474F;");
        m_valveCheckBoxes.insert(v.nodeId, cb);
        connect(cb, &QCheckBox::toggled, [this, v](bool checked) {
            setPendingValveBit(v.nodeId, v.bitMask, checked);
        });
        listGrid->addWidget(cb, row, col);
        if (++col >= 2) {
            col = 0;
            ++row;
        }
    }
    if (col != 0) {
        col = 0;
        ++row;
    }

    auto *titraHdr = new QLabel("⚗️ 滴定模块阀泵");
    titraHdr->setStyleSheet("font-size: 11px; font-weight: bold; color: #E65100; margin-top: 4px;");
    listGrid->addWidget(titraHdr, row++, 0, 1, 2);

    for (const auto &v : titraValveMetas()) {
        auto *cb = new QCheckBox(v.tag);
        cb->setToolTip(v.fullName);
        cb->setStyleSheet("font-size: 11px; color: #37474F;");
        m_valveCheckBoxes.insert(v.nodeId, cb);
        connect(cb, &QCheckBox::toggled, [this, v](bool checked) {
            setPendingValveBit(v.nodeId, v.bitMask, checked);
        });
        listGrid->addWidget(cb, row, col);
        if (++col >= 2) {
            col = 0;
            ++row;
        }
    }

    scrollArea->setWidget(listContainer);
    l1->addWidget(scrollArea, 1);

    m_pendingSummaryLabel = new QLabel("当前无待执行更改（与已下发状态一致）");
    m_pendingSummaryLabel->setWordWrap(true);
    m_pendingSummaryLabel->setStyleSheet("font-size: 11px; color: #6A1B9A; background: #F3E5F5; "
                                         "border: 1px solid #CE93D8; border-radius: 5px; padding: 6px;");
    l1->addWidget(m_pendingSummaryLabel);

    auto *execRow = new QHBoxLayout();
    m_inspConfirmBtn = new QPushButton("✅ 确认执行联动下发");
    m_inspConfirmBtn->setCursor(Qt::PointingHandCursor);
    m_inspCancelBtn = makeBtn("↩ 撤销待选");
    execRow->addWidget(m_inspConfirmBtn, 1);
    execRow->addWidget(m_inspCancelBtn);
    l1->addLayout(execRow);

    connect(m_inspConfirmBtn, &QPushButton::clicked, this, &DebugPage::commitPendingLinkage);
    connect(m_inspCancelBtn, &QPushButton::clicked, this, &DebugPage::cancelPendingLinkage);

    m_inspStack->addWidget(p1); // 1

    // Page 2: 步进电机 / 推水蠕动泵 (STM1-5, PP1)
    auto *p2 = new QWidget();
    auto *l2 = new QVBoxLayout(p2);
    l2->setContentsMargins(0, 4, 0, 0);
    l2->setSpacing(10);
    m_motorStatusLabel = new QLabel("限位状态: 待机");
    m_motorStatusLabel->setWordWrap(true);
    m_motorStatusLabel->setStyleSheet("font-size: 12px; color: #37474F; background: #F5F7FA; padding: 8px; border-radius: 6px;");

    auto *mGrid = new QGridLayout();
    m_motorStepsSpin = new QSpinBox();
    m_motorStepsSpin->setRange(1, 65535);
    m_motorStepsSpin->setValue(1000);
    m_motorStepsSpin->setSuffix(" 步");
    m_motorSpeedSpin = new QSpinBox();
    m_motorSpeedSpin->setRange(100, 2000);
    m_motorSpeedSpin->setValue(500);
    auto *mSpdBtn = makeBtn("确认设速度");
    mGrid->addWidget(new QLabel("步数:"), 0, 0);
    mGrid->addWidget(m_motorStepsSpin, 0, 1, 1, 2);
    mGrid->addWidget(new QLabel("速度:"), 1, 0);
    mGrid->addWidget(m_motorSpeedSpin, 1, 1);
    mGrid->addWidget(mSpdBtn, 1, 2);

    auto *mBtnRow = new QHBoxLayout();
    auto *mFwdBtn  = makeBtn("▶ 确认正转", "SmallPrimaryBtn");
    auto *mRevBtn  = makeBtn("◀ 确认反转");
    auto *mStopBtn = makeBtn("⏹ 停止");
    mBtnRow->addWidget(mFwdBtn);
    mBtnRow->addWidget(mRevBtn);
    mBtnRow->addWidget(mStopBtn);

    connect(mSpdBtn, &QPushButton::clicked, [this]() {
        for (const auto &m : motorMetas()) {
            if (m.nodeId == m_activeMotorNodeId) {
                writeModbusReg(m.spdReg, static_cast<quint16>(m_motorSpeedSpin->value()),
                               QString("%1 速度设为 %2").arg(m.tag).arg(m_motorSpeedSpin->value()));
                break;
            }
        }
    });
    connect(mFwdBtn, &QPushButton::clicked, [this]() {
        for (const auto &m : motorMetas()) {
            if (m.nodeId == m_activeMotorNodeId) {
                writeModbusReg(m.fwdReg, static_cast<quint16>(m_motorStepsSpin->value()),
                               QString("%1 正转 %2 步").arg(m.tag).arg(m_motorStepsSpin->value()));
                break;
            }
        }
    });
    connect(mRevBtn, &QPushButton::clicked, [this]() {
        for (const auto &m : motorMetas()) {
            if (m.nodeId == m_activeMotorNodeId) {
                writeModbusReg(m.revReg, static_cast<quint16>(m_motorStepsSpin->value()),
                               QString("%1 反转 %2 步").arg(m.tag).arg(m_motorStepsSpin->value()));
                break;
            }
        }
    });
    connect(mStopBtn, &QPushButton::clicked, [this]() {
        for (const auto &m : motorMetas()) {
            if (m.nodeId == m_activeMotorNodeId) {
                if (!m.stopCmd.isEmpty()) sendDebugCommand(m.stopCmd, m.tag + " 停止");
                else appendLog("[提示] " + m.tag + " 无独立停止指令");
                break;
            }
        }
    });

    l2->addWidget(m_motorStatusLabel);
    l2->addLayout(mGrid);
    l2->addLayout(mBtnRow);
    l2->addStretch();
    m_inspStack->addWidget(p2); // 2

    // Page 3: 夹爪 (GRP1)
    auto *p3 = new QWidget();
    auto *l3 = new QVBoxLayout(p3);
    l3->setContentsMargins(0, 4, 0, 0);
    l3->setSpacing(10);
    auto *gRow = new QHBoxLayout();
    auto *gOpenBtn  = makeBtn("🔓 确认打开夹爪", "SmallPrimaryBtn");
    auto *gCloseBtn = makeBtn("🔒 确认闭合夹爪");
    gRow->addWidget(gOpenBtn);
    gRow->addWidget(gCloseBtn);
    connect(gOpenBtn, &QPushButton::clicked, [this]() {
        m_simGripperOpen = true;
        m_hydroView->updateNode("GRP1", "已打开", SchematicNodeState::On);
        sendDebugCommand("GRIPPER_OPEN", "夹爪打开");
    });
    connect(gCloseBtn, &QPushButton::clicked, [this]() {
        m_simGripperOpen = false;
        m_hydroView->updateNode("GRP1", "已夹紧", SchematicNodeState::Warn);
        sendDebugCommand("GRIPPER_CLOSE", "夹爪闭合");
    });
    l3->addWidget(new QLabel("夹爪控制（请点击下方按钮确认执行）："));
    l3->addLayout(gRow);
    l3->addStretch();
    m_inspStack->addWidget(p3); // 3

    // Page 4: 比例阀流量设置 (FPV1 / FPV2)
    auto *p4 = new QWidget();
    auto *l4 = new QVBoxLayout(p4);
    l4->setContentsMargins(0, 4, 0, 0);
    l4->setSpacing(10);
    m_flowLiveLabel = new QLabel("当前流量: -- mL/min");
    m_flowLiveLabel->setStyleSheet("font-size: 13px; font-weight: bold; color: #1976D2;");
    auto *flowSpin = new QDoubleSpinBox();
    flowSpin->setRange(0.0, 1000.0);
    flowSpin->setDecimals(1);
    flowSpin->setValue(150.0);
    flowSpin->setSuffix(" mL/min");
    auto *flowSetBtn = makeBtn("✅ 确认下发目标流量", "SmallPrimaryBtn");
    connect(flowSetBtn, &QPushButton::clicked, [this, flowSpin]() {
        const bool isO2 = (m_activeFlowNodeId == "FPV1");
        const quint16 reg = isO2 ? ModbusProtocol::WriteReg::O2FlowSetFloat
                                 : ModbusProtocol::WriteReg::CarrierFlowSetFloat;
        const QString name = isO2 ? "氧气比例阀 FPV1 [243]" : "载气比例阀 FPV2 [245]";
        writeModbusFloatReg(reg, static_cast<float>(flowSpin->value()),
                            QString("设置%1流量为 %2 mL/min").arg(name).arg(flowSpin->value(), 0, 'f', 1));
        m_hydroView->updateNode(m_activeFlowNodeId,
                                QString("设:%1").arg(flowSpin->value(), 0, 'f', 0),
                                SchematicNodeState::Warn);
    });
    l4->addWidget(m_flowLiveLabel);
    l4->addWidget(new QLabel("目标流量设定:"));
    l4->addWidget(flowSpin);
    l4->addWidget(flowSetBtn);
    l4->addStretch();
    m_inspStack->addWidget(p4); // 4

    // Page 5: 高温炉手动温控 (FT1: Reg 230–232)
    auto *p5 = new QWidget();
    auto *l5 = new QVBoxLayout(p5);
    l5->setContentsMargins(0, 4, 0, 0);
    l5->setSpacing(10);
    m_ft1LiveLabel = new QLabel("当前炉温: -- ℃ | 占空比: --%");
    m_ft1LiveLabel->setStyleSheet("font-size: 13px; font-weight: bold; color: #E65100;");
    auto *ftGrid = new QGridLayout();
    auto *dutySpin = new QSpinBox();
    dutySpin->setRange(0, 100);
    dutySpin->setValue(30);
    dutySpin->setSuffix(" %");
    auto *dutyBtn = makeBtn("确认下发[230]", "SmallPrimaryBtn");
    auto *freqSpin = new QSpinBox();
    freqSpin->setRange(1, 5000);
    freqSpin->setValue(100);
    freqSpin->setToolTip("默认 ×0.1 Hz");
    auto *freqBtn = makeBtn("确认下发[231]");
    ftGrid->addWidget(new QLabel("占空比:"), 0, 0);
    ftGrid->addWidget(dutySpin, 0, 1);
    ftGrid->addWidget(dutyBtn, 0, 2);
    ftGrid->addWidget(new QLabel("频率(×0.1Hz):"), 1, 0);
    ftGrid->addWidget(freqSpin, 1, 1);
    ftGrid->addWidget(freqBtn, 1, 2);
    auto *heatRow = new QHBoxLayout();
    auto *heatStart = makeBtn("🔥 确认开始升温 [232=1]", "SmallPrimaryBtn");
    auto *heatStop  = makeBtn("❄️ 停止升温 [232=0]");
    heatRow->addWidget(heatStart);
    heatRow->addWidget(heatStop);
    connect(dutyBtn, &QPushButton::clicked, [this, dutySpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::ManualHeatDuty,
                       static_cast<quint16>(dutySpin->value()),
                       QString("手动设置加热占空比 %1%").arg(dutySpin->value()));
    });
    connect(freqBtn, &QPushButton::clicked, [this, freqSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::ManualHeatFreq,
                       static_cast<quint16>(freqSpin->value()),
                       QString("手动设置加热频率=%1 (×0.1 Hz)").arg(freqSpin->value()));
    });
    connect(heatStart, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::HeatingEnable, 1, "开始升温 [232=1]");
    });
    connect(heatStop, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::HeatingEnable, 0, "停止升温 [232=0]");
    });
    l5->addWidget(m_ft1LiveLabel);
    l5->addLayout(ftGrid);
    l5->addLayout(heatRow);
    l5->addStretch();
    m_inspStack->addWidget(p5); // 5

    // Page 6: 制冷器温度设置 (TEC1: Reg 247–248)
    auto *p6 = new QWidget();
    auto *l6 = new QVBoxLayout(p6);
    l6->setContentsMargins(0, 4, 0, 0);
    l6->setSpacing(10);
    m_tec1LiveLabel = new QLabel("当前冷凝温度: -- ℃");
    m_tec1LiveLabel->setStyleSheet("font-size: 13px; font-weight: bold; color: #1976D2;");
    auto *tecSpin = new QDoubleSpinBox();
    tecSpin->setRange(-20.0, 50.0);
    tecSpin->setDecimals(1);
    tecSpin->setValue(4.0);
    tecSpin->setSuffix(" ℃");
    auto *tecBtn = makeBtn("✅ 确认下发制冷温度 [247]", "SmallPrimaryBtn");
    connect(tecBtn, &QPushButton::clicked, [this, tecSpin]() {
        writeModbusFloatReg(ModbusProtocol::WriteReg::CondenserTempSetFloat,
                            static_cast<float>(tecSpin->value()),
                            QString("设置冷凝目标温度为 %1 ℃ [Reg247]").arg(tecSpin->value(), 0, 'f', 1));
        m_hydroView->updateNode("TEC1",
                                QString("设:%1℃").arg(tecSpin->value(), 0, 'f', 1),
                                SchematicNodeState::Warn);
    });
    l6->addWidget(m_tec1LiveLabel);
    l6->addWidget(new QLabel("目标冷凝温度:"));
    l6->addWidget(tecSpin);
    l6->addWidget(tecBtn);
    l6->addStretch();
    m_inspStack->addWidget(p6); // 6

    // Page 7: 四路柱塞泵 (PLP1-PLP4: Reg 200-203，支持加入多泵/阀联动待执行队列)
    auto *p7 = new QWidget();
    auto *l7 = new QVBoxLayout(p7);
    l7->setContentsMargins(0, 4, 0, 0);
    l7->setSpacing(10);
    m_plungerStatusLabel = new QLabel("复位信号: --");
    m_plungerStatusLabel->setWordWrap(true);
    m_plungerStatusLabel->setStyleSheet("font-size: 12px; color: #37474F; background: #F5F7FA; padding: 8px; border-radius: 6px;");
    m_plungerTurnsSpin = new QSpinBox();
    m_plungerTurnsSpin->setRange(1, 100);
    m_plungerTurnsSpin->setValue(1);
    m_plungerTurnsSpin->setSuffix(" 圈 (1圈=200μL)");

    auto *pStageRow = new QHBoxLayout();
    auto *pStageRunBtn  = makeBtn("➕ 加入待执行(进液)", "SmallPrimaryBtn");
    auto *pStageInitBtn = makeBtn("➕ 加入待执行(复位)");
    pStageRow->addWidget(pStageRunBtn);
    pStageRow->addWidget(pStageInitBtn);

    auto *pUnstageBtn = makeBtn("↩ 移除此柱塞泵待选");
    m_plungerConfirmBtn = new QPushButton("✅ 确认执行全部待选阀泵");
    m_plungerConfirmBtn->setCursor(Qt::PointingHandCursor);

    connect(pStageRunBtn, &QPushButton::clicked, [this]() {
        if (m_activePlungerNodeId.isEmpty()) return;
        const quint16 t = static_cast<quint16>(m_plungerTurnsSpin->value());
        m_pendingPlungerActions.insert(m_activePlungerNodeId, t);
        refreshAllValveDisplays();
    });
    connect(pStageInitBtn, &QPushButton::clicked, [this]() {
        if (m_activePlungerNodeId.isEmpty()) return;
        m_pendingPlungerActions.insert(m_activePlungerNodeId, ModbusProtocol::WriteReg::PumpResetValue);
        refreshAllValveDisplays();
    });
    connect(pUnstageBtn, &QPushButton::clicked, [this]() {
        if (m_activePlungerNodeId.isEmpty()) return;
        m_pendingPlungerActions.remove(m_activePlungerNodeId);
        refreshAllValveDisplays();
    });
    connect(m_plungerConfirmBtn, &QPushButton::clicked, this, &DebugPage::commitPendingLinkage);

    l7->addWidget(m_plungerStatusLabel);
    l7->addWidget(new QLabel("进液圈数预设:"));
    l7->addWidget(m_plungerTurnsSpin);
    l7->addLayout(pStageRow);
    l7->addWidget(pUnstageBtn);
    l7->addSpacing(4);
    l7->addWidget(m_plungerConfirmBtn);
    l7->addStretch();
    m_inspStack->addWidget(p7); // 7

    // Page 8: AgNO3 注射泵 (SP1: Reg 210–212)
    auto *p8 = new QWidget();
    auto *l8 = new QVBoxLayout(p8);
    l8->setContentsMargins(0, 4, 0, 0);
    l8->setSpacing(8);
    m_syrLiveLabel = new QLabel("当前活塞位置 [108]: 0 步");
    m_syrLiveLabel->setStyleSheet("font-size: 12px; font-weight: bold; color: #1976D2;");
    auto *sCmdGrid = new QGridLayout();
    auto *sLeft  = makeBtn("确认左初始化(1)");
    auto *sRight = makeBtn("确认右初始化(2)");
    auto *sFill  = makeBtn("确认抽满(3)", "SmallPrimaryBtn");
    auto *sPause = makeBtn("暂停(4)");
    auto *sQuery = makeBtn("查位置(5)");
    sCmdGrid->addWidget(sLeft, 0, 0);
    sCmdGrid->addWidget(sRight, 0, 1);
    sCmdGrid->addWidget(sFill, 1, 0);
    sCmdGrid->addWidget(sPause, 1, 1);
    sCmdGrid->addWidget(sQuery, 2, 0, 1, 2);

    auto *sStepSpin = new QSpinBox();
    sStepSpin->setRange(1, 65535);
    sStepSpin->setValue(500);
    sStepSpin->setSuffix(" 步");
    auto *sStepRow = new QHBoxLayout();
    auto *sPush = makeBtn("✅ 确认推进 [211]", "SmallPrimaryBtn");
    auto *sDraw = makeBtn("✅ 确认抽取 [212]", "SmallPrimaryBtn");
    sStepRow->addWidget(sPush);
    sStepRow->addWidget(sDraw);

    connect(sLeft,  &QPushButton::clicked, [this]() { writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 1, "注射泵左初始化 [210=1]"); });
    connect(sRight, &QPushButton::clicked, [this]() { writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 2, "注射泵右初始化 [210=2]"); });
    connect(sFill,  &QPushButton::clicked, [this]() { writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 3, "注射泵抽满 [210=3]"); });
    connect(sPause, &QPushButton::clicked, [this]() { writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 4, "注射泵暂停 [210=4]"); });
    connect(sQuery, &QPushButton::clicked, [this]() { writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 5, "查询注射泵当前位置 [210=5]"); });
    connect(sPush,  &QPushButton::clicked, [this, sStepSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::SyringePushSteps, static_cast<quint16>(sStepSpin->value()),
                       QString("注射泵推进 %1 步 [211]").arg(sStepSpin->value()));
    });
    connect(sDraw,  &QPushButton::clicked, [this, sStepSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::SyringeDrawSteps, static_cast<quint16>(sStepSpin->value()),
                       QString("注射泵抽取 %1 步 [212]").arg(sStepSpin->value()));
    });

    l8->addWidget(m_syrLiveLabel);
    l8->addLayout(sCmdGrid);
    l8->addWidget(new QLabel("步数控制:"));
    l8->addWidget(sStepSpin);
    l8->addLayout(sStepRow);
    l8->addStretch();
    m_inspStack->addWidget(p8); // 8

    // Page 9: 定容控制 (LS1 / PP2: Reg 204, 207)
    auto *p9 = new QWidget();
    auto *l9 = new QVBoxLayout(p9);
    l9->setContentsMargins(0, 4, 0, 0);
    l9->setSpacing(10);
    m_fixedVolLiveLabel = new QLabel("定容超声 [109]: 未到液位");
    m_fixedVolLiveLabel->setStyleSheet("font-size: 13px; font-weight: bold; color: #37474F;");
    auto *fvSpdSpin = new QSpinBox();
    fvSpdSpin->setRange(300, 600);
    fvSpdSpin->setValue(450);
    fvSpdSpin->setSuffix(" rpm");
    auto *fvSpdBtn = makeBtn("确认设置定容泵速 [204]");
    auto *fvBtnRow = new QHBoxLayout();
    auto *fvStart = makeBtn("▶ 确认开始定容 [207=1]", "SmallPrimaryBtn");
    auto *fvStop  = makeBtn("⏹ 停止定容 [207=0]");
    fvBtnRow->addWidget(fvStart);
    fvBtnRow->addWidget(fvStop);
    connect(fvSpdBtn, &QPushButton::clicked, [this, fvSpdSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::FixedVolPumpSpeed, static_cast<quint16>(fvSpdSpin->value()),
                       QString("设置定容蠕动泵速度 %1 rpm [204]").arg(fvSpdSpin->value()));
    });
    connect(fvStart, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::StartFixedVol, 1, "开始定容 [207=1]");
    });
    connect(fvStop, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::StartFixedVol, 0, "停止定容 [207=0]");
    });
    l9->addWidget(m_fixedVolLiveLabel);
    l9->addWidget(new QLabel("定容蠕动泵速度 (300–600):"));
    l9->addWidget(fvSpdSpin);
    l9->addWidget(fvSpdBtn);
    l9->addLayout(fvBtnRow);
    l9->addStretch();
    m_inspStack->addWidget(p9); // 9

    // Page 10: 搅拌电机 (BLDC1: Reg 205)
    auto *p10 = new QWidget();
    auto *l10 = new QVBoxLayout(p10);
    l10->setContentsMargins(0, 4, 0, 0);
    l10->setSpacing(10);
    m_stirLiveLabel = new QLabel("当前转速 [107]: 0 rpm");
    m_stirLiveLabel->setStyleSheet("font-size: 13px; font-weight: bold; color: #1976D2;");
    auto *stirSpin = new QSpinBox();
    stirSpin->setRange(0, 1000);
    stirSpin->setValue(600);
    stirSpin->setSuffix(" rpm");
    auto *stirSetBtn = makeBtn("✅ 确认下发转速 [205]", "SmallPrimaryBtn");
    auto *stirStopBtn = makeBtn("⏹ 停止搅拌 [205=0]");
    connect(stirSetBtn, &QPushButton::clicked, [this, stirSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::StirrerSetRpm, static_cast<quint16>(stirSpin->value()),
                       QString("设置搅拌电机转速 %1 rpm [205]").arg(stirSpin->value()));
    });
    connect(stirStopBtn, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::StirrerSetRpm, 0, "停止搅拌电机 [205=0]");
    });
    l10->addWidget(m_stirLiveLabel);
    l10->addWidget(new QLabel("目标转速 (300–1000 rpm):"));
    l10->addWidget(stirSpin);
    l10->addWidget(stirSetBtn);
    l10->addWidget(stirStopBtn);
    l10->addStretch();
    m_inspStack->addWidget(p10); // 10

    // Page 11: 电极切换 (ELECTRODE: Reg 208)
    auto *p11 = new QWidget();
    auto *l11 = new QVBoxLayout(p11);
    l11->setContentsMargins(0, 4, 0, 0);
    l11->setSpacing(10);
    m_elecLiveLabel = new QLabel("F电极: -- mV | Cl电极: -- mV");
    m_elecLiveLabel->setStyleSheet("font-size: 12px; font-weight: bold; color: #1976D2;");
    auto *eOff = makeBtn("0: 两个电极均断开");
    auto *eF   = makeBtn("1: 确认切换至 F 电极", "SmallPrimaryBtn");
    auto *eCl  = makeBtn("2: 确认切换至 CL 电极", "SmallPrimaryBtn");
    connect(eOff, &QPushButton::clicked, [this]() {
        m_selectedElectrode = 0;
        m_titraView->updateNode("ELECTRODE", "断开", SchematicNodeState::Off);
        writeModbusReg(ModbusProtocol::WriteReg::ElectrodeSwitch, 0, "电极切换 -> 0: 全断开");
    });
    connect(eF, &QPushButton::clicked, [this]() {
        m_selectedElectrode = 1;
        m_titraView->updateNode("ELECTRODE", QString("F:%1mV").arg(m_lastTelemetry.fVoltageMv, 0, 'f', 1), SchematicNodeState::On);
        writeModbusReg(ModbusProtocol::WriteReg::ElectrodeSwitch, 1, "电极切换 -> 1: F 电极");
    });
    connect(eCl, &QPushButton::clicked, [this]() {
        m_selectedElectrode = 2;
        m_titraView->updateNode("ELECTRODE", QString("Cl:%1mV").arg(m_lastTelemetry.clVoltageMv, 0, 'f', 1), SchematicNodeState::Warn);
        writeModbusReg(ModbusProtocol::WriteReg::ElectrodeSwitch, 2, "电极切换 -> 2: CL 电极");
    });
    l11->addWidget(m_elecLiveLabel);
    l11->addWidget(eOff);
    l11->addWidget(eF);
    l11->addWidget(eCl);
    l11->addStretch();
    m_inspStack->addWidget(p11); // 11

    // Page 12: 只读传感器信息页
    auto *p12 = new QWidget();
    auto *l12 = new QVBoxLayout(p12);
    l12->setContentsMargins(0, 4, 0, 0);
    l12->setSpacing(10);
    m_sensorLiveLabel = new QLabel("--");
    m_sensorLiveLabel->setWordWrap(true);
    m_sensorLiveLabel->setStyleSheet("font-size: 13px; color: #37474F; background: #F5F7FA; padding: 10px; border-radius: 6px;");
    l12->addWidget(m_sensorLiveLabel);
    l12->addStretch();
    m_inspStack->addWidget(p12); // 12
}

void DebugPage::setPendingValveBit(const QString &nodeId, quint16 bitMask, bool open) {
    if (open) {
        m_pendingValveState209 |= bitMask;
    } else {
        m_pendingValveState209 &= static_cast<quint16>(~bitMask);
    }
    m_activeValveNodeId = nodeId;
    refreshAllValveDisplays();
}

void DebugPage::onSchematicNodeClicked(const QString &moduleKey, const QString &nodeId) {
    m_selectedNodeId = nodeId;
    m_hydroView->setSelectedNode(moduleKey == "hydro" ? nodeId : QString());
    m_titraView->setSelectedNode(moduleKey == "titra" ? nodeId : QString());

    // 1. 开关阀与泵（Reg 209）：单击仅切换“待执行（预设）”状态，绝不直接下发启动
    for (const auto &v : allValveMetas()) {
        if (v.nodeId == nodeId) {
            m_activeValveNodeId = nodeId;
            const bool nextOpen = ((m_pendingValveState209 & v.bitMask) == 0);
            setPendingValveBit(v.nodeId, v.bitMask, nextOpen);

            m_inspTitleLabel->setText(v.tag + "（联动预设）");
            m_inspSubLabel->setText(v.fullName);
            m_valveOpenBtn->setText(v.isThreeWay ? "预设: 切2号杯 (置1)" : "预设: 开启 (置1)");
            m_valveCloseBtn->setText(v.isThreeWay ? "预设: 切1号杯 (清0)" : "预设: 关闭 (清0)");
            m_inspStack->setCurrentIndex(1);
            return;
        }
    }

    // 2. 夹爪 GRP1：单击仅打开右侧确认面板，不直接动作
    if (nodeId == "GRP1") {
        m_inspTitleLabel->setText("GRP1 夹爪");
        m_inspSubLabel->setText("进样机械夹爪控制（需在下方点击确认按钮执行）");
        m_inspStack->setCurrentIndex(3);
        return;
    }

    // 3. 步进电机 / 推水蠕动泵
    for (const auto &m : motorMetas()) {
        if (m.nodeId == nodeId) {
            m_activeMotorNodeId = nodeId;
            m_inspTitleLabel->setText(m.tag);
            m_inspSubLabel->setText(m.fullName);
            m_motorSpeedSpin->setRange(m.spdMin, m.spdMax);
            m_motorSpeedSpin->setValue(m.spdDefault);

            if (m.initBit118 != 0) {
                const bool initOn = (m_lastTelemetry.motorPosWord & m.initBit118) != 0;
                const bool inpOn  = (m_lastTelemetry.motorPosWord & m.inpBit118) != 0;
                m_motorStatusLabel->setText(QString("原点/打开限位: %1 | 到位/关闭限位: %2")
                                                .arg(initOn ? "触发" : "未触发",
                                                     inpOn ? "触发" : "未触发"));
            } else {
                m_motorStatusLabel->setText("步进蠕动泵（无位置限位信号）");
            }
            m_inspStack->setCurrentIndex(2);
            return;
        }
    }

    // 4. 比例阀 FPV1 / FPV2
    if (nodeId == "FPV1" || nodeId == "FPV2") {
        m_activeFlowNodeId = nodeId;
        const bool isO2 = (nodeId == "FPV1");
        m_inspTitleLabel->setText(isO2 ? "FPV1 氧气比例阀" : "FPV2 载气比例阀");
        m_inspSubLabel->setText(isO2 ? "Reg 243–244 (float, mL/min)" : "Reg 245–246 (float, mL/min)");
        const double curFlow = isO2 ? m_lastTelemetry.o2FlowMlMin : m_lastTelemetry.carrierFlowMlMin;
        m_flowLiveLabel->setText(QString("当前实测流量: %1 mL/min").arg(curFlow, 0, 'f', 1));
        m_inspStack->setCurrentIndex(4);
        return;
    }

    // 5. 高温炉 FT1
    if (nodeId == "FT1") {
        m_inspTitleLabel->setText("FT1 高温炉温控");
        m_inspSubLabel->setText("当前炉温 [115–116] & 手动占空比/升温 [230–232]");
        m_ft1LiveLabel->setText(QString("当前炉温: %1 ℃ | 占空比: %2%")
                                    .arg(m_lastTelemetry.furnaceTempC, 0, 'f', 1)
                                    .arg(m_lastTelemetry.heatDutyPct));
        m_inspStack->setCurrentIndex(5);
        return;
    }

    // 6. 制冷器 TEC1
    if (nodeId == "TEC1") {
        m_inspTitleLabel->setText("TEC1 半导体制冷器");
        m_inspSubLabel->setText("冷凝目标温度设置 [Reg 247–248]");
        m_tec1LiveLabel->setText(QString("当前冷凝温度: %1 ℃").arg(m_lastTelemetry.condenserTempC, 0, 'f', 1));
        m_inspStack->setCurrentIndex(6);
        return;
    }

    // 7. 四路柱塞泵 PLP1–PLP4
    for (const auto &pm : plungerMetas()) {
        if (pm.nodeId == nodeId) {
            m_activePlungerNodeId = nodeId;
            m_inspTitleLabel->setText(pm.tag);
            m_inspSubLabel->setText(pm.fullName);
            refreshAllValveDisplays();
            m_inspStack->setCurrentIndex(7);
            return;
        }
    }

    // 8. AgNO3 注射泵 SP1
    if (nodeId == "SP1") {
        m_inspTitleLabel->setText("SP1 AgNO3 注射泵");
        m_inspSubLabel->setText("初始化/抽满/查询 [210] & 推进/抽取 [211/212]");
        m_syrLiveLabel->setText(QString("当前活塞位置 [108]: %1 步").arg(m_lastTelemetry.syringeSteps));
        m_inspStack->setCurrentIndex(8);
        return;
    }

    // 9. 定容控制 LS1 / PP2
    if (nodeId == "LS1" || nodeId == "PP2") {
        m_inspTitleLabel->setText(nodeId == "LS1" ? "LS1 定容超声波传感器" : "PP2 定容蠕动泵");
        m_inspSubLabel->setText("定容泵速 [204] / 启停 [207] / 状态 [109]");
        m_fixedVolLiveLabel->setText(QString("定容超声 [109]: %1")
                                         .arg(m_lastTelemetry.fixedVolDone ? "定容完成 (1)" : "未到液位 (0)"));
        m_inspStack->setCurrentIndex(9);
        return;
    }

    // 10. 搅拌电机 BLDC1
    if (nodeId == "BLDC1") {
        m_inspTitleLabel->setText("BLDC1 搅拌电机");
        m_inspSubLabel->setText("转速设定 [205] & 实时转速 [107]");
        m_stirLiveLabel->setText(QString("当前转速 [107]: %1 rpm").arg(m_lastTelemetry.stirrerRpm));
        m_inspStack->setCurrentIndex(10);
        return;
    }

    // 11. 电极切换 ELECTRODE
    if (nodeId == "ELECTRODE") {
        m_inspTitleLabel->setText("F / Cl 离子电极切换");
        m_inspSubLabel->setText("电极继电器切换 [Reg 208] & 实时电位 [101/103]");
        m_elecLiveLabel->setText(QString("F电极: %1 mV | Cl电极: %2 mV")
                                     .arg(m_lastTelemetry.fVoltageMv, 0, 'f', 2)
                                     .arg(m_lastTelemetry.clVoltageMv, 0, 'f', 2));
        m_inspStack->setCurrentIndex(11);
        return;
    }

    // 12. 只读传感器 (PT1, PT100_1, MFM1, MFM2, LS2-LS5)
    m_inspTitleLabel->setText(nodeId + " 传感器");
    m_inspSubLabel->setText("只读遥测信号（由下位机定时上报）");
    QString detail;
    if (nodeId == "PT1") {
        detail = QString("氧气压力 [Reg 120–121]: %1 kPa").arg(m_lastTelemetry.o2PressureKpa, 0, 'f', 2);
    } else if (nodeId == "PT100_1") {
        detail = QString("冷凝温度 [Reg 122–123]: %1 ℃").arg(m_lastTelemetry.condenserTempC, 0, 'f', 1);
    } else if (nodeId == "MFM1") {
        detail = QString("氧气流量 [Reg 124–125]: %1 mL/min").arg(m_lastTelemetry.o2FlowMlMin, 0, 'f', 1);
    } else if (nodeId == "MFM2") {
        detail = QString("载气流量 [Reg 126–127]: %1 mL/min").arg(m_lastTelemetry.carrierFlowMlMin, 0, 'f', 1);
    } else if (nodeId == "LS2") {
        detail = QString("滴定通道水位 [106.b4]: %1").arg((m_lastTelemetry.signalWord & ModbusProtocol::Reg106Bit::TitrationWater) ? "有水" : "无水");
    } else if (nodeId == "LS3") {
        detail = QString("水蒸气通道水位 [106.b5]: %1").arg((m_lastTelemetry.signalWord & ModbusProtocol::Reg106Bit::SteamWater) ? "有水" : "无水");
    } else if (nodeId == "LS4") {
        detail = QString("水解通道水位 [106.b6]: %1").arg((m_lastTelemetry.signalWord & ModbusProtocol::Reg106Bit::HydroWater) ? "有水" : "无水");
    } else if (nodeId == "LS5") {
        detail = QString("冷凝通道水位 [106.b7]: %1").arg((m_lastTelemetry.signalWord & ModbusProtocol::Reg106Bit::CondenserWater) ? "有水" : "无水");
    }
    m_sensorLiveLabel->setText(detail);
    m_inspStack->setCurrentIndex(12);
}

void DebugPage::refreshValveNodeDisplay(const QString &nodeId, quint16 bitMask) {
    const quint16 committed = committedValveState();
    const bool committedOn  = (committed & bitMask) != 0;
    const bool pendingOn    = (m_pendingValveState209 & bitMask) != 0;
    const bool isChanged    = (committedOn != pendingOn);

    for (const auto &v : hydroValveMetas()) {
        if (v.nodeId == nodeId) {
            if (isChanged) {
                const QString txt = v.isThreeWay ? (pendingOn ? "待2号杯●" : "待1号杯●")
                                                 : (pendingOn ? "待开启●" : "待关闭●");
                m_hydroView->updateNode(nodeId, txt, SchematicNodeState::Pending);
            } else if (v.isThreeWay) {
                m_hydroView->updateNode(nodeId, committedOn ? "2号杯" : "1号杯",
                                        committedOn ? SchematicNodeState::Warn : SchematicNodeState::On);
            } else {
                m_hydroView->updateNode(nodeId, committedOn ? "开启" : "关闭",
                                        committedOn ? SchematicNodeState::On : SchematicNodeState::Off);
            }
            return;
        }
    }
    for (const auto &v : titraValveMetas()) {
        if (v.nodeId == nodeId) {
            if (isChanged) {
                m_titraView->updateNode(nodeId, pendingOn ? "待开启●" : "待关闭●",
                                        SchematicNodeState::Pending);
            } else {
                m_titraView->updateNode(nodeId, committedOn ? "开启" : "关闭",
                                        committedOn ? SchematicNodeState::On : SchematicNodeState::Off);
            }
            return;
        }
    }
}

void DebugPage::refreshAllValveDisplays() {
    const quint16 committed = committedValveState();
    QStringList changedItems;

    // 1. 刷新全部 Reg 209 阀与泵节点及复选框
    for (const auto &v : allValveMetas()) {
        refreshValveNodeDisplay(v.nodeId, v.bitMask);

        const bool committedOn = (committed & v.bitMask) != 0;
        const bool pendingOn   = (m_pendingValveState209 & v.bitMask) != 0;

        if (auto *cb = m_valveCheckBoxes.value(v.nodeId, nullptr)) {
            QSignalBlocker blocker(cb);
            cb->setChecked(pendingOn);
            const QString targetStyle = (committedOn != pendingOn)
                                            ? QStringLiteral("font-size: 11px; font-weight: bold; color: #7B1FA2;")
                                            : QStringLiteral("font-size: 11px; color: #37474F;");
            if (cb->styleSheet() != targetStyle) {
                cb->setStyleSheet(targetStyle);
            }
        }

        if (committedOn != pendingOn) {
            const QString targetTxt = v.isThreeWay ? (pendingOn ? "2号杯" : "1号杯")
                                                   : (pendingOn ? "开启" : "关闭");
            changedItems.append(QString("%1➔%2").arg(v.tag, targetTxt));
        }

        if (v.nodeId == m_activeValveNodeId && m_valveInfoLabel) {
            const QString curTxt = v.isThreeWay ? (committedOn ? "2号杯" : "1号杯")
                                                : (committedOn ? "开启" : "关闭");
            const QString pendTxt = v.isThreeWay ? (pendingOn ? "2号杯" : "1号杯")
                                                 : (pendingOn ? "开启" : "关闭");
            if (committedOn != pendingOn) {
                m_valveInfoLabel->setText(QString("当前器件: %1 | 已下发: %2 ➔ 待执行: %3")
                                              .arg(v.tag, curTxt, pendTxt));
            } else {
                m_valveInfoLabel->setText(QString("当前器件: %1 | 当前状态: %2（未变更）")
                                              .arg(v.tag, curTxt));
            }
        }
    }

    // 2. 刷新四路柱塞泵节点（若处于联动待执行队列中则显示紫色待执行徽章）
    for (const auto &pm : plungerMetas()) {
        if (m_pendingPlungerActions.contains(pm.nodeId)) {
            const quint16 act = m_pendingPlungerActions.value(pm.nodeId);
            const QString badgeTxt = (act == ModbusProtocol::WriteReg::PumpResetValue)
                                         ? "待复位●"
                                         : QString("待进%1圈●").arg(act);
            m_titraView->updateNode(pm.nodeId, badgeTxt, SchematicNodeState::Pending);
            changedItems.append(QString("%1➔%2").arg(pm.tag,
                                                     act == ModbusProtocol::WriteReg::PumpResetValue
                                                         ? "复位"
                                                         : QString("%1圈").arg(act)));
        } else {
            const bool isInit = (m_lastTelemetry.signalWord & pm.initBit106) != 0;
            const bool isRun  = (m_lastTelemetry.signalWord & pm.runBit106) != 0;
            if (isRun) m_titraView->updateNode(pm.nodeId, "运行中", SchematicNodeState::Warn);
            else if (isInit) m_titraView->updateNode(pm.nodeId, "已复位", SchematicNodeState::On);
            else m_titraView->updateNode(pm.nodeId, "未复位", SchematicNodeState::Off);
        }

        if (pm.nodeId == m_activePlungerNodeId && m_plungerStatusLabel) {
            const bool isInit = (m_lastTelemetry.signalWord & pm.initBit106) != 0;
            const bool isRun  = (m_lastTelemetry.signalWord & pm.runBit106) != 0;
            QString statusStr = QString("复位信号 [106]: %1 | 运行状态: %2")
                                    .arg(isInit ? "已复位" : "未复位",
                                         isRun ? "运行中" : "空闲");
            if (m_pendingPlungerActions.contains(pm.nodeId)) {
                const quint16 act = m_pendingPlungerActions.value(pm.nodeId);
                statusStr += QString(" | ⏳ 待确认执行: %1")
                                 .arg(act == ModbusProtocol::WriteReg::PumpResetValue
                                          ? "复位 (0xFFFF)"
                                          : QString("进液 %1 圈 (%2 μL)").arg(act).arg(act * 200));
            }
            m_plungerStatusLabel->setText(statusStr);
        }
    }

    // 3. 更新顶部 209 徽章与【确认执行】按钮状态
    const int pendingCount = changedItems.size();
    if (m_pendingValveState209 != committed) {
        m_reg209Label->setText(QString("209: 0x%1 ➔ 0x%2")
                                   .arg(committed, 4, 16, QChar('0'))
                                   .arg(m_pendingValveState209, 4, 16, QChar('0'))
                                   .toUpper());
        const QString pendBadgeStyle = QStringLiteral(
            "background-color: #F3E5F5; color: #6A1B9A; border: 1.5px solid #8E24AA; "
            "border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: bold;");
        if (m_reg209Label->styleSheet() != pendBadgeStyle) {
            m_reg209Label->setStyleSheet(pendBadgeStyle);
        }
    } else {
        m_reg209Label->setText(QString("209: 0x%1").arg(committed, 4, 16, QChar('0')).toUpper());
        const QString normBadgeStyle = QStringLiteral(
            "background-color: #ECEFF1; color: #455A64; border: 1px solid #CFD8DC; "
            "border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: bold;");
        if (m_reg209Label->styleSheet() != normBadgeStyle) {
            m_reg209Label->setStyleSheet(normBadgeStyle);
        }
    }

    const QString activeConfirmStyle =
        "QPushButton { background-color: #2E7D32; color: #FFFFFF; border: none; "
        "border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }"
        "QPushButton:hover { background-color: #1B5E20; }";
    const QString idleConfirmStyle =
        "QPushButton { background-color: #CFD8DC; color: #546E7A; border: none; "
        "border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: bold; }";

    if (pendingCount > 0) {
        const QString btnTxt = QString("✅ 确认执行 (%1项)").arg(pendingCount);
        m_confirmExecBtn->setText(btnTxt);
        if (m_confirmExecBtn->styleSheet() != activeConfirmStyle) {
            m_confirmExecBtn->setStyleSheet(activeConfirmStyle);
        }
        m_cancelPendingBtn->setEnabled(true);

        if (m_inspConfirmBtn) {
            m_inspConfirmBtn->setText(QString("✅ 确认执行联动 (%1项)").arg(pendingCount));
            if (m_inspConfirmBtn->styleSheet() != activeConfirmStyle) {
                m_inspConfirmBtn->setStyleSheet(activeConfirmStyle);
            }
        }
        if (m_plungerConfirmBtn) {
            m_plungerConfirmBtn->setText(QString("✅ 确认执行全部待选 (%1项)").arg(pendingCount));
            if (m_plungerConfirmBtn->styleSheet() != activeConfirmStyle) {
                m_plungerConfirmBtn->setStyleSheet(activeConfirmStyle);
            }
        }
        if (m_pendingSummaryLabel) {
            m_pendingSummaryLabel->setText(QString("待确认执行 (%1项): %2")
                                               .arg(pendingCount)
                                               .arg(changedItems.join("，")));
        }
    } else {
        m_confirmExecBtn->setText("✅ 确认执行联动");
        if (m_confirmExecBtn->styleSheet() != idleConfirmStyle) {
            m_confirmExecBtn->setStyleSheet(idleConfirmStyle);
        }
        m_cancelPendingBtn->setEnabled(false);

        if (m_inspConfirmBtn) {
            m_inspConfirmBtn->setText("✅ 确认执行联动下发");
            if (m_inspConfirmBtn->styleSheet() != idleConfirmStyle) {
                m_inspConfirmBtn->setStyleSheet(idleConfirmStyle);
            }
        }
        if (m_plungerConfirmBtn) {
            m_plungerConfirmBtn->setText("✅ 确认执行全部待选阀泵");
            if (m_plungerConfirmBtn->styleSheet() != idleConfirmStyle) {
                m_plungerConfirmBtn->setStyleSheet(idleConfirmStyle);
            }
        }
        if (m_pendingSummaryLabel) {
            m_pendingSummaryLabel->setText("当前无待执行更改（可点击原理图或勾选上方阀/泵进行多选预设）");
        }
    }
}

void DebugPage::commitPendingLinkage() {
    const quint16 prevCommitted = committedValveState();
    const bool hasValveDiff = (m_pendingValveState209 != prevCommitted);
    const bool hasPlungerActions = !m_pendingPlungerActions.isEmpty();

    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");

    // 汇总本次联动变更的阀与泵明细
    QStringList executedDetails;
    for (const auto &v : allValveMetas()) {
        const bool wasOn = (prevCommitted & v.bitMask) != 0;
        const bool nowOn = (m_pendingValveState209 & v.bitMask) != 0;
        if (wasOn != nowOn) {
            const QString actionStr = v.isThreeWay ? (nowOn ? "切2号杯" : "切1号杯")
                                                   : (nowOn ? "开启" : "关闭");
            executedDetails.append(QString("%1:%2").arg(v.tag, actionStr));
        }
    }

    // 1. 统一下发 Reg 209 阀与泵状态字（即便无差异，用户点击确认执行时也支持强制同步一次当前字）
    m_simValveState209 = m_pendingValveState209;
    if (hasValveDiff || !hasPlungerActions) {
        const QString summary = executedDetails.isEmpty()
                                    ? QString("同步当前阀泵状态字 0x%1").arg(m_pendingValveState209, 4, 16, QChar('0')).toUpper()
                                    : QString("联动执行 [%1]").arg(executedDetails.join(", "));
        if (m_client && m_client->setValveStateWord(m_pendingValveState209)) {
            appendLog(QString("[%1] [Modbus FC06 联动执行] Reg 209 = 0x%2  | %3")
                          .arg(ts)
                          .arg(m_pendingValveState209, 4, 16, QChar('0')).toUpper()
                          .arg(summary));
            emit commLogRequested(QString("Modbus 阀泵联动下发 Reg 209=0x%1 (%2)")
                                      .arg(m_pendingValveState209, 4, 16, QChar('0')).toUpper()
                                      .arg(summary));
        } else {
            appendLog(QString("[%1] [模拟联动执行] Reg 209 = 0x%2  | %3")
                          .arg(ts)
                          .arg(m_pendingValveState209, 4, 16, QChar('0')).toUpper()
                          .arg(summary));
        }
    }

    // 2. 统一下发队列中的柱塞泵动作 (PLP1–PLP4)
    if (hasPlungerActions) {
        for (const auto &pm : plungerMetas()) {
            if (!m_pendingPlungerActions.contains(pm.nodeId)) continue;
            const quint16 val = m_pendingPlungerActions.value(pm.nodeId);
            const QString desc = (val == ModbusProtocol::WriteReg::PumpResetValue)
                                     ? QString("%1 联动复位 [0xFFFF]").arg(pm.tag)
                                     : QString("%1 联动进液 %2 圈 (%3 μL)").arg(pm.tag).arg(val).arg(val * 200);
            writeModbusReg(pm.regAddr, val, desc);
        }
        m_pendingPlungerActions.clear();
    }

    refreshAllValveDisplays();
}

void DebugPage::cancelPendingLinkage() {
    m_pendingValveState209 = committedValveState();
    m_pendingPlungerActions.clear();
    refreshAllValveDisplays();
    appendLog(QString("[%1] [提示] 已撤销未确认执行的阀泵联动预设，恢复为当前实际状态 0x%2")
                  .arg(QDateTime::currentDateTime().toString("HH:mm:ss"))
                  .arg(m_pendingValveState209, 4, 16, QChar('0')).toUpper());
}

void DebugPage::updateTelemetry(const ModbusTelemetry &telemetry) {
    m_lastTelemetry = telemetry;

    // 顶部寄存器状态徽章
    m_reg106Label->setText(QString("106: 0x%1").arg(telemetry.signalWord, 4, 16, QChar('0')).toUpper());
    m_reg118Label->setText(QString("118: 0x%1").arg(telemetry.motorPosWord, 4, 16, QChar('0')).toUpper());

    // 刷新水解模块原理图传感器与水位
    m_hydroView->updateNode("PT100_1", QString("%1 ℃").arg(telemetry.condenserTempC, 0, 'f', 1), SchematicNodeState::Info);
    m_hydroView->updateNode("FT1", QString("%1℃ %2%").arg(telemetry.furnaceTempC, 0, 'f', 1).arg(telemetry.heatDutyPct),
                            telemetry.heatDutyPct > 0 ? SchematicNodeState::Warn : SchematicNodeState::Info);
    m_hydroView->updateNode("PT1", QString("%1 kPa").arg(telemetry.o2PressureKpa, 0, 'f', 1), SchematicNodeState::Info);
    m_hydroView->updateNode("MFM1", QString("%1 mL/m").arg(telemetry.o2FlowMlMin, 0, 'f', 1), SchematicNodeState::Info);
    m_hydroView->updateNode("MFM2", QString("%1 mL/m").arg(telemetry.carrierFlowMlMin, 0, 'f', 1), SchematicNodeState::Info);

    auto updateWater = [](SchematicView *view, const QString &id, bool hasWater) {
        view->updateNode(id, hasWater ? "有水" : "无水",
                         hasWater ? SchematicNodeState::On : SchematicNodeState::Off);
    };
    updateWater(m_hydroView, "LS3", (telemetry.signalWord & ModbusProtocol::Reg106Bit::SteamWater) != 0);
    updateWater(m_hydroView, "LS4", (telemetry.signalWord & ModbusProtocol::Reg106Bit::HydroWater) != 0);
    updateWater(m_hydroView, "LS5", (telemetry.signalWord & ModbusProtocol::Reg106Bit::CondenserWater) != 0);
    updateWater(m_titraView, "LS2", (telemetry.signalWord & ModbusProtocol::Reg106Bit::TitrationWater) != 0);

    // 刷新电机限位信号 (Reg 118)
    for (const auto &m : motorMetas()) {
        if (m.initBit118 == 0) continue;
        const bool initOn = (telemetry.motorPosWord & m.initBit118) != 0;
        const bool inpOn  = (telemetry.motorPosWord & m.inpBit118) != 0;
        if (initOn) {
            m_hydroView->updateNode(m.nodeId, m.isLidMotor ? "已打开" : "原点", SchematicNodeState::On);
        } else if (inpOn) {
            m_hydroView->updateNode(m.nodeId, m.isLidMotor ? "已关闭" : "到位", SchematicNodeState::Warn);
        } else {
            m_hydroView->updateNode(m.nodeId, "中间/待机", SchematicNodeState::Off);
        }
    }

    m_titraView->updateNode("SP1", QString("%1 步").arg(telemetry.syringeSteps), SchematicNodeState::Info);
    m_titraView->updateNode("BLDC1", QString("%1 rpm").arg(telemetry.stirrerRpm),
                            telemetry.stirrerRpm > 0 ? SchematicNodeState::On : SchematicNodeState::Off);
    m_titraView->updateNode("LS1", telemetry.fixedVolDone ? "定容完成" : "未到液位",
                            telemetry.fixedVolDone ? SchematicNodeState::On : SchematicNodeState::Off);

    if (m_selectedElectrode == 1) {
        m_titraView->updateNode("ELECTRODE", QString("F:%1mV").arg(telemetry.fVoltageMv, 0, 'f', 1), SchematicNodeState::On);
    } else if (m_selectedElectrode == 2) {
        m_titraView->updateNode("ELECTRODE", QString("Cl:%1mV").arg(telemetry.clVoltageMv, 0, 'f', 1), SchematicNodeState::Warn);
    }

    // 同步刷新全部阀态与柱塞泵显示（保留用户尚未确认执行的待选状态）
    refreshAllValveDisplays();
}

void DebugPage::writeModbusReg(quint16 regAddr, quint16 value, const QString &desc) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    if (m_client && m_client->writeSingleRegister(regAddr, value)) {
        appendLog(QString("[%1] [Modbus FC06] Reg %2 = %3 (0x%4)  | %5")
                      .arg(ts).arg(regAddr).arg(value)
                      .arg(value, 4, 16, QChar('0')).toUpper().arg(desc));
        emit commLogRequested(QString("Modbus 下发 Reg %1=%2 (%3)").arg(regAddr).arg(value).arg(desc));
    } else {
        appendLog(QString("[%1] [模拟执行] Reg %2 = %3  | %4").arg(ts).arg(regAddr).arg(value).arg(desc));
    }
}

void DebugPage::writeModbusFloatReg(quint16 regAddr, float value, const QString &desc) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    if (m_client && m_client->writeFloatRegister(regAddr, value)) {
        appendLog(QString("[%1] [Modbus FC10] Reg %2–%3 = %4  | %5")
                      .arg(ts).arg(regAddr).arg(regAddr + 1)
                      .arg(value, 0, 'f', 2).arg(desc));
        emit commLogRequested(QString("Modbus 下发 float Reg %1=%2 (%3)").arg(regAddr).arg(value, 0, 'f', 2).arg(desc));
    } else {
        appendLog(QString("[%1] [模拟执行] float Reg %2 = %3  | %4")
                      .arg(ts).arg(regAddr).arg(value, 0, 'f', 2).arg(desc));
    }
}

void DebugPage::sendDebugCommand(const QString &cmd, const QString &desc) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    QByteArray payload = cmd.toUtf8();
    payload.append(char(13));
    payload.append(char(10));
    if (m_client && m_client->sendRawText(payload)) {
        appendLog(QString("[%1] [实机下发] %2  (%3)").arg(ts, desc, cmd));
        emit commLogRequested(QString("硬件调试下发 -> %1").arg(cmd));
    } else {
        appendLog(QString("[%1] [模拟执行] %2  (%3)").arg(ts, desc, cmd));
    }
}

void DebugPage::appendLog(const QString &line) {
    if (m_debugLogEdit) {
        m_debugLogEdit->appendPlainText(line);
    }
}
