/**
 * @file DebugPage.cpp
 * @brief 【硬件调试】页面实现：对接《氟氯通讯协议.csv》只写保持寄存器 200–232 及 106/209 位定义
 */

#include "DebugPage.h"

#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QList>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>
#include <functional>

DebugPage::DebugPage(ModbusClient *client, QWidget *parent)
    : QWidget(parent), m_client(client) {
    setupUi();
}

void DebugPage::setupUi() {
    auto *rootPageLayout = new QVBoxLayout(this);
    rootPageLayout->setContentsMargins(16, 16, 16, 16);
    rootPageLayout->setSpacing(12);

    // --- 顶部操作栏 ---
    auto *topBar = new QFrame();
    topBar->setObjectName("CardFrame");
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(16, 10, 16, 10);
    topLayout->setSpacing(12);

    auto *pageTitle = new QLabel("🔧 硬件单步调试（水解模块 & 滴定模块）");
    pageTitle->setStyleSheet("font-size: 15px; font-weight: bold; color: #37474F;");

    auto *refreshSigBtn = new QPushButton("🔄 刷新传感器与限位信号");
    refreshSigBtn->setObjectName("SecondaryBtn");

    auto *stopAllBtn = new QPushButton("⏹ 全部停止 / 复位");
    stopAllBtn->setObjectName("DangerBtn");

    topLayout->addWidget(pageTitle);
    topLayout->addStretch();
    topLayout->addWidget(refreshSigBtn);
    topLayout->addWidget(stopAllBtn);
    rootPageLayout->addWidget(topBar);

    // --- 可滚动主区 ---
    auto *scrollArea = new QScrollArea();
    scrollArea->setObjectName("TransparentScroll");
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto *scrollContent = new QWidget();
    scrollContent->setObjectName("TransparentScroll");
    auto *contentLayout = new QVBoxLayout(scrollContent);
    contentLayout->setContentsMargins(0, 0, 6, 0);
    contentLayout->setSpacing(14);

    auto makeSmallBtn = [](const QString &text, const QString &objName = "SecondaryBtn") {
        auto *btn = new QPushButton(text);
        btn->setObjectName(objName == "PrimaryBtn" ? "SmallPrimaryBtn" : "SmallSecondaryBtn");
        return btn;
    };

    auto setSignalBadge = [](QLabel *lbl, const QString &text, bool active, bool isWarn = false) {
        lbl->setText(text);
        if (active) {
            if (isWarn) {
                lbl->setStyleSheet("background-color: #FFF3E0; color: #E65100; border: 1px solid #FFB74D; "
                                   "border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: bold;");
            } else {
                lbl->setStyleSheet("background-color: #E8F5E9; color: #2E7D32; border: 1px solid #81C784; "
                                   "border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: bold;");
            }
        } else {
            lbl->setStyleSheet("background-color: #ECEFF1; color: #546E7A; border: 1px solid #CFD8DC; "
                               "border-radius: 9px; padding: 2px 8px; font-size: 11px;");
        }
    };

    QList<std::function<void()>> resetCallbacks;

    // =========================================================================
    // 第一部分：水解模块
    // =========================================================================
    auto *hydroHeader = new QLabel("🌊 水解模块调试");
    hydroHeader->setStyleSheet("font-size: 15px; font-weight: bold; color: #FF6D00; padding-left: 2px;");
    contentLayout->addWidget(hydroHeader);

    auto *hydroRow1 = new QHBoxLayout();
    hydroRow1->setSpacing(14);

    // --- 1. 三轴进样器（X/Y/Z轴：Reg 222–228）+ 夹爪 ---
    auto *xyzCard = new QFrame();
    xyzCard->setObjectName("CardFrame");
    auto *xyzLayout = new QVBoxLayout(xyzCard);
    xyzLayout->setContentsMargins(14, 12, 14, 12);
    xyzLayout->setSpacing(10);

    auto *xyzHeader = new QHBoxLayout();
    auto *xyzTitle = new QLabel("🤖 三轴进样器与夹爪 (Reg 222–228)");
    xyzTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    auto *xyzStepsSpin = new QSpinBox();
    xyzStepsSpin->setRange(1, 65535);
    xyzStepsSpin->setValue(1000);
    xyzStepsSpin->setSuffix(" 步");
    xyzStepsSpin->setFixedWidth(95);
    auto *xyzSpeedSpin = new QSpinBox();
    xyzSpeedSpin->setRange(100, 2000);
    xyzSpeedSpin->setValue(500);
    xyzSpeedSpin->setFixedWidth(80);
    auto *xyzSpeedBtn = makeSmallBtn("设速度");
    connect(xyzSpeedBtn, &QPushButton::clicked, [this, xyzSpeedSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::XYZAxisSpeed,
                       static_cast<quint16>(xyzSpeedSpin->value()),
                       QString("设置 X/Y/Z 轴电机速度为 %1").arg(xyzSpeedSpin->value()));
    });
    xyzHeader->addWidget(xyzTitle);
    xyzHeader->addStretch();
    xyzHeader->addWidget(new QLabel("步数:"));
    xyzHeader->addWidget(xyzStepsSpin);
    xyzHeader->addWidget(new QLabel("速度:"));
    xyzHeader->addWidget(xyzSpeedSpin);
    xyzHeader->addWidget(xyzSpeedBtn);
    xyzLayout->addLayout(xyzHeader);

    auto *xyzGrid = new QGridLayout();
    xyzGrid->setHorizontalSpacing(8);
    xyzGrid->setVerticalSpacing(8);

    struct AxisDef { QString label; QString code; quint16 fwdReg; quint16 revReg; };
    const QList<AxisDef> axes = {
        {"X 轴", "AXIS_X", ModbusProtocol::WriteReg::XAxisFwdSteps, ModbusProtocol::WriteReg::XAxisRevSteps},
        {"Y 轴", "AXIS_Y", ModbusProtocol::WriteReg::YAxisFwdSteps, ModbusProtocol::WriteReg::YAxisRevSteps},
        {"Z 轴", "AXIS_Z", ModbusProtocol::WriteReg::ZAxisFwdSteps, ModbusProtocol::WriteReg::ZAxisRevSteps}
    };
    for (int i = 0; i < axes.size(); ++i) {
        auto *axLbl = new QLabel(axes[i].label);
        axLbl->setStyleSheet("font-weight: bold; color: #2C3E50;");
        auto *fwdBtn = makeSmallBtn("▶ 正转", "PrimaryBtn");
        auto *bwdBtn = makeSmallBtn("◀ 反转");
        auto *stopBtn = makeSmallBtn("⏹ 停止");
        auto *orgSig = new QLabel();
        auto *fwdSig = new QLabel();
        setSignalBadge(orgSig, "原点限位: 触发", true);
        setSignalBadge(fwdSig, "前进限位: 未触发", false);

        xyzGrid->addWidget(axLbl, i, 0);
        xyzGrid->addWidget(fwdBtn, i, 1);
        xyzGrid->addWidget(bwdBtn, i, 2);
        xyzGrid->addWidget(stopBtn, i, 3);
        xyzGrid->addWidget(orgSig, i, 4);
        xyzGrid->addWidget(fwdSig, i, 5);

        const QString code = axes[i].code;
        const QString name = axes[i].label;
        const quint16 fwdReg = axes[i].fwdReg;
        const quint16 revReg = axes[i].revReg;
        connect(fwdBtn, &QPushButton::clicked, [this, fwdReg, name, xyzStepsSpin, orgSig, fwdSig, setSignalBadge]() {
            setSignalBadge(orgSig, "原点限位: 未触发", false);
            setSignalBadge(fwdSig, "前进限位: 触发", true, true);
            writeModbusReg(fwdReg, static_cast<quint16>(xyzStepsSpin->value()),
                           QString("三轴进样器 %1 正转 %2 步").arg(name).arg(xyzStepsSpin->value()));
        });
        connect(bwdBtn, &QPushButton::clicked, [this, revReg, name, xyzStepsSpin, orgSig, fwdSig, setSignalBadge]() {
            setSignalBadge(orgSig, "原点限位: 触发", true);
            setSignalBadge(fwdSig, "前进限位: 未触发", false);
            writeModbusReg(revReg, static_cast<quint16>(xyzStepsSpin->value()),
                           QString("三轴进样器 %1 反转 %2 步").arg(name).arg(xyzStepsSpin->value()));
        });
        connect(stopBtn, &QPushButton::clicked, [this, code, name]() {
            sendDebugCommand(code + "_STOP", QString("三轴进样器 %1 停止").arg(name));
        });
        resetCallbacks.append([orgSig, fwdSig, setSignalBadge]() {
            setSignalBadge(orgSig, "原点限位: 触发", true);
            setSignalBadge(fwdSig, "前进限位: 未触发", false);
        });
    }
    xyzGrid->setColumnStretch(6, 1);
    xyzLayout->addLayout(xyzGrid);

    auto *gripperRow = new QHBoxLayout();
    gripperRow->setSpacing(10);
    auto *gripTitle = new QLabel("🦾 夹爪控制:");
    gripTitle->setStyleSheet("font-weight: bold; color: #2C3E50;");
    auto *gripOpenBtn = makeSmallBtn("🔓 开", "PrimaryBtn");
    auto *gripCloseBtn = makeSmallBtn("🔒 合");
    auto *gripState = new QLabel();
    setSignalBadge(gripState, "状态: 已打开", true);
    connect(gripOpenBtn, &QPushButton::clicked, [this, gripState, setSignalBadge]() {
        setSignalBadge(gripState, "状态: 已打开", true);
        sendDebugCommand("GRIPPER_OPEN", "夹爪打开");
    });
    connect(gripCloseBtn, &QPushButton::clicked, [this, gripState, setSignalBadge]() {
        setSignalBadge(gripState, "状态: 已夹紧", true, true);
        sendDebugCommand("GRIPPER_CLOSE", "夹爪闭合");
    });
    gripperRow->addWidget(gripTitle);
    gripperRow->addWidget(gripOpenBtn);
    gripperRow->addWidget(gripCloseBtn);
    gripperRow->addWidget(gripState);
    gripperRow->addStretch();
    xyzLayout->addLayout(gripperRow);
    xyzLayout->addStretch();

    // --- 2. 送样推杆 & 开盖电机(进样器) (Reg 217–221) ---
    auto *loaderCard = new QFrame();
    loaderCard->setObjectName("CardFrame");
    auto *loaderLayout = new QVBoxLayout(loaderCard);
    loaderLayout->setContentsMargins(14, 12, 14, 12);
    loaderLayout->setSpacing(12);

    auto *loaderHeader = new QHBoxLayout();
    auto *loaderTitle = new QLabel("🚀 送样推杆与开盖电机 (Reg 217–221)");
    loaderTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    auto *loaderStepsSpin = new QSpinBox();
    loaderStepsSpin->setRange(1, 65535);
    loaderStepsSpin->setValue(1200);
    loaderStepsSpin->setSuffix(" 步");
    loaderStepsSpin->setFixedWidth(95);
    auto *loaderSpeedSpin = new QSpinBox();
    loaderSpeedSpin->setRange(300, 600);
    loaderSpeedSpin->setValue(450);
    loaderSpeedSpin->setFixedWidth(80);
    auto *loaderSpeedBtn = makeSmallBtn("设速度");
    connect(loaderSpeedBtn, &QPushButton::clicked, [this, loaderSpeedSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::LidPusherSpeed,
                       static_cast<quint16>(loaderSpeedSpin->value()),
                       QString("设置开盖/送样推杆速度为 %1 (300–600)").arg(loaderSpeedSpin->value()));
    });
    loaderHeader->addWidget(loaderTitle);
    loaderHeader->addStretch();
    loaderHeader->addWidget(new QLabel("步数:"));
    loaderHeader->addWidget(loaderStepsSpin);
    loaderHeader->addWidget(new QLabel("速度:"));
    loaderHeader->addWidget(loaderSpeedSpin);
    loaderHeader->addWidget(loaderSpeedBtn);
    loaderLayout->addLayout(loaderHeader);

    auto *loaderGrid = new QGridLayout();
    loaderGrid->setHorizontalSpacing(8);
    loaderGrid->setVerticalSpacing(10);

    auto *pushLbl = new QLabel("送样推杆:");
    pushLbl->setStyleSheet("font-weight: bold;");
    auto *pushFwdBtn  = makeSmallBtn("▶ 正转", "PrimaryBtn");
    auto *pushBwdBtn  = makeSmallBtn("◀ 反转");
    auto *pushStopBtn = makeSmallBtn("⏹ 停止");
    auto *pushOrgSig = new QLabel();
    auto *pushFwdSig = new QLabel();
    setSignalBadge(pushOrgSig, "原点限位: 触发", true);
    setSignalBadge(pushFwdSig, "前进限位: 未触发", false);

    connect(pushFwdBtn, &QPushButton::clicked, [this, loaderStepsSpin, pushOrgSig, pushFwdSig, setSignalBadge]() {
        setSignalBadge(pushOrgSig, "原点限位: 未触发", false);
        setSignalBadge(pushFwdSig, "前进限位: 触发", true, true);
        writeModbusReg(ModbusProtocol::WriteReg::PusherFwdSteps,
                       static_cast<quint16>(loaderStepsSpin->value()),
                       QString("送样推杆正转 %1 步").arg(loaderStepsSpin->value()));
    });
    connect(pushBwdBtn, &QPushButton::clicked, [this, loaderStepsSpin, pushOrgSig, pushFwdSig, setSignalBadge]() {
        setSignalBadge(pushOrgSig, "原点限位: 触发", true);
        setSignalBadge(pushFwdSig, "前进限位: 未触发", false);
        writeModbusReg(ModbusProtocol::WriteReg::PusherRevSteps,
                       static_cast<quint16>(loaderStepsSpin->value()),
                       QString("送样推杆反转 %1 步").arg(loaderStepsSpin->value()));
    });
    connect(pushStopBtn, &QPushButton::clicked, [this]() {
        sendDebugCommand("PUSHER_STOP", "送样推杆停止");
    });
    resetCallbacks.append([pushOrgSig, pushFwdSig, setSignalBadge]() {
        setSignalBadge(pushOrgSig, "原点限位: 触发", true);
        setSignalBadge(pushFwdSig, "前进限位: 未触发", false);
    });

    loaderGrid->addWidget(pushLbl, 0, 0);
    loaderGrid->addWidget(pushFwdBtn, 0, 1);
    loaderGrid->addWidget(pushBwdBtn, 0, 2);
    loaderGrid->addWidget(pushStopBtn, 0, 3);
    loaderGrid->addWidget(pushOrgSig, 0, 4);
    loaderGrid->addWidget(pushFwdSig, 0, 5);

    auto *injLbl = new QLabel("开盖电机(进样器):");
    injLbl->setStyleSheet("font-weight: bold;");
    auto *injOpenBtn  = makeSmallBtn("🔓 打开(反转)", "PrimaryBtn");
    auto *injCloseBtn = makeSmallBtn("🔒 关闭(正转)");
    auto *injStopBtn  = makeSmallBtn("⏹ 停止");
    auto *injOpenSig  = new QLabel();
    auto *injCloseSig = new QLabel();
    setSignalBadge(injOpenSig, "完全打开(原点): 触发", true);
    setSignalBadge(injCloseSig, "关闭状态: 未触发", false);

    connect(injOpenBtn, &QPushButton::clicked, [this, loaderStepsSpin, injOpenSig, injCloseSig, setSignalBadge]() {
        setSignalBadge(injOpenSig, "完全打开(原点): 触发", true);
        setSignalBadge(injCloseSig, "关闭状态: 未触发", false);
        writeModbusReg(ModbusProtocol::WriteReg::LidMotorRevSteps,
                       static_cast<quint16>(loaderStepsSpin->value()),
                       QString("开盖电机反转(打开) %1 步").arg(loaderStepsSpin->value()));
    });
    connect(injCloseBtn, &QPushButton::clicked, [this, loaderStepsSpin, injOpenSig, injCloseSig, setSignalBadge]() {
        setSignalBadge(injOpenSig, "完全打开(原点): 未触发", false);
        setSignalBadge(injCloseSig, "关闭状态: 触发", true, true);
        writeModbusReg(ModbusProtocol::WriteReg::LidMotorFwdSteps,
                       static_cast<quint16>(loaderStepsSpin->value()),
                       QString("开盖电机正转(关闭) %1 步").arg(loaderStepsSpin->value()));
    });
    connect(injStopBtn, &QPushButton::clicked, [this]() {
        sendDebugCommand("INJECTOR_STOP", "开盖电机停止");
    });
    resetCallbacks.append([injOpenSig, injCloseSig, setSignalBadge]() {
        setSignalBadge(injOpenSig, "完全打开(原点): 触发", true);
        setSignalBadge(injCloseSig, "关闭状态: 未触发", false);
    });

    loaderGrid->addWidget(injLbl, 1, 0);
    loaderGrid->addWidget(injOpenBtn, 1, 1);
    loaderGrid->addWidget(injCloseBtn, 1, 2);
    loaderGrid->addWidget(injStopBtn, 1, 3);
    loaderGrid->addWidget(injOpenSig, 1, 4);
    loaderGrid->addWidget(injCloseSig, 1, 5);
    loaderGrid->setColumnStretch(6, 1);

    loaderLayout->addLayout(loaderGrid);
    loaderLayout->addStretch();

    hydroRow1->addWidget(xyzCard, 1);
    hydroRow1->addWidget(loaderCard, 1);
    contentLayout->addLayout(hydroRow1);

    // --- 3. 气路比例阀、推水蠕动泵(214–216)、手动温控(230–232)与电磁阀(含 209 bit9) ---
    auto *hydroFluidCard = new QFrame();
    hydroFluidCard->setObjectName("CardFrame");
    auto *hfLayout = new QVBoxLayout(hydroFluidCard);
    hfLayout->setContentsMargins(14, 12, 14, 12);
    hfLayout->setSpacing(10);

    auto *hfTitle = new QLabel("💨 气路比例阀、推水蠕动泵 (Reg 214–216)、手动温控 (Reg 230–232) 与电磁阀");
    hfTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    hfLayout->addWidget(hfTitle);

    auto *analogRow = new QHBoxLayout();
    analogRow->setSpacing(12);

    auto *o2ValveSpin = new QDoubleSpinBox();
    o2ValveSpin->setRange(0.0, 1000.0);
    o2ValveSpin->setDecimals(1);
    o2ValveSpin->setValue(150.0);
    o2ValveSpin->setSuffix(" mL");
    auto *o2SetBtn = makeSmallBtn("下发", "PrimaryBtn");
    connect(o2SetBtn, &QPushButton::clicked, [this, o2ValveSpin]() {
        sendDebugCommand(QString("SET_O2_VALVE=%1").arg(o2ValveSpin->value(), 0, 'f', 1),
                         QString("设置氧气比例阀流量为 %1 mL").arg(o2ValveSpin->value(), 0, 'f', 1));
    });

    auto *carrierValveSpin = new QDoubleSpinBox();
    carrierValveSpin->setRange(0.0, 1000.0);
    carrierValveSpin->setDecimals(1);
    carrierValveSpin->setValue(250.0);
    carrierValveSpin->setSuffix(" mL");
    auto *carrierSetBtn = makeSmallBtn("下发", "PrimaryBtn");
    connect(carrierSetBtn, &QPushButton::clicked, [this, carrierValveSpin]() {
        sendDebugCommand(QString("SET_CARRIER_VALVE=%1").arg(carrierValveSpin->value(), 0, 'f', 1),
                         QString("设置载气比例阀流量为 %1 mL").arg(carrierValveSpin->value(), 0, 'f', 1));
    });

    // 推水/蒸汽蠕动泵 (Reg 214–216)
    auto *waterStepsSpin = new QSpinBox();
    waterStepsSpin->setRange(1, 65535);
    waterStepsSpin->setValue(800);
    waterStepsSpin->setSuffix(" 步");
    auto *waterSpeedSpin = new QSpinBox();
    waterSpeedSpin->setRange(300, 600);
    waterSpeedSpin->setValue(400);
    auto *waterFwdBtn = makeSmallBtn("正转", "PrimaryBtn");
    auto *waterRevBtn = makeSmallBtn("反转");
    auto *waterSpdBtn = makeSmallBtn("设速度");
    connect(waterFwdBtn, &QPushButton::clicked, [this, waterStepsSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::WaterPumpFwdSteps,
                       static_cast<quint16>(waterStepsSpin->value()),
                       QString("推水蠕动泵正转 %1 步").arg(waterStepsSpin->value()));
    });
    connect(waterRevBtn, &QPushButton::clicked, [this, waterStepsSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::WaterPumpRevSteps,
                       static_cast<quint16>(waterStepsSpin->value()),
                       QString("推水蠕动泵反转 %1 步").arg(waterStepsSpin->value()));
    });
    connect(waterSpdBtn, &QPushButton::clicked, [this, waterSpeedSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::WaterPumpSpeed,
                       static_cast<quint16>(waterSpeedSpin->value()),
                       QString("推水蠕动泵速度设为 %1 (300–600)").arg(waterSpeedSpin->value()));
    });

    analogRow->addWidget(new QLabel("氧气阀:"));
    analogRow->addWidget(o2ValveSpin);
    analogRow->addWidget(o2SetBtn);
    analogRow->addWidget(new QLabel("载气阀:"));
    analogRow->addWidget(carrierValveSpin);
    analogRow->addWidget(carrierSetBtn);
    analogRow->addWidget(new QLabel("推水蠕动泵:"));
    analogRow->addWidget(waterStepsSpin);
    analogRow->addWidget(waterFwdBtn);
    analogRow->addWidget(waterRevBtn);
    analogRow->addWidget(new QLabel("速:"));
    analogRow->addWidget(waterSpeedSpin);
    analogRow->addWidget(waterSpdBtn);
    analogRow->addStretch();
    hfLayout->addLayout(analogRow);

    // 手动温控调试行 (Reg 230–232)
    auto *manualHeatRow = new QHBoxLayout();
    manualHeatRow->setSpacing(12);
    auto *dutySpin = new QSpinBox();
    dutySpin->setRange(0, 100);
    dutySpin->setValue(30);
    dutySpin->setSuffix(" %");
    auto *dutyBtn = makeSmallBtn("下发占空比", "PrimaryBtn");
    connect(dutyBtn, &QPushButton::clicked, [this, dutySpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::ManualHeatDuty,
                       static_cast<quint16>(dutySpin->value()),
                       QString("手动设置加热占空比 %1%").arg(dutySpin->value()));
    });

    auto *freqSpin = new QSpinBox();
    freqSpin->setRange(1, 5000);
    freqSpin->setValue(100);
    freqSpin->setToolTip("默认 ×0.1 Hz");
    auto *freqBtn = makeSmallBtn("下发频率");
    connect(freqBtn, &QPushButton::clicked, [this, freqSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::ManualHeatFreq,
                       static_cast<quint16>(freqSpin->value()),
                       QString("手动设置加热频率寄存器=%1 (×0.1 Hz)").arg(freqSpin->value()));
    });

    auto *heatStartBtn = makeSmallBtn("🔥 开始升温 [232=1]", "PrimaryBtn");
    auto *heatStopBtn = makeSmallBtn("❄️ 停止升温 [232=0]");
    connect(heatStartBtn, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::HeatingEnable, 1, "开始升温");
    });
    connect(heatStopBtn, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::HeatingEnable, 0, "停止升温");
    });

    manualHeatRow->addWidget(new QLabel("手动占空比 [230]:"));
    manualHeatRow->addWidget(dutySpin);
    manualHeatRow->addWidget(dutyBtn);
    manualHeatRow->addWidget(new QLabel("手动频率 [231]:"));
    manualHeatRow->addWidget(freqSpin);
    manualHeatRow->addWidget(freqBtn);
    manualHeatRow->addWidget(heatStartBtn);
    manualHeatRow->addWidget(heatStopBtn);
    manualHeatRow->addStretch();
    hfLayout->addLayout(manualHeatRow);

    // 开关阀网格（夹管阀使用 Reg 209 bit9，其余电磁阀使用辅助命令）
    auto *valveGrid = new QGridLayout();
    valveGrid->setHorizontalSpacing(14);
    valveGrid->setVerticalSpacing(8);

    struct ValveDef { QString name; QString code; quint16 modbusBit209; };
    const QList<ValveDef> hydroValves = {
        {"气体总开关 SV1",           "SV1_GAS_MAIN",    0},
        {"1号集液杯推送阀 SV2",      "SV2_CUP1_PUSH",   0},
        {"2号集液杯推送阀 SV3",      "SV3_CUP2_PUSH",   0},
        {"气密性夹管阀 [209.b9]",    "PINCH_VALVE",     ModbusProtocol::Reg209Bit::PinchValve},
        {"三通阀 1",                 "THREE_WAY_1",     0},
        {"集液杯清洗泵",             "CUP_WASH_PUMP",   0},
        {"去集液杯三通阀 2",         "THREE_WAY_2_CUP", 0}
    };

    for (int i = 0; i < hydroValves.size(); ++i) {
        const int r = i / 3;
        const int cBase = (i % 3) * 4;
        auto *vName = new QLabel(hydroValves[i].name + ":");
        vName->setStyleSheet("font-weight: 500;");
        auto *openBtn = makeSmallBtn("开", "PrimaryBtn");
        auto *closeBtn = makeSmallBtn("合");
        auto *stLbl = new QLabel();
        setSignalBadge(stLbl, "关闭", false);

        const QString vCode = hydroValves[i].code;
        const QString vTitle = hydroValves[i].name;
        const quint16 bit209 = hydroValves[i].modbusBit209;
        connect(openBtn, &QPushButton::clicked, [this, vCode, vTitle, bit209, stLbl, setSignalBadge]() {
            setSignalBadge(stLbl, "开启", true);
            if (bit209 != 0) {
                writeModbusValveBit(bit209, true, vTitle + " -> 打开");
            } else {
                sendDebugCommand(vCode + "_OPEN", vTitle + " -> 打开");
            }
        });
        connect(closeBtn, &QPushButton::clicked, [this, vCode, vTitle, bit209, stLbl, setSignalBadge]() {
            setSignalBadge(stLbl, "关闭", false);
            if (bit209 != 0) {
                writeModbusValveBit(bit209, false, vTitle + " -> 关闭");
            } else {
                sendDebugCommand(vCode + "_CLOSE", vTitle + " -> 关闭");
            }
        });
        resetCallbacks.append([stLbl, setSignalBadge]() {
            setSignalBadge(stLbl, "关闭", false);
        });

        valveGrid->addWidget(vName, r, cBase);
        valveGrid->addWidget(openBtn, r, cBase + 1);
        valveGrid->addWidget(closeBtn, r, cBase + 2);
        valveGrid->addWidget(stLbl, r, cBase + 3);
    }
    valveGrid->setColumnStretch(12, 1);
    hfLayout->addLayout(valveGrid);
    contentLayout->addWidget(hydroFluidCard);

    // =========================================================================
    // 第二部分：滴定模块
    // =========================================================================
    auto *titraHeader = new QLabel("⚗️ 滴定模块调试");
    titraHeader->setStyleSheet("font-size: 15px; font-weight: bold; color: #00897B; padding-left: 2px;");
    contentLayout->addWidget(titraHeader);

    auto *titraRow = new QHBoxLayout();
    titraRow->setSpacing(14);

    // --- 1. 传感器、定容/搅拌/电极切换 (204,205,207,208)、注射泵 (210–212) 与阀泵 (209) ---
    auto *titraCtrlCard = new QFrame();
    titraCtrlCard->setObjectName("CardFrame");
    auto *tcLayout = new QVBoxLayout(titraCtrlCard);
    tcLayout->setContentsMargins(14, 12, 14, 12);
    tcLayout->setSpacing(10);

    auto *tcTitle = new QLabel("🔬 传感器、定容搅拌电极 (204–208)、注射泵 (210–212) 与阀泵 (209)");
    tcTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    tcLayout->addWidget(tcTitle);

    // 定容超声传感器信号 (Reg 109) & 开始定容 (Reg 207) & 信号字 (Reg 106)
    auto *ultraRow = new QHBoxLayout();
    ultraRow->setSpacing(8);
    auto *ultraLbl = new QLabel("📡 定容超声:");
    ultraLbl->setStyleSheet("font-weight: bold;");
    m_ultraSigLabel = new QLabel();
    setSignalBadge(m_ultraSigLabel, "未到液位 [109=0]", false);
    auto *startFixedVolBtn = makeSmallBtn("开始定容 [207=1]", "PrimaryBtn");
    connect(startFixedVolBtn, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::StartFixedVol, 1, "开始定容 [Reg207=1]");
    });
    auto *fixedPumpSpdSpin = new QSpinBox();
    fixedPumpSpdSpin->setRange(300, 600);
    fixedPumpSpdSpin->setValue(450);
    auto *fixedPumpSpdBtn = makeSmallBtn("定容泵速[204]");
    connect(fixedPumpSpdBtn, &QPushButton::clicked, [this, fixedPumpSpdSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::FixedVolPumpSpeed,
                       static_cast<quint16>(fixedPumpSpdSpin->value()),
                       QString("设置定容蠕动泵速度 %1 (300–600)").arg(fixedPumpSpdSpin->value()));
    });
    m_reg106Label = new QLabel();
    setSignalBadge(m_reg106Label, "信号字 [106]: 0x0000", false);
    ultraRow->addWidget(ultraLbl);
    ultraRow->addWidget(m_ultraSigLabel);
    ultraRow->addWidget(startFixedVolBtn);
    ultraRow->addWidget(fixedPumpSpdSpin);
    ultraRow->addWidget(fixedPumpSpdBtn);
    ultraRow->addWidget(m_reg106Label);
    ultraRow->addStretch();
    tcLayout->addLayout(ultraRow);

    // 搅拌电机转速 (Reg 205) & 电极切换 (Reg 208)
    auto *stirElecRow = new QHBoxLayout();
    stirElecRow->setSpacing(8);
    auto *stirSpin = new QSpinBox();
    stirSpin->setRange(300, 1000);
    stirSpin->setValue(600);
    stirSpin->setSuffix(" rpm");
    auto *stirSetBtn = makeSmallBtn("设搅拌转速 [205]", "PrimaryBtn");
    connect(stirSetBtn, &QPushButton::clicked, [this, stirSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::StirrerSetRpm,
                       static_cast<quint16>(stirSpin->value()),
                       QString("设置搅拌电机转速 %1 rpm (300–1000)").arg(stirSpin->value()));
    });

    auto *elecCombo = new QComboBox();
    elecCombo->addItem("0: 两个电极均断开", 0);
    elecCombo->addItem("1: F 电极", 1);
    elecCombo->addItem("2: CL 电极", 2);
    auto *elecSetBtn = makeSmallBtn("电极切换 [208]", "PrimaryBtn");
    connect(elecSetBtn, &QPushButton::clicked, [this, elecCombo]() {
        const quint16 val = static_cast<quint16>(elecCombo->currentData().toUInt());
        writeModbusReg(ModbusProtocol::WriteReg::ElectrodeSwitch, val,
                       QString("电极切换 -> %1").arg(elecCombo->currentText()));
    });

    stirElecRow->addWidget(new QLabel("🌀 搅拌:"));
    stirElecRow->addWidget(stirSpin);
    stirElecRow->addWidget(stirSetBtn);
    stirElecRow->addSpacing(8);
    stirElecRow->addWidget(new QLabel("⚡ 电极:"));
    stirElecRow->addWidget(elecCombo);
    stirElecRow->addWidget(elecSetBtn);
    stirElecRow->addStretch();
    tcLayout->addLayout(stirElecRow);

    // AgNO3 注射泵命令 (Reg 210) 与步数控制 (Reg 211/212)
    auto *syrRow1 = new QHBoxLayout();
    syrRow1->setSpacing(6);
    auto *syrLbl = new QLabel("💉 注射泵 [210]:");
    syrLbl->setStyleSheet("font-weight: bold;");
    auto *syrLeftBtn  = makeSmallBtn("左初始化(1)");
    auto *syrRightBtn = makeSmallBtn("右初始化(2)");
    auto *syrFillBtn  = makeSmallBtn("抽满(3)", "PrimaryBtn");
    auto *syrPauseBtn = makeSmallBtn("暂停(4)");
    auto *syrQueryBtn = makeSmallBtn("查位置(5)");
    auto *syrState = new QLabel();
    setSignalBadge(syrState, "待机", false);

    connect(syrLeftBtn, &QPushButton::clicked, [this, syrState, setSignalBadge]() {
        setSignalBadge(syrState, "左初始化", true);
        writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 1, "注射泵初始化在左侧 [210=1]");
    });
    connect(syrRightBtn, &QPushButton::clicked, [this, syrState, setSignalBadge]() {
        setSignalBadge(syrState, "右初始化", true);
        writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 2, "注射泵初始化在右侧 [210=2]");
    });
    connect(syrFillBtn, &QPushButton::clicked, [this, syrState, setSignalBadge]() {
        setSignalBadge(syrState, "抽满中", true);
        writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 3, "注射泵把液体抽满 [210=3]");
    });
    connect(syrPauseBtn, &QPushButton::clicked, [this, syrState, setSignalBadge]() {
        setSignalBadge(syrState, "已暂停", false);
        writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 4, "注射泵暂停操作 [210=4]");
    });
    connect(syrQueryBtn, &QPushButton::clicked, [this]() {
        writeModbusReg(ModbusProtocol::WriteReg::SyringeCmd, 5, "查询注射泵当前活塞位置(反映至108) [210=5]");
    });
    resetCallbacks.append([syrState, setSignalBadge]() {
        setSignalBadge(syrState, "待机", false);
    });

    syrRow1->addWidget(syrLbl);
    syrRow1->addWidget(syrLeftBtn);
    syrRow1->addWidget(syrRightBtn);
    syrRow1->addWidget(syrFillBtn);
    syrRow1->addWidget(syrPauseBtn);
    syrRow1->addWidget(syrQueryBtn);
    syrRow1->addWidget(syrState);
    syrRow1->addStretch();
    tcLayout->addLayout(syrRow1);

    auto *syrRow2 = new QHBoxLayout();
    syrRow2->setSpacing(8);
    auto *syrStepsSpin = new QSpinBox();
    syrStepsSpin->setRange(1, 65535);
    syrStepsSpin->setValue(500);
    syrStepsSpin->setSuffix(" 步");
    auto *syrPushBtn = makeSmallBtn("推进步数 [211]", "PrimaryBtn");
    auto *syrDrawBtn = makeSmallBtn("抽取步数 [212]", "PrimaryBtn");
    connect(syrPushBtn, &QPushButton::clicked, [this, syrStepsSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::SyringePushSteps,
                       static_cast<quint16>(syrStepsSpin->value()),
                       QString("注射泵推进 %1 步 [Reg211]").arg(syrStepsSpin->value()));
    });
    connect(syrDrawBtn, &QPushButton::clicked, [this, syrStepsSpin]() {
        writeModbusReg(ModbusProtocol::WriteReg::SyringeDrawSteps,
                       static_cast<quint16>(syrStepsSpin->value()),
                       QString("注射泵抽取 %1 步 [Reg212]").arg(syrStepsSpin->value()));
    });
    syrRow2->addWidget(new QLabel("步数控制:"));
    syrRow2->addWidget(syrStepsSpin);
    syrRow2->addWidget(syrPushBtn);
    syrRow2->addWidget(syrDrawBtn);
    syrRow2->addStretch();
    tcLayout->addLayout(syrRow2);

    // 滴定模块泵阀开关（真空泵=209 bit8, 排废阀=209 bit7）
    auto *titraValveGrid = new QGridLayout();
    titraValveGrid->setHorizontalSpacing(12);
    titraValveGrid->setVerticalSpacing(8);

    const QList<ValveDef> titraValves = {
        {"清洗泵",                     "TITRA_WASH_PUMP",   0},
        {"真空泵(抽气) [209.b8]",      "TITRA_VACUUM_PUMP", ModbusProtocol::Reg209Bit::VacuumPump},
        {"排废阀(排液) [209.b7]",      "TITRA_DRAIN_VALVE", ModbusProtocol::Reg209Bit::DrainValve},
        {"缓冲瓶排气",                 "BUFFER_VENT_VALVE", 0}
    };

    for (int i = 0; i < titraValves.size(); ++i) {
        const int r = i / 2;
        const int cBase = (i % 2) * 4;
        auto *vName = new QLabel(titraValves[i].name + ":");
        vName->setStyleSheet("font-weight: 500;");
        auto *openBtn = makeSmallBtn("开", "PrimaryBtn");
        auto *closeBtn = makeSmallBtn("合");
        auto *stLbl = new QLabel();
        setSignalBadge(stLbl, "关闭", false);

        const QString vCode = titraValves[i].code;
        const QString vTitle = titraValves[i].name;
        const quint16 bit209 = titraValves[i].modbusBit209;
        connect(openBtn, &QPushButton::clicked, [this, vCode, vTitle, bit209, stLbl, setSignalBadge]() {
            setSignalBadge(stLbl, "开启", true);
            if (bit209 != 0) {
                writeModbusValveBit(bit209, true, vTitle + " -> 打开");
            } else {
                sendDebugCommand(vCode + "_OPEN", vTitle + " -> 打开");
            }
        });
        connect(closeBtn, &QPushButton::clicked, [this, vCode, vTitle, bit209, stLbl, setSignalBadge]() {
            setSignalBadge(stLbl, "关闭", false);
            if (bit209 != 0) {
                writeModbusValveBit(bit209, false, vTitle + " -> 关闭");
            } else {
                sendDebugCommand(vCode + "_CLOSE", vTitle + " -> 关闭");
            }
        });
        resetCallbacks.append([stLbl, setSignalBadge]() {
            setSignalBadge(stLbl, "关闭", false);
        });

        titraValveGrid->addWidget(vName, r, cBase);
        titraValveGrid->addWidget(openBtn, r, cBase + 1);
        titraValveGrid->addWidget(closeBtn, r, cBase + 2);
        titraValveGrid->addWidget(stLbl, r, cBase + 3);
    }
    titraValveGrid->setColumnStretch(8, 1);
    tcLayout->addLayout(titraValveGrid);
    tcLayout->addStretch();

    // --- 2. 四路柱塞泵调试 (Reg 200–203：圈数，1圈=200uL，0xFFFF=复位) ---
    auto *plungerDbgCard = new QFrame();
    plungerDbgCard->setObjectName("CardFrame");
    auto *pdLayout = new QVBoxLayout(plungerDbgCard);
    pdLayout->setContentsMargins(14, 12, 14, 12);
    pdLayout->setSpacing(10);

    auto *pdTitle = new QLabel("💧 试剂柱塞泵单步调试 (Reg 200–203，1圈=200μL，复位=0xFFFF)");
    pdTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    pdLayout->addWidget(pdTitle);

    auto *pdGrid = new QGridLayout();
    pdGrid->setHorizontalSpacing(10);
    pdGrid->setVerticalSpacing(8);

    struct PumpDbgDef { QString name; quint16 regAddr; };
    const QList<PumpDbgDef> plungerPumps = {
        {"TISAB 缓冲液 [200]", ModbusProtocol::WriteReg::BufferPumpTurns},
        {"H2SO4 溶液 [201]",   ModbusProtocol::WriteReg::H2SO4PumpTurns},
        {"NaF 溶液 [202]",     ModbusProtocol::WriteReg::NaFPumpTurns},
        {"NaCl 溶液 [203]",    ModbusProtocol::WriteReg::NaClPumpTurns}
    };

    for (int i = 0; i < plungerPumps.size(); ++i) {
        auto *pLbl = new QLabel(plungerPumps[i].name);
        pLbl->setStyleSheet("font-weight: bold; color: #00897B;");
        auto *pInitBtn = makeSmallBtn("复位 [0xFFFF]");
        auto *turnsSpin = new QSpinBox();
        turnsSpin->setRange(1, 100);
        turnsSpin->setValue(1);
        turnsSpin->setSuffix(" 圈");
        turnsSpin->setFixedWidth(90);
        auto *runBtn = makeSmallBtn("▶ 启动", "PrimaryBtn");
        auto *resetSig = new QLabel();
        setSignalBadge(resetSig, "复位信号: 已复位", true);

        const quint16 regAddr = plungerPumps[i].regAddr;
        const QString pName = plungerPumps[i].name;
        connect(pInitBtn, &QPushButton::clicked, [this, regAddr, pName, resetSig, setSignalBadge]() {
            setSignalBadge(resetSig, "复位信号: 已复位", true);
            writeModbusReg(regAddr, ModbusProtocol::WriteReg::PumpResetValue,
                           QString("%1 发送复位指令 0xFFFF").arg(pName));
        });
        connect(runBtn, &QPushButton::clicked, [this, regAddr, pName, turnsSpin, resetSig, setSignalBadge]() {
            setSignalBadge(resetSig, "复位信号: 运行中(未复位)", false);
            const quint16 turns = static_cast<quint16>(turnsSpin->value());
            writeModbusReg(regAddr, turns,
                           QString("%1 启动 %2 圈 (%3 μL)").arg(pName).arg(turns).arg(turns * 200));
        });
        resetCallbacks.append([resetSig, setSignalBadge]() {
            setSignalBadge(resetSig, "复位信号: 已复位", true);
        });

        pdGrid->addWidget(pLbl, i, 0);
        pdGrid->addWidget(pInitBtn, i, 1);
        pdGrid->addWidget(turnsSpin, i, 2);
        pdGrid->addWidget(runBtn, i, 3);
        pdGrid->addWidget(resetSig, i, 4);
    }
    pdGrid->setColumnStretch(5, 1);
    pdLayout->addLayout(pdGrid);
    pdLayout->addStretch();

    titraRow->addWidget(titraCtrlCard, 1);
    titraRow->addWidget(plungerDbgCard, 1);
    contentLayout->addLayout(titraRow);

    // =========================================================================
    // 第三部分：硬件调试日志
    // =========================================================================
    auto *dbgLogCard = new QFrame();
    dbgLogCard->setObjectName("CardFrame");
    auto *dlLayout = new QVBoxLayout(dbgLogCard);
    dlLayout->setContentsMargins(14, 10, 14, 10);
    dlLayout->setSpacing(6);

    auto *dlHeader = new QHBoxLayout();
    auto *dlTitle = new QLabel("📜 硬件调试指令与信号反馈日志");
    dlTitle->setStyleSheet("font-size: 13px; font-weight: bold; color: #37474F;");
    auto *dlClearBtn = makeSmallBtn("清空日志");
    dlHeader->addWidget(dlTitle);
    dlHeader->addStretch();
    dlHeader->addWidget(dlClearBtn);
    dlLayout->addLayout(dlHeader);

    m_debugLogEdit = new QPlainTextEdit();
    m_debugLogEdit->setReadOnly(true);
    m_debugLogEdit->setMinimumHeight(110);
    m_debugLogEdit->setMaximumHeight(140);
    m_debugLogEdit->setStyleSheet("background-color: #FAFBFC; border: 1px solid #E4E7ED; border-radius: 5px; "
                                  "font-family: Menlo, Monaco, monospace; font-size: 12px; color: #37474F;");
    dlLayout->addWidget(m_debugLogEdit);
    connect(dlClearBtn, &QPushButton::clicked, m_debugLogEdit, &QPlainTextEdit::clear);

    contentLayout->addWidget(dbgLogCard);

    connect(refreshSigBtn, &QPushButton::clicked, [this]() {
        if (m_client && m_client->isConnected()) {
            m_client->pollHoldingRegisters();
            if (m_debugLogEdit) {
                const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
                m_debugLogEdit->appendPlainText(QString("[%1] [Modbus] 已触发保持寄存器 100–125 立即刷新").arg(ts));
            }
        } else {
            sendDebugCommand("QUERY_ALL_SIGNALS", "刷新所有限位开关、传感器与柱塞泵复位信号");
        }
    });
    connect(stopAllBtn, &QPushButton::clicked, [this, resetCallbacks]() {
        for (const auto &cb : resetCallbacks) cb();
        if (m_client && m_client->isConnected()) {
            m_client->clearAllValveStates();
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::SyringeCmd, 4);
            m_client->writeSingleRegister(ModbusProtocol::WriteReg::HeatingEnable, 0);
        }
        sendDebugCommand("EMERGENCY_STOP_AND_RESET", "已关闭 209 全部阀态、暂停注射泵、停止升温并复位界面状态");
    });

    scrollArea->setWidget(scrollContent);
    rootPageLayout->addWidget(scrollArea, 1);
}

void DebugPage::writeModbusReg(quint16 regAddr, quint16 value, const QString &desc) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    if (m_client && m_client->writeSingleRegister(regAddr, value)) {
        const QString line = QString("[%1] [Modbus FC06] Reg %2 = %3 (0x%4)  | %5")
                                 .arg(ts).arg(regAddr).arg(value)
                                 .arg(value, 4, 16, QChar('0')).toUpper()
                                 .arg(desc);
        if (m_debugLogEdit) m_debugLogEdit->appendPlainText(line);
        emit commLogRequested(QString("Modbus 下发 Reg %1=%2 (%3)").arg(regAddr).arg(value).arg(desc));
    } else {
        if (m_debugLogEdit) {
            m_debugLogEdit->appendPlainText(QString("[%1] [模拟执行] Reg %2 = %3  | %4")
                                                .arg(ts).arg(regAddr).arg(value).arg(desc));
        }
    }
}

void DebugPage::writeModbusValveBit(quint16 bitMask, bool open, const QString &desc) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    if (m_client && m_client->setValveStateBit(bitMask, open)) {
        const quint16 val = m_client->cachedValveState();
        const QString line = QString("[%1] [Modbus FC06] Reg 209 = 0x%2  | %3")
                                 .arg(ts).arg(val, 4, 16, QChar('0')).toUpper().arg(desc);
        if (m_debugLogEdit) m_debugLogEdit->appendPlainText(line);
        emit commLogRequested(QString("Modbus 阀态 Reg 209=0x%1 (%2)")
                                  .arg(val, 4, 16, QChar('0')).toUpper().arg(desc));
    } else {
        if (m_debugLogEdit) {
            m_debugLogEdit->appendPlainText(QString("[%1] [模拟执行] Reg 209 (%2)  | %3")
                                                .arg(ts, open ? "置1" : "清0", desc));
        }
    }
}

void DebugPage::sendDebugCommand(const QString &cmd, const QString &desc) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    if (m_client && m_client->sendRawText((cmd + "\r\n").toUtf8())) {
        if (m_debugLogEdit) {
            m_debugLogEdit->appendPlainText(QString("[%1] [实机下发] %2  (%3)").arg(ts, desc, cmd));
        }
        emit commLogRequested(QString("硬件调试下发 -> %1").arg(cmd));
    } else {
        if (m_debugLogEdit) {
            m_debugLogEdit->appendPlainText(QString("[%1] [模拟执行] %2  (%3)").arg(ts, desc, cmd));
        }
    }
}

void DebugPage::updateTelemetry(const ModbusTelemetry &telemetry) {
    if (m_reg106Label) {
        m_reg106Label->setText(QString("信号字 [106]: 0x%1")
                                   .arg(telemetry.signalWord, 4, 16, QChar('0')).toUpper());
    }
    if (m_ultraSigLabel) {
        // 综合 109（定容完毕）与 106 bit5（超声波传感器执行信号）
        const bool ultraActive = (telemetry.fixedVolDone != 0) ||
                                 ((telemetry.signalWord & ModbusProtocol::Reg106Bit::Ultrasonic) != 0);
        if (ultraActive) {
            m_ultraSigLabel->setText(QString("已到达/触发 [109=%1]").arg(telemetry.fixedVolDone));
            m_ultraSigLabel->setStyleSheet("background-color: #E8F5E9; color: #2E7D32; border: 1px solid #81C784; "
                                           "border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: bold;");
        } else {
            m_ultraSigLabel->setText("未到液位 [109=0]");
            m_ultraSigLabel->setStyleSheet("background-color: #ECEFF1; color: #546E7A; border: 1px solid #CFD8DC; "
                                           "border-radius: 9px; padding: 2px 8px; font-size: 11px;");
        }
    }
}
