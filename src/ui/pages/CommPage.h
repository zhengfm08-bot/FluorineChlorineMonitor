/**
 * @file CommPage.h
 * @brief 【通讯参数】页面头文件
 *
 * 提供下位机 IP 地址、端口与设备站号 (Unit ID) 配置，
 * 展示“滴定模块（含下级电极采集、注射泵）+ 三轴进样器”的层级拓扑状态，
 * 并实时记录 TCP 通讯与参数下发日志。
 */

#pragma once

#include "comm/ModbusClient.h"

#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QWidget>

/**
 * @brief 通讯参数管理页面
 */
class CommPage : public QWidget {
    Q_OBJECT

public:
    explicit CommPage(ModbusClient *client, QWidget *parent = nullptr);

    /// 向通讯日志框追加一条带时间戳的记录
    void appendLog(const QString &msg);

    /// 获取当前界面配置的设备站号 (Unit ID)
    quint8 currentUnitId() const;

public slots:
    /// 根据下位机 Modbus 遥测数据刷新心跳显示 [Reg 100]
    void updateTelemetry(const ModbusTelemetry &telemetry);

private slots:
    void onConnectClicked();         ///< 连接 / 断开下位机按钮槽函数
    void onSendClicked();            ///< 修改并下发通讯参数按钮槽函数
    void onRefreshModulesClicked();  ///< 巡检各功能模块连接状态
    void onClientConnected();        ///< TCP 连接成功回调
    void onClientDisconnected();     ///< TCP 连接断开回调
    void onClientError(const QString &errorMsg); ///< TCP 异常提示回调

private:
    /// 单个硬件模块状态卡片的控件集合
    struct ModuleCardWidgets {
        QString name;     ///< 模块名称
        QString subAddr;  ///< 模块总线地址描述
        QLabel *badge;    ///< 右上角在线/异常状态徽章
        QLabel *detail;   ///< 底部心跳与异常详情文本
        bool online;      ///< 当前是否在线
    };

    void setupUi();
    /// 更新指定索引模块的在线状态徽章与详情提示
    void setModuleStatus(int idx, bool online, const QString &detailText);

    ModbusClient *m_client;
    QLineEdit *m_ipEdit = nullptr;              ///< 下位机 IPv4 输入框
    QSpinBox *m_portSpin = nullptr;             ///< 通讯端口输入框（默认 502）
    QSpinBox *m_idSpin = nullptr;               ///< Modbus 站号输入框（1–247）
    QLabel *m_activeTargetLabel = nullptr;      ///< 当前目标连接摘要标签
    QLabel *m_connBadge = nullptr;              ///< 连接状态徽章
    QLabel *m_heartbeatLabel = nullptr;         ///< 实时心跳计数标签
    QPushButton *m_connectBtn = nullptr;        ///< 连接/断开按钮
    QPushButton *m_sendBtn = nullptr;           ///< 下发参数按钮
    QPushButton *m_refreshBtn = nullptr;        ///< 巡检模块按钮
    QPlainTextEdit *m_logEdit = nullptr;        ///< 通讯报文与下发日志输出框
    QList<ModuleCardWidgets> m_moduleCards;     ///< 模块拓扑卡片列表（0=滴定, 1=电极, 2=注射泵, 3=三轴）
};
