/**
 * @file SchematicView.h
 * @brief 交互式原理图画布与可点击器件节点组件
 */

#pragma once

#include <QColor>
#include <QGraphicsObject>
#include <QGraphicsView>
#include <QHash>
#include <QPointF>
#include <QRectF>
#include <QString>

/**
 * @brief 原理图节点显示状态枚举
 */
enum class SchematicNodeState {
    Off,     ///< 关闭 / 未触发 / 待机（灰蓝）
    On,      ///< 开启 / 正常触发 / 有水 / 到原点（绿色）
    Warn,    ///< 运行中 / 加热中 / 到位 / 2号杯（橙色）
    Info,    ///< 实时模拟量读数（天蓝）
    Pending  ///< 已选中待执行 / 联动预设状态（紫色高亮）
};

/**
 * @brief 叠加在原理图指定坐标上的交互式器件节点
 */
class SchematicNodeItem : public QGraphicsObject {
    Q_OBJECT

public:
    SchematicNodeItem(const QString &id,
                      const QString &title,
                      const QString &tooltip,
                      const QPointF &scenePos,
                      bool isToggleable = false,
                      QGraphicsItem *parent = nullptr);

    QString id() const { return m_id; }
    bool isToggleable() const { return m_toggleable; }

    void setDisplay(const QString &statusText, SchematicNodeState state);
    void setSelectedNode(bool selected);

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

signals:
    void nodeClicked(const QString &nodeId);

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent *event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent *event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;

private:
    void updateGeometry();

    QString m_id;
    QString m_title;
    QString m_statusText;
    SchematicNodeState m_state = SchematicNodeState::Off;
    bool m_toggleable = false;
    bool m_hovered = false;
    bool m_selected = false;
    QRectF m_rect;
};

/**
 * @brief 支持缩放、平移和节点交互的原理图视图
 */
class SchematicView : public QGraphicsView {
    Q_OBJECT

public:
    explicit SchematicView(const QString &imageResourcePath, QWidget *parent = nullptr);

    /// 添加一个原理图交互节点（coord 为原理图原始 1122.67 x 793.33 坐标系下的中心点）
    SchematicNodeItem *addNode(const QString &id,
                               const QString &title,
                               const QString &tooltip,
                               const QPointF &coord,
                               bool isToggleable = false);

    /// 更新指定节点的状态文本与颜色
    void updateNode(const QString &id, const QString &statusText, SchematicNodeState state);

    /// 高亮选中指定节点（传入空字符串取消选中）
    void setSelectedNode(const QString &id);

public slots:
    void fitSchematic();
    void zoomInView();
    void zoomOutView();

signals:
    void nodeClicked(const QString &nodeId);

protected:
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QGraphicsScene *m_scene = nullptr;
    QRectF m_logicalRect;
    QHash<QString, SchematicNodeItem *> m_nodes;
    bool m_hasUserZoomed = false;
};
