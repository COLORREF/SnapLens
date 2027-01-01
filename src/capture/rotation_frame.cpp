#include "rotation_frame.h"
#include "rendering/selection_geometry.h"
#include <QPainter>
#include <QtMath>
#include <array>

namespace Capture {
namespace {
using Edge = Qt::Edge;
const std::array<Qt::Edges, 8> grips = {
    Edge::TopEdge | Edge::LeftEdge, Edge::TopEdge, Edge::TopEdge | Edge::RightEdge, Edge::RightEdge,
    Edge::BottomEdge | Edge::RightEdge, Edge::BottomEdge, Edge::BottomEdge | Edge::LeftEdge, Edge::LeftEdge
};

QPointF grip(const QRectF& r, Qt::Edges edges)
{
    return {edges & Qt::LeftEdge ? r.left() : edges & Qt::RightEdge ? r.right() : r.center().x(),
            edges & Qt::TopEdge ? r.top() : edges & Qt::BottomEdge ? r.bottom() : r.center().y()};
}

// 未旋转的小框在整数像素上判定边缘，缩小热区以留出内部移动空间。
Qt::Edges pixelEdges(QRect box, QPoint point, int radius)
{
    if (!box.adjusted(-radius, -radius, radius, radius).contains(point)) return {};
    Qt::Edges result;
    const int x = qMin(radius, qMax(1, box.width() / 3));
    const int y = qMin(radius, qMax(1, box.height() / 3));
    if (qAbs(point.x() - box.left()) <= x) result |= Qt::LeftEdge;
    else if (qAbs(point.x() - box.right()) <= x) result |= Qt::RightEdge;
    if (qAbs(point.y() - box.top()) <= y) result |= Qt::TopEdge;
    else if (qAbs(point.y() - box.bottom()) <= y) result |= Qt::BottomEdge;
    return result;
}
} // namespace

RotationFrame::RotationFrame(const Mark& mark, qreal scale, QRect screen)
    : RotationFrame(scale, mark.style.angle)
{
    m_pixelAlignedBox = !m_angle;
    setGeometry(dragBounds(mark.start, mark.end), screen);
}

void RotationFrame::setGeometry(QRectF rect, QRect screen)
{
    m_rect = rect;
    const auto center = m_rect.center();
    m_transform.translate(center.x(), center.y()).rotate(m_angle).translate(-center.x(), -center.y());

    // 贴屏时让旋转手柄换到仍能操作的一侧。
    const qreal margin = 10 * m_scale;
    const auto safe = QRectF(screen).adjusted(margin, margin, -margin, -margin);
    for (const auto side : {Qt::TopEdge, Qt::BottomEdge, Qt::RightEdge, Qt::LeftEdge}) {
        const auto base = grip(m_rect, side);
        QLineF normal(center, base);
        normal.setLength(normal.length() + 25 * m_scale);
        const auto handle = normal.p2();
        if (side != Qt::TopEdge && !safe.contains(m_transform.map(handle))) continue;
        m_handleBase = base;
        m_handle = handle;
        if (screen.isEmpty() || safe.contains(m_transform.map(handle))) break;
    }
}

bool RotationFrame::contains(QPoint point) const
{
    return m_rect.contains(m_transform.inverted().map(QPointF(point)));
}

bool RotationFrame::borderHit(QPoint point) const
{
    if (m_pixelAlignedBox) return bool(pixelEdges(m_rect.toRect(), point, qRound(3 * m_scale)));
    const auto at = m_transform.inverted().map(QPointF(point));
    const qreal d = 4 * m_scale;
    return m_rect.adjusted(-d, -d, d, d).contains(at) && !m_rect.adjusted(d, d, -d, -d).contains(at);
}

QPoint RotationFrame::rotationHandle() const
{
    return m_transform.map(m_handle).toPoint();
}

bool RotationFrame::rotationHit(QPoint point) const
{
    return QLineF(point, rotationHandle()).length() <= 11 * m_scale;
}

Qt::Edges RotationFrame::edges(QPoint point) const
{
    const auto at = m_transform.inverted().map(QPointF(point));
    const auto box = m_pixelAlignedBox ? m_rect.adjusted(0, 0, -1, -1) : m_rect;
    for (const auto side : grips) {
        auto center = grip(box, side);
        if (m_pixelAlignedBox) center = QPointF(qFloor(center.x()), qFloor(center.y()));
        if (QLineF(at, center).length() <= 6 * m_scale)
            return m_pixelAlignedBox ? pixelEdges(m_rect.toRect(), point, qRound(6 * m_scale)) : side;
    }
    return {};
}

Qt::CursorShape resizeCursor(Qt::Edges edges, int angle)
{
    const QLineF direction(QPointF(), grip(QRectF(-1, -1, 2, 2), edges));
    const int axis = (qRound((direction.angle() - angle) / 45.) % 4 + 4) % 4;
    constexpr Qt::CursorShape cursors[]{Qt::SizeHorCursor, Qt::SizeBDiagCursor,
                                       Qt::SizeVerCursor, Qt::SizeFDiagCursor};
    return cursors[axis];
}

QPoint RotationFrame::anchorOffset(const RotationFrame& next, Qt::Edges edges) const
{
    // 旋转后调整范围时中心会改变，用未拖动的对角点补偿位移。
    const auto fixed = (edges & Qt::LeftEdge ? Qt::RightEdge : Qt::LeftEdge)
                     | (edges & Qt::TopEdge ? Qt::BottomEdge : Qt::TopEdge);
    return (m_transform.map(grip(m_rect, fixed)) - next.transform().map(grip(next.rect(), fixed))).toPoint();
}

void RotationFrame::resize(Mark& out, Qt::Edges edges, QPoint delta) const
{
    const QPoint local = QTransform().rotate(-m_angle).map(delta);
    auto rect = m_rect.toRect();
    if (edges & Qt::LeftEdge) rect.setLeft(qMin(rect.right(), rect.left() + local.x()));
    if (edges & Qt::RightEdge) rect.setRight(qMax(rect.left(), rect.right() + local.x()));
    if (edges & Qt::TopEdge) rect.setTop(qMin(rect.bottom(), rect.top() + local.y()));
    if (edges & Qt::BottomEdge) rect.setBottom(qMax(rect.top(), rect.bottom() + local.y()));
    out.start = rect.topLeft();
    out.end = rect.bottomRight();
    out.translate(anchorOffset(RotationFrame(out, m_scale), edges));
}

int RotationFrame::angleForDrag(QPoint origin, QPoint current, bool snap) const
{
    const auto center = m_rect.center();
    const QLineF line(center, current);
    if (line.length() < 2 * m_scale) return m_angle;
    const auto angle = m_angle + QLineF(center, origin).angle() - line.angle();
    const int rounded = snap ? 15 * qRound(angle / 15.) : qRound(angle);
    return rounded > 180 ? rounded - 360 : rounded < -180 ? rounded + 360 : rounded;
}

void RotationFrame::drawGrips(QPainter& p, bool controls, qreal radius) const
{
    p.save();
    p.setTransform(m_transform, true);
    const QColor ink(28, 31, 36);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 185), m_scale));
    p.drawRect(m_rect);
    if (controls) p.drawLine(m_handleBase, m_handle);
    p.setPen(QPen(Qt::white, m_scale, Qt::DashLine));
    p.drawRect(m_rect);
    if (controls) p.drawLine(m_handleBase, m_handle);
    if (!controls) {
        p.restore();
        return;
    }
    p.setPen(QPen(ink, m_scale));
    p.setBrush(Qt::white);
    const auto r = 3 * m_scale;
    for (const auto edges : grips) {
        const auto at = grip(m_rect, edges);
        p.drawRoundedRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), radius, radius);
    }
    p.translate(m_handle);
    p.scale(m_scale, m_scale);
    p.setPen(QPen(ink, 1));
    p.drawEllipse(QPointF(), 9, 9);
    p.setPen(QPen(ink, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(-4.6, -4.6, 9.2, 9.2), 5 * 16, 286 * 16);
    p.drawPolyline(QPolygonF{{1.7, -1.9}, {4.6, .2}, {6., -3.}});
    p.restore();
}

} // namespace Capture
