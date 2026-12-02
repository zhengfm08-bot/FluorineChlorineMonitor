/**
 * @file ExperimentPage.h
 * @brief 【实验界面】头文件
 *
 * 包含顶部实验控制栏（含“重新计算”与“标样拟合”按钮）、样品检测任务与结果数据表
 * （含“方法”选择列、空干基/干基换算、表头右键自定义显示列、行右键切换状态标记）、
 * 氟/氯实时双曲线区，以及右侧设备运行状态与滴定流程实时监控面板。
 */

#pragma once

#include "comm/ModbusClient.h"
#include "db/DatabaseManager.h"
#include "models/ExperimentModels.h"
#include "workflow/TitrationWorkflow.h"

#include <QDate>
#include <QFrame>
#include <QLabel>
#include <QList>
#include <QPointF>
#include <QPushButton>
#include <QStringList>
#include <QTableWidget>
#include <QTimer>
#include <QWidget>
#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QScatterSeries>
#include <QtCharts/QValueAxis>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
using namespace QtCharts;
#endif

class StandardsMethodsPage;
class ParamsPage;
struct ExperimentRecord;

/**
 * @brief 实验主界面类
 */
class ExperimentPage : public QWidget {
    Q_OBJECT

public:
    explicit ExperimentPage(ModbusClient *client, QWidget *parent = nullptr);

    /// 绑定【标样和方法】页面，用于读取标样真值、方法列表与触发拟合
    void setStandardsMethodsPage(StandardsMethodsPage *page);

    /// 绑定【参数设置】页面，用于读取滴定流程参数（定容/TISAB/滴定模式/稳定阈值等）
    void setParamsPage(ParamsPage *page);

    /// 获取当天或最近一次已完成的 Fk+Clt 测试基准值（斜率与终点电压）
    ExperimentModels::FkCltRecord latestFkCltRecord(const QDate &targetDate = QDate::currentDate()) const;

signals:
    /// 当 Fk+Clt 基准值新增、修改或删除时触发
    void fkCltChanged(const ExperimentModels::FkCltRecord &record);

public slots:
    /// 接收下位机 Modbus 遥测数据，刷新右侧状态面板、滴定状态机与实时曲线
    void updateTelemetry(int sampleTick, const ModbusTelemetry &telemetry,
                         double syringeTotalVolMl, int syringeTotalSteps);

    /// 当【标样和方法】页面方法列表变化时，同步刷新表格各行的方法下拉框
    void syncMethodChoices(const QStringList &methodNames);

    /// 当【标样和方法】页面氟/氯标样列表变化时，同步刷新表格“标样测试”行的样品名称下拉框
    void syncStandardChoices(const QStringList &standardNames);

private slots:
    void onAddSampleClicked();                  ///< 直接在表格末尾新增一行（继承上一样的名称和水份）
    void onDeleteSampleClicked();               ///< 删除当前选中的样品行
    void onRecalculateClicked();                ///< 按所选方法与最新 Fk/Clt 重新计算选中样品
    void onFitStandardsClicked();               ///< 选取已完成滴定的标样拟合曲线并替换实测值
    void onTableContextMenu(const QPoint &pos); ///< 数据行右键状态切换菜单
    void onHeaderContextMenu(const QPoint &pos);///< 表头右键自定义显示列菜单
    void onSimulateStep();                      ///< 模拟实验波形定时器步进

private:
    void setupUi();
    void setupCharts();
    void setupConnections();

    QLabel* createStatusItem(const QString &title, const QString &initVal);
    QFrame* createDivider();
    QWidget* createStatusBadge(const QString &status);

    void setRowStatus(int row, const QString &status);
    int findNextPendingRow() const;
    void loadRecordsFromDatabase();
    void syncRowToDatabase(int row) const;
    void appendTableRow(const ExperimentRecord &rec);
    void applyRowTestTypeWidgets(int row, const QString &testType, bool isInteractiveChange = false);
    int findWidgetRow(QWidget *w, int col) const;
    QStringList currentStandardNames() const;
    QStringList currentMethodNames() const;
    void editRowRemark(int row);
    void reindexTableRows();

    QString rowTestType(int row) const;
    QString rowSampleName(int row) const;
    QString rowCupChannel(int row) const;
    void setRowCupChannel(int row, const QString &cupText);
    QString rowMethodName(int row) const;
    void setRowMethodName(int row, const QString &methodName);
    QList<int> selectedRowsSorted() const;

    void switchFChartToMeasurementMode();
    double switchFChartToCalibrationMode(const QList<QPointF> &calibPoints);
    void updateFChartAxes();
    void updateClChartAxes();

    // 顶部控制按钮
    QPushButton *m_startStopBtn = nullptr;
    QPushButton *m_heatCoolBtn = nullptr;
    QPushButton *m_initBtn = nullptr;
    QPushButton *m_addSampleBtn = nullptr;
    QPushButton *m_delSampleBtn = nullptr;
    QPushButton *m_recalcBtn = nullptr;
    QPushButton *m_fitStdBtn = nullptr;
    QPushButton *m_simDemoBtn = nullptr;

    // 样品任务与结果数据表
    QTableWidget *m_resultTable = nullptr;

    // 氟 (F) 测量与校准曲线控件
    QChartView *m_fChartView = nullptr;
    QChart *m_fChart = nullptr;
    QLineSeries *m_fVoltageSeries = nullptr;
    QScatterSeries *m_fCalibScatterSeries = nullptr;
    QLineSeries *m_fCalibFitSeries = nullptr;
    QValueAxis *m_fAxisX = nullptr;
    QValueAxis *m_fAxisY = nullptr;

    // 氯 (Cl) 双Y轴滴定曲线控件
    QChartView *m_clChartView = nullptr;
    QLineSeries *m_clVoltageSeries = nullptr;
    QLineSeries *m_clDerivativeSeries = nullptr;
    QValueAxis *m_clAxisX = nullptr;
    QValueAxis *m_clAxisYVoltage = nullptr;
    QValueAxis *m_clAxisYDeriv = nullptr;

    // 右侧设备运行状态指标标签
    QLabel *m_furnaceTempLabel = nullptr;
    QLabel *m_o2FlowLabel = nullptr;
    QLabel *m_carrierFlowLabel = nullptr;
    QLabel *m_pumpPosLabel = nullptr;
    QLabel *m_stirrerSpeedLabel = nullptr;
    QLabel *m_electrodeLiveLabel = nullptr;
    QLabel *m_workflowStepLabel = nullptr;

    // 关联页面与运行状态
    ModbusClient *m_client = nullptr;
    StandardsMethodsPage *m_standardsPage = nullptr;
    ParamsPage *m_paramsPage = nullptr;
    TitrationWorkflow *m_titrationWorkflow = nullptr;
    bool m_isRunning = false;
    bool m_isHeating = false;
    bool m_isLoadingFromDb = false;
    bool m_isUpdatingTable = false;
    int m_simTick = 0;
    QList<ClTitrationPoint> m_simClPoints;
    int m_activeTestRow = -1;
    int m_workflowTargetRow = -1;
    int m_nextCupChannel = 1;
    QTimer *m_simTimer = nullptr;
};
