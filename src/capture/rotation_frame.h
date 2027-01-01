#pragma once

#include "mark.h"
#include <QTransform>

namespace Capture {

Qt::CursorShape resizeCursor(Qt::Edges edges, int angle = 0);

// 共享旋转框。手柄和尺寸位于未旋转的局部矩形内，鼠标输入使用屏幕物理像素。
class RotationFrame {
public:
    RotationFrame(const Mark& mark, qreal scale = 1., QRect screen = {});
    QRectF rect() const { return m_rect; }
    QTransform transform() const { return m_transform; }
    QRect bounds() const { return m_transform.mapRect(m_rect).toAlignedRect(); }
    bool contains(QPoint point) const;
    bool borderHit(QPoint point) const;
    QPoint rotationHandle() const;
    bool rotationHit(QPoint point) const;
    Qt::Edges edges(QPoint point) const;
    int angleForDrag(QPoint origin, QPoint current, bool snap) const;
    void resize(Mark& out, Qt::Edges edges, QPoint delta) const;
    void drawGrips(QPainter& painter, bool controls = true, qreal radius = 0) const;

protected:
    RotationFrame(qreal scale, int angle) : m_scale(scale), m_angle(angle) {}
    void setGeometry(QRectF rect, QRect screen);
    QPoint anchorOffset(const RotationFrame& next, Qt::Edges edges) const;
    qreal m_scale;
    int m_angle;
    QRectF m_rect;
    QTransform m_transform;

private:
    bool m_pixelAlignedBox = false;
    QPointF m_handleBase, m_handle;
};

} // namespace Capture
