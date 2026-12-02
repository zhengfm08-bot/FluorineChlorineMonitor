/**
 * @file StandardsMethodsPage.h
 * @brief 【标样和方法】页面头文件
 *
 * 提供氟标样表框（仅含名称、干基值 μg/g）和氯标样表框（仅含名称、干基值 %），
 * 支持各自的新增与删除；提供方法列框（名称、氟曲线一次系数/截距、氯曲线一次系数/截距）。
 * 拟合曲线的数据点由【实验界面】选取已完成滴定的标样结果传入，
 * 并自动带入当天或最近的 Fk 斜率与 Clt 终点电压参与计算。
 */

#pragma once

#include "models/ExperimentModels.h"

#include <QComboBox>
#include <QLabel>
#include <QList>
#include <QPointF>
#include <QPushButton>
#include <QStringList>
#include <QTableWidget>
#include <QWidget>
#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QScatterSeries>
#include <QtCharts/QValueAxis>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
using namespace QtCharts;
#endif

/**
 * @brief 标样与分析方法管理页面
 */
class StandardsMethodsPage : public QWidget {
    Q_OBJECT

public:
    explicit StandardsMethodsPage(QWidget *parent = nullptr);

    /// 根据标样名称查询氟标样干基真值 (μg/g)，若存在返回 true
    bool findFluorineStandard(const QString &name, double &outDryUgG) const;

    /// 根据标样名称查询氯标样干基真值 (%)，若存在返回 true
    bool findChlorineStandard(const QString &name, double &outDryPct) const;

    /// 获取所有已定义的方法名称列表
    QStringList methodNames() const;

    /// 获取所有已登记的标样名称列表（合并氟标样与氯标样，去重保序）
    QStringList standardNames() const;

    /// 获取指定名称方法的线性参数；若未找到返回 valid=false
    ExperimentModels::AnalysisMethodParams methodParams(const QString &name) const;

    /// 获取当前在方法列框中选中的方法名称（无选中时默认第一个）
    QString selectedMethodName() const;

    /**
     * @brief 使用实验界面选中的已完成标样结果（实测值, 真值）拟合当前或指定方法曲线
     * @param targetMethodName 目标方法名称（为空则使用当前选中方法）
     * @param fPoints  氟标样点列表：x=实测值 (μg/g), y=真值 (μg/g)
     * @param clPoints 氯标样点列表：x=实测值 (%), y=真值 (%)
     * @return 更新后的方法参数（包含拟合得到的系数与截距）
     */
    ExperimentModels::AnalysisMethodParams fitFromExperimentSamples(
        const QString &targetMethodName,
        const QList<QPointF> &fPoints,
        const QList<QPointF> &clPoints);

public slots:
    /// 接收当天或最近的 Fk+Clt 测试基准值并刷新顶部状态提示
    void applyFkCltRecord(const ExperimentModels::FkCltRecord &record);

signals:
    /// 请求从实验界面同步当天或最近的 Fk+Clt 测试记录
    void syncFkCltRequested();

    /// 当方法列表发生增删或名称变更时发出通知
    void methodsChanged(const QStringList &names);

    /// 当氟/氯标样列表发生增删或名称变更时发出通知
    void standardsChanged(const QStringList &names);

private slots:
    void onAddFluorineStandard();
    void onDeleteFluorineStandard();
    void onAddChlorineStandard();
    void onDeleteChlorineStandard();
    void onAddMethod();
    void onDeleteMethod();
    void onChartTypeChanged(int index);

private:
    void setupUi();
    void setupChart();
    void initDefaultData();

    void appendFluorineRow(const QString &name, double trueDryUgG, int dbId = -1);
    void appendChlorineRow(const QString &name, double trueDryPct, int dbId = -1);
    void appendMethodRow(const QString &name, double fSlope, double fIntercept,
                         double clSlope, double clIntercept, int dbId = -1);

    void updateFitChartPreview();

    ExperimentModels::FkCltRecord m_activeFkClt; ///< 当前带入计算的 Fk/Clt 基准值
    QList<QPointF> m_lastFittedFPoints;          ///< 最近一次拟合使用的氟标样点 (实测, 真值)
    QList<QPointF> m_lastFittedClPoints;         ///< 最近一次拟合使用的氯标样点 (实测, 真值)
    bool m_isUpdatingTables = false;

    // 顶部基准与操作控件
    QLabel *m_fkCltStatusLabel = nullptr;
    QPushButton *m_syncFkCltBtn = nullptr;

    // 氟标样表框（名称、干基值 μg/g）
    QTableWidget *m_fStdTable = nullptr;
    QPushButton *m_fAddBtn = nullptr;
    QPushButton *m_fDelBtn = nullptr;

    // 氯标样表框（名称、干基值 %）
    QTableWidget *m_clStdTable = nullptr;
    QPushButton *m_clAddBtn = nullptr;
    QPushButton *m_clDelBtn = nullptr;

    // 方法列框（名称、氟一次系数/截距、氯一次系数/截距）
    QTableWidget *m_methodTable = nullptr;
    QPushButton *m_methodAddBtn = nullptr;
    QPushButton *m_methodDelBtn = nullptr;

    // 实测值–真值拟合曲线预览图
    QComboBox *m_chartModeCombo = nullptr;
    QLabel *m_fitEquationLabel = nullptr;
    QChartView *m_fitChartView = nullptr;
    QChart *m_fitChart = nullptr;
    QScatterSeries *m_scatterSeries = nullptr;
    QLineSeries *m_fitLineSeries = nullptr;
    QValueAxis *m_axisX = nullptr;
    QValueAxis *m_axisY = nullptr;
};
