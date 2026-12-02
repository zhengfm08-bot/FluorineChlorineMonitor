/**
 * @file SchematicView.cpp
 * @brief 交互式原理图画布与可点击器件节点组件实现
 */

#include "SchematicView.h"

#include <QCursor>
#include <QFont>
#include <QFontMetricsF>
#include <QGraphicsPixmapItem>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QResizeEvent>
#include <QWheelEvent>

// 原理图统一逻辑坐标系尺寸（对应 SVG viewBox: 1122.6667 x 793.33331）
static constexpr qreal kSchematicWidth  = 1122.67;
static constexpr qreal kSchematicHeight = 793.33;

SchematicNodeItem::SchematicNodeItem(const QString &id,
                                     const QString &title,
                                     const QString &tooltip,
                                     const QPointF &scenePos,
                                     bool isToggleable,
                                     QGraphicsItem *parent)
    : QGraphicsObject(parent),
      m_id(id),
      m_title(title),
      m_toggleable(isToggleable) {
    setPos(scenePos);
    setAcceptHoverEvents(true);
    setCursor(Qt::PointingHandCursor);
    setToolTip(tooltip);
    setZValue(10.0);
    updateGeometry();
}

void SchematicNodeItem::setDisplay(const QString &statusText, SchematicNodeState state) {
    if (m_statusText == statusText && m_state == state) return;
    prepareGeometryChange();
    m_statusText = statusText;
    m_state = state;
    updateGeometry();
    update();
}

void SchematicNodeItem::setSelectedNode(bool selected) {
    if (m_selected == selected) return;
    m_selected = selected;
    setZValue(selected ? 20.0 : 10.0);
    update();
}

void SchematicNodeItem::updateGeometry() {
    QFont titleFont("PingFang SC", 8, QFont::Bold);
    QFont valFont("PingFang SC", 8, QFont::Medium);
    QFontMetricsF fmTitle(titleFont);
    QFontMetricsF fmVal(valFont);

    const qreal w1 = fmTitle.horizontalAdvance(m_title);
    const qreal w2 = m_statusText.isEmpty() ? 0.0 : fmVal.horizontalAdvance(m_statusText);
    const qreal dotSpace = 12.0;
    const qreal padX = 14.0;
    const qreal w = qMax(54.0, qMax(w1 + dotSpace, w2) + padX);
    const qreal h = m_statusText.isEmpty() ? 22.0 : 32.0;
    m_rect = QRectF(-w / 2.0, -h / 2.0, w, h);
}

QRectF SchematicNodeItem::boundingRect() const {
    return m_rect.adjusted(-4, -4, 4, 4);
}

void SchematicNodeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
    painter->setRenderHint(QPainter::Antialiasing);

    QColor bgColor("#ECEFF1");
    QColor borderColor("#B0BEC5");
    QColor textColor("#37474F");
    QColor dotColor("#78909C");

    switch (m_state) {
    case SchematicNodeState::On:
        bgColor     = QColor(232, 245, 233, 238);
        borderColor = QColor("#43A047");
        textColor   = QColor("#1B5E20");
        dotColor    = QColor("#2E7D32");
        break;
    case SchematicNodeState::Warn:
        bgColor     = QColor(255, 243, 224, 242);
        borderColor = QColor("#FB8C00");
        textColor   = QColor("#E65100");
        dotColor    = QColor("#EF6C00");
        break;
    case SchematicNodeState::Info:
        bgColor     = QColor(227, 242, 253, 238);
        borderColor = QColor("#1E88E5");
        textColor   = QColor("#0D47A1");
        dotColor    = QColor("#1976D2");
        break;
    case SchematicNodeState::Pending:
        bgColor     = QColor(243, 229, 245, 246);
        borderColor = QColor("#8E24AA");
        textColor   = QColor("#6A1B9A");
        dotColor    = QColor("#8E24AA");
        break;
    case SchematicNodeState::Off:
    default:
        bgColor     = QColor(244, 246, 249, 235);
        borderColor = QColor("#B0BEC5");
        textColor   = QColor("#455A64");
        dotColor    = QColor("#90A4AE");
        break;
    }

    if (m_selected) {
        borderColor = QColor("#FF6D00");
    } else if (m_hovered) {
        borderColor = QColor("#FF8F00");
    }

    // 柔和阴影
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, m_selected ? 45 : 22));
    painter->drawRoundedRect(m_rect.translated(0, 1.5), 6, 6);

    // 徽章底框
    QPen pen(borderColor, m_selected ? 2.2 : (m_hovered ? 1.8 : 1.1));
    painter->setPen(pen);
    painter->setBrush(bgColor);
    painter->drawRoundedRect(m_rect, 6, 6);

    // 左上角状态指示圆点
    painter->setPen(Qt::NoPen);
    painter->setBrush(dotColor);
    const qreal dotY = m_statusText.isEmpty() ? m_rect.center().y() : (m_rect.top() + 8.5);
    painter->drawEllipse(QPointF(m_rect.left() + 8.0, dotY), 3.0, 3.0);

    // 标题行
    painter->setPen(textColor);
    QFont titleFont("PingFang SC", 8, QFont::Bold);
    painter->setFont(titleFont);
    if (m_statusText.isEmpty()) {
        QRectF tr = m_rect.adjusted(13, 0, -4, 0);
        painter->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, m_title);
    } else {
        QRectF tr = QRectF(m_rect.left() + 13, m_rect.top() + 2, m_rect.width() - 16, 13);
        painter->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, m_title);

        QFont valFont("PingFang SC", 8, QFont::Medium);
        painter->setFont(valFont);
        QRectF vr = QRectF(m_rect.left() + 4, m_rect.top() + 15, m_rect.width() - 8, 14);
        painter->drawText(vr, Qt::AlignCenter, m_statusText);
    }
}

void SchematicNodeItem::hoverEnterEvent(QGraphicsSceneHoverEvent *) {
    m_hovered = true;
    update();
}

void SchematicNodeItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *) {
    m_hovered = false;
    update();
}

void SchematicNodeItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        emit nodeClicked(m_id);
        event->accept();
        return;
    }
    QGraphicsObject::mousePressEvent(event);
}

// ============================================================================
// SchematicView
// ============================================================================

SchematicView::SchematicView(const QString &imageResourcePath, QWidget *parent)
    : QGraphicsView(parent),
      m_scene(new QGraphicsScene(this)),
      m_logicalRect(0, 0, kSchematicWidth, kSchematicHeight) {
    setScene(m_scene);
    setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setResizeAnchor(QGraphicsView::AnchorViewCenter);
    setBackgroundBrush(QColor("#FFFFFF"));
    setFrameShape(QFrame::NoFrame);

    QPixmap pm(imageResourcePath);
    if (!pm.isNull()) {
        auto *bg = m_scene->addPixmap(pm);
        bg->setTransformationMode(Qt::SmoothTransformation);
        bg->setScale(kSchematicWidth / static_cast<qreal>(pm.width()));
        bg->setZValue(0.0);
    }
    m_scene->setSceneRect(m_logicalRect);
}

SchematicNodeItem *SchematicView::addNode(const QString &id,
                                          const QString &title,
                                          const QString &tooltip,
                                          const QPointF &coord,
                                          bool isToggleable) {
    auto *item = new SchematicNodeItem(id, title, tooltip, coord, isToggleable);
    m_scene->addItem(item);
    m_nodes.insert(id, item);
    connect(item, &SchematicNodeItem::nodeClicked, this, &SchematicView::nodeClicked);
    return item;
}

void SchematicView::updateNode(const QString &id, const QString &statusText, SchematicNodeState state) {
    if (auto *item = m_nodes.value(id, nullptr)) {
        item->setDisplay(statusText, state);
    }
}

void SchematicView::setSelectedNode(const QString &id) {
    for (auto it = m_nodes.begin(); it != m_nodes.end(); ++it) {
        it.value()->setSelectedNode(it.key() == id);
    }
}

void SchematicView::fitSchematic() {
    m_hasUserZoomed = false;
    fitInView(m_logicalRect, Qt::KeepAspectRatio);
}

void SchematicView::zoomInView() {
    m_hasUserZoomed = true;
    scale(1.2, 1.2);
}

void SchematicView::zoomOutView() {
    m_hasUserZoomed = true;
    scale(1.0 / 1.2, 1.0 / 1.2);
}

void SchematicView::wheelEvent(QWheelEvent *event) {
    m_hasUserZoomed = true;
    const qreal factor = event->angleDelta().y() > 0 ? 1.15 : (1.0 / 1.15);
    scale(factor, factor);
    event->accept();
}

void SchematicView::resizeEvent(QResizeEvent *event) {
    QGraphicsView::resizeEvent(event);
    if (!m_hasUserZoomed) {
        fitInView(m_logicalRect, Qt::KeepAspectRatio);
    }
}
