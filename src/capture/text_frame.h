#pragma once

#include "mark.h"
#include <QTextDocument>
#include <QTransform>

namespace Capture {

// 文本框在旋转前的物理坐标系内排版。绘制、命中、光标和手柄都使用同一个变换。
class TextFrame {
public:
    TextFrame(const Mark& mark, qreal scale, QRect screen = {});
    QRectF rect() const { return m_rect; }
    QTransform transform() const { return m_transform; }
    QTransform documentTransform() const;
    const QTextDocument& document() const { return m_document; }
    QRect bounds() const { return m_transform.mapRect(m_rect).toAlignedRect(); }
    bool contains(QPoint point) const;
    bool borderHit(QPoint point) const;
    QPoint rotationHandle() const;
    bool rotationHit(QPoint point) const;
    Qt::Edges edges(QPoint point) const;
    Qt::CursorShape resizeCursor(Qt::Edges edges) const;
    void resize(Mark& out, Qt::Edges edges, QPoint delta) const;
    int angleForDrag(QPoint origin, QPoint current, bool snap) const;
    void drawText(QPainter& painter, QColor color) const;
    void drawGrips(QPainter& painter) const;

private:
    qreal m_scale;
    int m_angle;
    int m_padding;
    int m_minWidth;
    QRectF m_rect;
    QTransform m_transform;
    QPointF m_handleBase, m_handle;
    QTextDocument m_document;
};

} // namespace Capture
