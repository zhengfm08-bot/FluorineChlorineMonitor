/**
 * @file ChartAxisHelper.h
 * @brief QtCharts 坐标轴动态自适应缩放辅助工具
 *
 * 根据当前曲线数据点的实际数值范围自动调整 X/Y 轴刻度与范围，
 * 并调用 applyNiceNumbers() 保证刻度标签整洁易读。
 */

#pragma once

#include <QList>
#include <QPointF>
#include <QtCharts/QValueAxis>
#include <QtCharts/QXYSeries>
#include <algorithm>
#include <cmath>
#include <limits>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
using namespace QtCharts;
#endif

namespace ChartAxisHelper {

/**
 * @brief 根据绑定序列中的实际数据动态调整坐标轴刻度范围
 * @param axis             目标 QValueAxis 坐标轴
 * @param seriesList       绑定到该坐标轴的数据序列列表
 * @param isXAxis          true 表示取 X 值，false 表示取 Y 值
 * @param padRatio         跨度上下扩展比例（例如 0.08 表示扩展 8%）
 * @param minHalfSpan      数据全相同或仅单个点时的最小半跨度
 * @param clampNonNegative 若所有数据点均 >= 0，是否将下限钳位在 >= 0（如时间、体积、功率）
 */
inline void autoScaleAxis(QValueAxis *axis,
                          const QList<QXYSeries *> &seriesList,
                          bool isXAxis,
                          double padRatio = 0.08,
                          double minHalfSpan = 1.0,
                          bool clampNonNegative = false) {
    if (!axis) return;

    bool hasData = false;
    double minVal = std::numeric_limits<double>::max();
    double maxVal = std::numeric_limits<double>::lowest();

    for (const QXYSeries *series : seriesList) {
        if (!series || !series->isVisible()) continue;
        const int count = series->count();
        for (int i = 0; i < count; ++i) {
            const QPointF pt = series->at(i);
            const double v = isXAxis ? pt.x() : pt.y();
            if (!std::isfinite(v)) continue;
            if (!hasData) {
                minVal = v;
                maxVal = v;
                hasData = true;
            } else {
                minVal = std::min(minVal, v);
                maxVal = std::max(maxVal, v);
            }
        }
    }

    if (!hasData) return;

    double low = minVal;
    double high = maxVal;
    const double span = maxVal - minVal;

    if (span <= 1e-9) {
        const double half = std::max(minHalfSpan, std::abs(minVal) * 0.05);
        low = minVal - half;
        high = maxVal + half;
    } else {
        const double pad = std::max(minHalfSpan * 0.1, span * padRatio);
        low = minVal - pad;
        high = maxVal + pad;
    }

    if (clampNonNegative && minVal >= 0.0 && low < 0.0) {
        low = 0.0;
    }

    if (high <= low) {
        high = low + minHalfSpan;
    }

    axis->setRange(low, high);
    axis->applyNiceNumbers();
}

} // namespace ChartAxisHelper
