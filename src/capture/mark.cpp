#include "mark.h"
#include "rotation_frame.h"
#include "text_frame.h"
#include "rendering/selection_geometry.h"
#include <QFontMetrics>
#include <QPainterPathStroker>

namespace Capture {

SizeRange sizeRange(Tool tool)
{
    switch (tool) {
    case Tool::Text: case Tool::Number: return {10, 22, 64};
    case Tool::Marker: return {4, 22, 48};
    case Tool::Mosaic: return {1, 14, 48};
    case Tool::Highlight: return {0, 50, 100};
    default: return {1, 3, 32};
    }
}

int Mark::width(qreal scale) const
{
    const auto range = sizeRange(tool);
    const int value = style.size ? qBound(range.minimum, style.size, range.maximum) : range.initial;
    return qMax(1, qRound(scale * value));
}

QFont Mark::font(qreal scale) const
{
    QFont result;
    result.setPixelSize(width(scale));
    result.setWeight(tool == Tool::Number ? QFont::DemiBold : QFont::Normal);
    return result;
}

QRect Mark::bounds(qreal scale) const
{
    if (tool == Tool::Text) return TextFrame(*this, scale).bounds();
    if (box() && style.angle) return RotationFrame(*this, scale).bounds();
    if (tool == Tool::Number) {
        const int r = qMax(qRound(width(scale) * .78), QFontMetrics(font(scale)).horizontalAdvance(QString::number(number)) / 2 + qRound(5 * scale));
        return QRect(start - QPoint(r, r), start + QPoint(r, r));
    }
    if (points.isEmpty()) return dragBounds(start, end);
    const int radius = (width(scale) + 1) / 2;
    return points.boundingRect().adjusted(-radius, -radius, radius, radius);
}

QPainterPath Mark::boxPath() const
{
    const QRectF rect = dragBounds(start, end);
    QPainterPath path;
    if (tool == Tool::Ellipse || (tool == Tool::Highlight && style.ellipse)) path.addEllipse(rect);
    else path.addRect(rect);
    return style.angle ? RotationFrame(*this).transform().map(path) : path;
}

QRegion Mark::fillRegion() const
{
    const auto type = tool == Tool::Ellipse ? QRegion::Ellipse : QRegion::Rectangle;
    const auto rect = dragBounds(start, end);
    if (!style.angle) return QRegion(rect, type);
    // 旋转 90° 的整数倍后仍按轴对齐填充。其余角度先变换矢量轮廓，最后栅格化一次。
    if (style.angle % 90 == 0)
        return QRegion(RotationFrame(*this).transform().mapRect(QRectF(rect)).toRect(), type);
    return QRegion(boxPath().toFillPolygon().toPolygon(), Qt::WindingFill);
}

QRectF Mark::ArrowShape::bounds(qreal width) const
{
    if (shaft.isNull()) return fill.boundingRect();
    const auto r = width / 2;
    const auto stroke = QRectF(shaft.p1(), shaft.p2()).normalized().adjusted(-r, -r, r, r);
    return stroke.united(fill.boundingRect());
}

Mark::ArrowShape Mark::arrowShape(qreal scale) const
{
    const QLineF line(start, end);
    if (line.isNull()) return {};
    const QPointF unit = (line.p2() - line.p1()) / line.length();
    const QPointF normal(-unit.y(), unit.x());
    if (style.arrow == ArrowStyle::Tapered) {
        // 用一个闭合轮廓画出细尾、渐宽的箭身和两翼，短箭头至少留出一半长度给箭身。
        const qreal length = qMin(line.length() * .5, qMax(10 * scale, width(scale) * 4.4));
        const QPointF base = line.p2() - length * unit;
        const QPointF wing = normal * (length * .57);
        const QPointF neck = normal * qMin(length * .285, width(scale) * 1.25);
        const QPointF tail = normal * qMin(length * .05, scale * .5);
        return {{}, {line.p1() + tail, base + neck, base + wing, line.p2(),
                     base - wing, base - neck, line.p1() - tail}};
    }
    const qreal length = qMin(line.length(), qMax(12 * scale, width(scale) * 4.5));
    const QPointF base = line.p2() - length * unit;
    const QPointF wing = normal * length * .48;
    return {{line.p1(), base + unit * length * .28},
            {line.p2(), base + wing, base + unit * length * .22, base - wing}};
}

QPainterPath Mark::strokePath() const
{
    QPainterPath path(start);
    for (int i = 1; i + 1 < points.size(); ++i)
        path.quadTo(points[i], (QPointF(points[i]) + points[i + 1]) / 2.);
    if (points.size() > 1) path.lineTo(points.last());
    return path;
}

bool Mark::insideOutline(QPoint point) const
{
    if (!isAreaShape(tool) || style.filled || !bounds(1.).contains(point)) return false;
    return (tool == Tool::Rectangle && !style.angle) || fillRegion().contains(point);
}

bool Mark::hit(QPoint point, qreal scale) const
{
    if (tool == Tool::Text) return TextFrame(*this, scale).contains(point);
    if (tool == Tool::Arrow) {
        const auto fill = arrowShape(scale).fill;
        if (fill.containsPoint(point, Qt::OddEvenFill)) return true;
        if (style.arrow == ArrowStyle::Tapered) {
            // 按轮廓扩展点击区域，避免在细尾旁边的空白处也能拖动箭头。
            const qreal margin = 5 * scale;
            if (!fill.boundingRect().adjusted(-margin, -margin, margin, margin).contains(point)) return false;
            QPainterPath outline;
            outline.addPolygon(fill);
            outline.closeSubpath();
            QPainterPathStroker stroker;
            stroker.setWidth(2 * margin);
            return stroker.createStroke(outline).contains(point);
        }
    }
    const QRect box = bounds(scale);
    if (kind() == LayerKind::Highlight)
        return box.contains(point) && highlightPath().contains(QPointF(point) + QPointF(.5, .5));
    if (kind() == LayerKind::Fill || tool == Tool::Mosaic)
        return box.contains(point) && fillRegion().contains(point);
    if (tool == Tool::Number) return box.contains(point);
    const int tolerance = qRound(5 * scale + width(scale) / 2.);
    if (!box.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(point)) return false;
    QPainterPath path;
    if (isAreaShape(tool)) path = boxPath();
    else if (points.size() > 1) path = strokePath();
    else if (start == end) return true;
    else { path.moveTo(start); path.lineTo(end); }
    QPainterPathStroker stroker;
    stroker.setWidth(tolerance * 2);
    return stroker.createStroke(path).contains(point);
}

void Mark::translate(QPoint delta)
{
    start += delta;
    end += delta;
    points.translate(delta);
}

} // namespace Capture
