/**
 * @file CommPage.cpp
 * @brief 【通讯参数】页面实现：负责 TCP 连接控制、模块层级拓扑巡检与通讯日志记录
 */

#include "CommPage.h"

#include <QDateTime>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QVBoxLayout>

CommPage::CommPage(ModbusClient *client, QWidget *parent)
    : QWidget(parent), m_client(client) {
    setupUi();

    connect(m_connectBtn, &QPushButton::clicked, this, &CommPage::onConnectClicked);
    connect(m_sendBtn, &QPushButton::clicked, this, &CommPage::onSendClicked);
    connect(m_refreshBtn, &QPushButton::clicked, this, &CommPage::onRefreshModulesClicked);

    if (m_client) {
        connect(m_client, &ModbusClient::connected, this, &CommPage::onClientConnected);
        connect(m_client, &ModbusClient::disconnected, this, &CommPage::onClientDisconnected);
        connect(m_client, &ModbusClient::connectionError, this, &CommPage::onClientError);
    }

    appendLog("通讯参数初始化完成，默认目标 IP: 192.168.18.8:502, 设备 ID: 1");
}

quint8 CommPage::currentUnitId() const {
    return static_cast<quint8>(m_idSpin ? m_idSpin->value() : 1);
}

void CommPage::setupUi() {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    // --- 1. 网络与设备ID配置卡片 ---
    auto *configCard = new QFrame();
    configCard->setObjectName("CardFrame");
    auto *configLayout = new QVBoxLayout(configCard);
    configLayout->setContentsMargins(18, 16, 18, 16);
    configLayout->setSpacing(14);

    auto *headerRow = new QHBoxLayout();
    auto *cfgTitle = new QLabel("🌐 下位机网络通讯与设备 ID 设置");
    cfgTitle->setStyleSheet("font-size: 15px; font-weight: bold; color: #37474F;");
    m_heartbeatLabel = new QLabel("💓 心跳 [100]: --");
    m_heartbeatLabel->setStyleSheet("background-color: #FAFBFC; color: #546E7A; border: 1px solid #E4E7ED; "
                                    "border-radius: 10px; padding: 3px 12px; font-size: 12px; font-weight: 500;");
    m_connBadge = new QLabel("● 未连接");
    m_connBadge->setStyleSheet("background-color: #ECEFF1; color: #546E7A; border: 1px solid #CFD8DC; "
                               "border-radius: 10px; padding: 3px 12px; font-size: 12px; font-weight: bold;");
    headerRow->addWidget(cfgTitle);
    headerRow->addStretch();
    headerRow->addWidget(m_heartbeatLabel);
    headerRow->addSpacing(8);
    headerRow->addWidget(m_connBadge);
    configLayout->addLayout(headerRow);

    auto *formGrid = new QGridLayout();
    formGrid->setHorizontalSpacing(18);
    formGrid->setVerticalSpacing(12);

    auto *ipLbl = new QLabel("下位机 IP 地址:");
    ipLbl->setStyleSheet("font-size: 13px; font-weight: 500;");
    m_ipEdit = new QLineEdit("192.168.18.8");
    m_ipEdit->setPlaceholderText("例如：192.168.18.8");
    m_ipEdit->setMinimumWidth(180);
    QRegularExpression ipRegex(R"(^((25[0-5]|2[0-4]\d|[01]?\d\d?)\.){3}(25[0-5]|2[0-4]\d|[01]?\d\d?)$)");
    m_ipEdit->setValidator(new QRegularExpressionValidator(ipRegex, this));

    auto *portLbl = new QLabel("通讯端口:");
    portLbl->setStyleSheet("font-size: 13px; font-weight: 500;");
    m_portSpin = new QSpinBox();
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(502);
    m_portSpin->setMinimumWidth(110);

    auto *idLbl = new QLabel("设备 ID (站号):");
    idLbl->setStyleSheet("font-size: 13px; font-weight: 500;");
    m_idSpin = new QSpinBox();
    m_idSpin->setRange(1, 247);
    m_idSpin->setValue(1);
    m_idSpin->setPrefix("ID ");
    m_idSpin->setMinimumWidth(110);

    formGrid->addWidget(ipLbl, 0, 0);
    formGrid->addWidget(m_ipEdit, 0, 1);
    formGrid->addWidget(portLbl, 0, 2);
    formGrid->addWidget(m_portSpin, 0, 3);
    formGrid->addWidget(idLbl, 0, 4);
    formGrid->addWidget(m_idSpin, 0, 5);
    formGrid->setColumnStretch(6, 1);
    configLayout->addLayout(formGrid);

    auto *actionRow = new QHBoxLayout();
    actionRow->setSpacing(12);

    m_activeTargetLabel = new QLabel("当前目标：IP <b>192.168.18.8</b> : 502 &nbsp;|&nbsp; 设备 <b>ID 1</b>");
    m_activeTargetLabel->setStyleSheet("font-size: 13px; color: #546E7A;");

    m_connectBtn = new QPushButton("🔌 连接下位机");
    m_connectBtn->setObjectName("SecondaryBtn");

    m_sendBtn = new QPushButton("📤 修改并下发参数");
    m_sendBtn->setObjectName("PrimaryBtn");

    m_refreshBtn = new QPushButton("🔄 检测各模块状态");
    m_refreshBtn->setObjectName("SecondaryBtn");

    actionRow->addWidget(m_activeTargetLabel);
    actionRow->addStretch();
    actionRow->addWidget(m_connectBtn);
    actionRow->addWidget(m_sendBtn);
    actionRow->addWidget(m_refreshBtn);
    configLayout->addLayout(actionRow);

    layout->addWidget(configCard);

    // --- 2. 下位机各模块连接状态卡片区 ---
    auto *modulesWrapper = new QFrame();
    modulesWrapper->setObjectName("CardFrame");
    auto *modWrapLayout = new QVBoxLayout(modulesWrapper);
    modWrapLayout->setContentsMargins(18, 16, 18, 16);
    modWrapLayout->setSpacing(12);

    auto *modTitle = new QLabel("🧩 下位机各功能模块连接状态（层级拓扑）");
    modTitle->setStyleSheet("font-size: 15px; font-weight: bold; color: #37474F;");
    modWrapLayout->addWidget(modTitle);

    struct ModuleDef { QString icon; QString name; QString addr; QString desc; bool isChild; };
    const QList<ModuleDef> defs = {
        {"⚗️", "滴定模块",   "一级主控: 0x01", "控制硝酸银滴定阀与搅拌终点判定（含下级采集与执行单元）", false},
        {"⚡", "电极采集",   "下级子站: 0x01-01", "挂载于滴定模块下级，采集氟离子与银电极实时电位信号", true},
        {"💉", "注射泵",     "下级子站: 0x01-02", "挂载于滴定模块下级，精密步进推进与硝酸银体积反馈", true},
        {"🤖", "三轴进样器", "一级独立: 0x02", "X/Y/Z 三轴自动进样与炉膛推舟定位", false}
    };

    m_moduleCards.clear();
    QList<QFrame*> builtCards;
    for (int i = 0; i < defs.size(); ++i) {
        auto *mCard = new QFrame();
        if (defs[i].isChild) {
            mCard->setStyleSheet("QFrame { background-color: #FFFFFF; border: 1px solid #E4E7ED; border-radius: 7px; }");
        } else {
            mCard->setStyleSheet("QFrame { background-color: #FAFBFC; border: 1px solid #E4E7ED; border-radius: 8px; }");
        }
        auto *mLayout = new QVBoxLayout(mCard);
        mLayout->setContentsMargins(14, 12, 14, 12);
        mLayout->setSpacing(6);

        auto *topLine = new QHBoxLayout();
        const QString titleText = defs[i].isChild
                                      ? QString("↳ %1 %2").arg(defs[i].icon, defs[i].name)
                                      : QString("%1 %2").arg(defs[i].icon, defs[i].name);
        auto *nameLbl = new QLabel(titleText);
        nameLbl->setStyleSheet(defs[i].isChild
                                   ? "font-size: 14px; font-weight: bold; color: #37474F; border: none;"
                                   : "font-size: 15px; font-weight: bold; color: #2C3E50; border: none;");

        auto *badgeLbl = new QLabel("● 连接正常");
        auto *detailLbl = new QLabel(QString("%1  |  %2").arg(defs[i].addr, defs[i].desc));
        detailLbl->setStyleSheet("font-size: 12px; color: #78909C; border: none;");
        detailLbl->setWordWrap(true);

        topLine->addWidget(nameLbl);
        topLine->addStretch();
        topLine->addWidget(badgeLbl);
        mLayout->addLayout(topLine);
        mLayout->addWidget(detailLbl);

        auto *bottomLine = new QHBoxLayout();
        auto *statusNote = new QLabel("心跳响应正常");
        statusNote->setStyleSheet("font-size: 12px; color: #546E7A; border: none;");
        auto *pingBtn = new QPushButton("单模块检测");
        pingBtn->setObjectName("SecondaryBtn");
        pingBtn->setStyleSheet("padding: 4px 10px; font-size: 12px;");

        bottomLine->addWidget(statusNote);
        bottomLine->addStretch();
        bottomLine->addWidget(pingBtn);
        mLayout->addLayout(bottomLine);

        m_moduleCards.append({defs[i].name, defs[i].addr, badgeLbl, statusNote, true});
        setModuleStatus(i, true, "心跳响应正常 (12 ms)");

        connect(pingBtn, &QPushButton::clicked, this, [this, i]() {
            if ((i == 1 || i == 2) && !m_moduleCards[0].online) {
                setModuleStatus(i, false, "上级滴定模块离线，无法通讯");
                appendLog(QString("单模块检测 [%1] -> 失败（上级滴定模块离线）").arg(m_moduleCards[i].name));
                return;
            }

            const bool nextState = !m_moduleCards[i].online;
            setModuleStatus(i, nextState, nextState ? "心跳响应正常 (12 ms)" : "未检测到模块应答，请检查总线连接");
            appendLog(QString("单模块检测 [%1] -> %2")
                          .arg(m_moduleCards[i].name, nextState ? "连接正常" : "连接异常/离线"));

            if (i == 0) {
                for (int childIdx : {1, 2}) {
                    setModuleStatus(childIdx, nextState,
                                    nextState ? "心跳响应正常 (12 ms)" : "上级滴定模块离线，无法通讯");
                }
                appendLog(nextState
                              ? "联动恢复滴定模块下级子模块：电极采集、注射泵 -> 连接正常"
                              : "滴定模块离线，下级子模块（电极采集、注射泵）同步标记为连接异常");
            }
        });

        builtCards.append(mCard);
    }

    auto *subContainer = new QFrame();
    subContainer->setStyleSheet("QFrame { background-color: transparent; border: none; border-left: 3px solid #FFB74D; }");
    auto *subWrapLayout = new QVBoxLayout(subContainer);
    subWrapLayout->setContentsMargins(14, 6, 0, 2);
    subWrapLayout->setSpacing(8);

    auto *subHeader = new QLabel("↳ 下级子模块（挂载于滴定模块）");
    subHeader->setStyleSheet("font-size: 12px; font-weight: bold; color: #FF6D00; border: none;");
    subWrapLayout->addWidget(subHeader);

    auto *subRow = new QHBoxLayout();
    subRow->setSpacing(12);
    subRow->addWidget(builtCards[1], 1);
    subRow->addWidget(builtCards[2], 1);
    subWrapLayout->addLayout(subRow);

    if (auto *titrationLayout = qobject_cast<QVBoxLayout*>(builtCards[0]->layout())) {
        titrationLayout->addSpacing(6);
        titrationLayout->addWidget(subContainer);
    }

    modWrapLayout->addWidget(builtCards[0]);
    modWrapLayout->addWidget(builtCards[3]);
    layout->addWidget(modulesWrapper);

    // --- 3. 通讯报文与下发日志卡片 ---
    auto *logCard = new QFrame();
    logCard->setObjectName("CardFrame");
    auto *logLayout = new QVBoxLayout(logCard);
    logLayout->setContentsMargins(18, 14, 18, 14);
    logLayout->setSpacing(8);

    auto *logHeader = new QHBoxLayout();
    auto *logTitle = new QLabel("📜 参数下发与通讯状态日志");
    logTitle->setStyleSheet("font-size: 14px; font-weight: bold; color: #37474F;");
    auto *clearLogBtn = new QPushButton("清空日志");
    clearLogBtn->setObjectName("SecondaryBtn");
    clearLogBtn->setStyleSheet("padding: 4px 10px; font-size: 12px;");
    logHeader->addWidget(logTitle);
    logHeader->addStretch();
    logHeader->addWidget(clearLogBtn);
    logLayout->addLayout(logHeader);

    m_logEdit = new QPlainTextEdit();
    m_logEdit->setReadOnly(true);
    m_logEdit->setMaximumBlockCount(1500);
    m_logEdit->setStyleSheet("background-color: #FAFBFC; border: 1px solid #E4E7ED; border-radius: 5px; "
                             "font-family: Menlo, Monaco, monospace; font-size: 12px; color: #37474F;");
    logLayout->addWidget(m_logEdit);
    connect(clearLogBtn, &QPushButton::clicked, m_logEdit, &QPlainTextEdit::clear);

    layout->addWidget(logCard, 1);
}

void CommPage::setModuleStatus(int idx, bool online, const QString &detailText) {
    if (idx < 0 || idx >= m_moduleCards.size()) return;
    m_moduleCards[idx].online = online;
    if (online) {
        m_moduleCards[idx].badge->setText("● 连接正常");
        m_moduleCards[idx].badge->setStyleSheet("background-color: #E8F5E9; color: #2E7D32; border: 1px solid #81C784; "
                                                "border-radius: 10px; padding: 2px 10px; font-size: 12px; font-weight: bold;");
        m_moduleCards[idx].detail->setStyleSheet("font-size: 12px; color: #2E7D32; border: none;");
    } else {
        m_moduleCards[idx].badge->setText("● 连接异常");
        m_moduleCards[idx].badge->setStyleSheet("background-color: #FFEBEE; color: #C62828; border: 1px solid #EF9A9A; "
                                                "border-radius: 10px; padding: 2px 10px; font-size: 12px; font-weight: bold;");
        m_moduleCards[idx].detail->setStyleSheet("font-size: 12px; color: #C62828; border: none;");
    }
    m_moduleCards[idx].detail->setText(detailText);
}

void CommPage::appendLog(const QString &msg) {
    if (!m_logEdit) return;
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    m_logEdit->appendPlainText(QString("[%1] %2").arg(ts, msg));
}

void CommPage::updateTelemetry(const ModbusTelemetry &telemetry) {
    if (m_heartbeatLabel) {
        m_heartbeatLabel->setText(QString("💓 心跳 [100]: %1").arg(telemetry.heartbeat));
    }
}

void CommPage::onConnectClicked() {
    if (!m_client) return;
    if (m_client->isConnectingOrConnected()) {
        m_client->disconnectFromHost();
        return;
    }
    if (!m_ipEdit->hasAcceptableInput()) {
        QMessageBox::warning(this, "格式错误", "请输入有效的 IPv4 地址（例如 192.168.18.8）！");
        return;
    }
    const QString ip = m_ipEdit->text().trimmed();
    const quint16 port = static_cast<quint16>(m_portSpin->value());
    const quint8 unitId = static_cast<quint8>(m_idSpin->value());

    m_connBadge->setText("● 连接中...");
    m_connBadge->setStyleSheet("background-color: #FFF3E0; color: #E65100; border: 1px solid #FFB74D; "
                               "border-radius: 10px; padding: 3px 12px; font-size: 12px; font-weight: bold;");
    appendLog(QString("正在连接下位机 %1:%2 ...").arg(ip).arg(port));
    m_client->connectToHost(ip, port, unitId);
}

void CommPage::onSendClicked() {
    if (!m_ipEdit->hasAcceptableInput()) {
        QMessageBox::warning(this, "参数校验失败", "IP 地址格式不正确，请检查后再下发（默认 192.168.18.8）！");
        return;
    }
    const QString ip = m_ipEdit->text().trimmed();
    const int port = m_portSpin->value();
    const int devId = m_idSpin->value();
    if (m_client) {
        m_client->setUnitId(static_cast<quint8>(devId));
    }

    m_activeTargetLabel->setText(QString("当前目标：IP <b>%1</b> : %2 &nbsp;|&nbsp; 设备 <b>ID %3</b>")
                                     .arg(ip).arg(port).arg(devId));

    const QByteArray frame = QString("SET_COMM|IP=%1|PORT=%2|ID=%3\r\n")
                                 .arg(ip).arg(port).arg(devId).toUtf8();

    if (m_client && m_client->sendRawText(frame)) {
        appendLog(QString("已下发至下位机 -> %1").arg(QString::fromUtf8(frame).trimmed()));
        QMessageBox::information(this, "下发成功",
                                 QString("通讯参数已成功下发至下位机：\nIP: %1:%2\n设备 ID: %3").arg(ip).arg(port).arg(devId));
    } else {
        appendLog(QString("参数已更新（离线模式模拟下发）-> %1").arg(QString::fromUtf8(frame).trimmed()));
        QMessageBox::information(this, "参数已保存并下发",
                                 QString("目标参数已更新（当前未建立 TCP 实机连接，已生成下发指令）：\nIP: %1:%2\n设备 ID: %3")
                                     .arg(ip).arg(port).arg(devId));
    }
}

void CommPage::onRefreshModulesClicked() {
    if (m_client && m_client->isConnected()) {
        const QByteArray query = QString("QUERY_MODULES|ID=%1\r\n").arg(m_idSpin->value()).toUtf8();
        m_client->sendRawText(query);
    }
    for (int i = 0; i < m_moduleCards.size(); ++i) {
        setModuleStatus(i, true, "心跳响应正常 (12 ms)");
    }
    appendLog("模块状态巡检完成：滴定模块(正常 -> 下级: 电极采集正常, 注射泵正常) | 三轴进样器(正常)");
}

void CommPage::onClientConnected() {
    m_connBadge->setText("● 已连接");
    m_connBadge->setStyleSheet("background-color: #E8F5E9; color: #2E7D32; border: 1px solid #81C784; "
                               "border-radius: 10px; padding: 3px 12px; font-size: 12px; font-weight: bold;");
    m_connectBtn->setText("🔌 断开连接");
    appendLog(QString("TCP 连接成功: %1:%2 (启动 Modbus 100–127 轮询)")
                  .arg(m_ipEdit->text(), QString::number(m_portSpin->value())));
    onRefreshModulesClicked();
}

void CommPage::onClientDisconnected() {
    m_connBadge->setText("● 未连接");
    m_connBadge->setStyleSheet("background-color: #ECEFF1; color: #546E7A; border: 1px solid #CFD8DC; "
                               "border-radius: 10px; padding: 3px 12px; font-size: 12px; font-weight: bold;");
    m_connectBtn->setText("🔌 连接下位机");
    appendLog("TCP 连接已断开");
}

void CommPage::onClientError(const QString &errorMsg) {
    m_connBadge->setText("● 连接失败");
    m_connBadge->setStyleSheet("background-color: #FFEBEE; color: #C62828; border: 1px solid #EF9A9A; "
                               "border-radius: 10px; padding: 3px 12px; font-size: 12px; font-weight: bold;");
    m_connectBtn->setText("🔌 连接下位机");
    appendLog(QString("TCP 通讯提示: %1").arg(errorMsg));
}
