#include "editor.h"
#include "rendering/selection_geometry.h"
#include <QFontMetrics>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <cmath>
#include <utility>

namespace Capture {
namespace {
Watermark normalizedWatermark(Watermark value)
{
    value.text = value.text.left(Watermark::MaxTextLength).trimmed();
    if (!value.text.isEmpty() && value.text.back().isHighSurrogate()) value.text.chop(1);
    for (auto& ch : value.text)
        if (ch.isSpace()) ch = QLatin1Char(' ');
    const auto clamp = [](int n, SizeRange range) { return qBound(range.minimum, n, range.maximum); };
    value.fontSize = clamp(value.fontSize, Watermark::FontSize);
    value.opacity = clamp(value.opacity, Watermark::Opacity);
    value.angle = clamp(value.angle, Watermark::Angle);
    value.spacing = clamp(value.spacing, Watermark::Spacing);
    return value;
}

int opacityOfHighlights(const QList<Mark>& marks)
{
    for (const auto& mark : marks)
        if (mark.tool == Tool::Highlight) return mark.style.size;
    return -1;
}

QPoint bounded(QPoint point, QRect area)
{
    return {qBound(area.left(), point.x(), area.right()), qBound(area.top(), point.y(), area.bottom())};
}

QPoint snapSegment(QPoint anchor, QPoint point, QRect canvas)
{
    QLineF line(anchor, point);
    line.setAngle(qRound(line.angle() / 45.) * 45.);
    const auto snapped = line.p2().toPoint();
    const auto delta = bounded(snapped, canvas) - anchor;
    // 斜线抵达画布边缘时，两轴一起收短，避免单独裁剪一轴改变角度。
    if (snapped.x() != anchor.x() && snapped.y() != anchor.y()) {
        const int side = qMin(qAbs(delta.x()), qAbs(delta.y()));
        return anchor + QPoint(delta.x() < 0 ? -side : side, delta.y() < 0 ? -side : side);
    }
    return anchor + delta;
}

QPoint motion(QRect box, QPoint delta, QRect area)
{
    const auto range = [](int a, int b, int value) { return qBound(qMin(a, 0), value, qMax(b, 0)); };
    return {range(area.left() - box.left(), area.right() - box.right(), delta.x()),
            range(area.top() - box.top(), area.bottom() - box.bottom(), delta.y())};
}

QRect inkBounds(const Mark& mark, qreal scale)
{
    if (mark.tool == Tool::Arrow)
        return mark.arrowShape(scale).bounds(mark.width(scale)).toAlignedRect();
    auto bounds = mark.bounds(scale);
    if (mark.segment() || (mark.box() && mark.layer() == Layer::Annotation)) {
        const int r = (mark.width(scale) + 1) / 2;
        bounds = bounds.adjusted(-r, -r, r, r);
    }
    return bounds;
}

void fitLabel(Mark& mark, QRect canvas, qreal scale)
{
    if (mark.tool != Tool::Text && mark.tool != Tool::Number) return;
    const auto box = mark.bounds(scale);
    const int x = qBound(canvas.left(), box.left(), canvas.left() + qMax(0, canvas.width() - box.width()));
    const int y = qBound(canvas.top(), box.top(), canvas.top() + qMax(0, canvas.height() - box.height()));
    mark.translate(QPoint(x, y) - box.topLeft());
}

Qt::Edges edges(QRect box, QPoint point, int radius)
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

bool insideOutline(const Mark& mark, QPoint point)
{
    if (!isAreaShape(mark.tool) || mark.style.filled || !dragBounds(mark.start, mark.end).contains(point))
        return false;
    return mark.tool == Tool::Rectangle || mark.fillRegion().contains(point);
}

QRect resize(QRect box, Qt::Edges grip, QPoint delta, QRect area)
{
    const QPoint a = bounded(box.topLeft() + delta, area);
    const QPoint b = bounded(box.bottomRight() + delta, area);
    if (grip & Qt::LeftEdge) box.setLeft(qMin(a.x(), box.right()));
    if (grip & Qt::TopEdge) box.setTop(qMin(a.y(), box.bottom()));
    if (grip & Qt::RightEdge) box.setRight(qMax(b.x(), box.left()));
    if (grip & Qt::BottomEdge) box.setBottom(qMax(b.y(), box.top()));
    return box;
}

Qt::CursorShape segmentCursor(const Mark& mark)
{
    const auto span = mark.end - mark.start;
    return qAbs(span.x()) >= qAbs(span.y()) ? Qt::SizeHorCursor : Qt::SizeVerCursor;
}

Qt::CursorShape resizeCursor(Qt::Edges e)
{
    if (e == Qt::LeftEdge || e == Qt::RightEdge) return Qt::SizeHorCursor;
    if (e == Qt::TopEdge || e == Qt::BottomEdge) return Qt::SizeVerCursor;
    return (e == (Qt::TopEdge | Qt::LeftEdge) || e == (Qt::BottomEdge | Qt::RightEdge))
        ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
}
} // namespace

QList<QPoint> handles(const QRect& r)
{
    return {r.topLeft(), {r.center().x(), r.top()}, r.topRight(), {r.right(), r.center().y()},
            r.bottomRight(), {r.center().x(), r.bottom()}, r.bottomLeft(), {r.left(), r.center().y()}};
}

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
    if (tool == Tool::Text) {
        const QFontMetrics metrics(font(scale));
        return metrics.boundingRect(QRect(0, 0, 100000, 100000), Qt::AlignLeft | Qt::AlignTop, text)
            .translated(start);
    }
    if (tool == Tool::Number) {
        const int r = qMax(qRound(width(scale) * .78), QFontMetrics(font(scale)).horizontalAdvance(QString::number(number)) / 2 + qRound(5 * scale));
        return QRect(start - QPoint(r, r), start + QPoint(r, r));
    }
    if (points.isEmpty()) return dragBounds(start, end);
    const int radius = (width(scale) + 1) / 2;
    return points.boundingRect().adjusted(-radius, -radius, radius, radius);
}

QRegion Mark::fillRegion() const
{
    const auto box = dragBounds(start, end);
    return QRegion(box, tool == Tool::Ellipse ? QRegion::Ellipse : QRegion::Rectangle);
}

QPainterPath Mark::highlightPath() const
{
    const auto box = dragBounds(start, end);
    QPainterPath path;
    if (style.ellipse) path.addEllipse(QRectF(box));
    else path.addRect(QRectF(box));
    return path;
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

bool Mark::hit(QPoint point, qreal scale) const
{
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
    if (layer() == Layer::Highlight)
        return box.contains(point) && highlightPath().contains(QPointF(point) + QPointF(.5, .5));
    if (layer() == Layer::Fill) return box.contains(point) && fillRegion().contains(point);
    if (tool == Tool::Mosaic || tool == Tool::Text || tool == Tool::Number) return box.contains(point);
    const int tolerance = qRound(5 * scale + width(scale) / 2.);
    if (!box.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(point)) return false;
    QPainterPath path;
    if (tool == Tool::Rectangle) path.addRect(box);
    else if (tool == Tool::Ellipse) path.addEllipse(box);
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

Editor::Editor(QSize pixels, qreal scale) : m_screen(QPoint(), pixels), m_scale(scale) {}

const Watermark* Editor::watermark() const
{
    const auto& value = m_previewWatermark ? m_previewWatermark : m_scene.watermark;
    return value && !value->text.isEmpty() ? &*value : nullptr;
}

const Mark* Editor::selected() const
{
    return m_selected < 0 ? nullptr : &marks().at(m_selected);
}

int Editor::highlightOpacity() const
{
    return opacityOfHighlights(marks());
}

bool Editor::hasPrivacy() const
{
    for (const auto& mark : marks()) {
        if (mark.layer() == Layer::Mosaic && mark.bounds(m_scale).intersects(crop())) return true;
        if (mark.layer() == Layer::Fill && mark.fillRegion().intersects(crop())) return true;
    }
    return false;
}

void Editor::clear()
{
    cancelWatermarkPreview();
    m_scene = {};
    m_before = {};
    m_undo.clear();
    m_redo.clear();
    m_gesture = Gesture::None;
    deselect();
}

void Editor::remember(const Scene& before)
{
    if (!before.crop.isEmpty()) m_undo.append(before);
    // Qt 容器隐式共享。每个手势只记录一次，历史中不保存桌面位图。
    if (m_undo.size() > 100) m_undo.removeFirst();
    m_redo.clear();
}

void Editor::setCrop(QRect box)
{
    box = box.intersected(m_screen);
    if (box.isEmpty()) return;
    if (box != crop()) remember(m_scene);
    m_scene.crop = box;
    deselect();
}

int Editor::hit(QPoint point) const
{
    // 命中顺序与合成顺序一致，优先选中最上方可见的遮挡。
    for (auto layer : {Layer::Fill, Layer::Mosaic, Layer::Annotation, Layer::Highlight}) {
        for (int i = int(marks().size()) - 1; i >= 0; --i) {
            const auto& mark = marks()[i];
            if (mark.layer() == layer && mark.hit(point, m_scale)) return i;
        }
    }
    return -1;
}

bool Editor::adjustingSegment() const
{
    return movingEndpoint() || (m_gesture == Gesture::MoveMark && selected() && selected()->segment());
}

Editor::Gesture Editor::endpointAt(QPoint point) const
{
    const auto* mark = selected();
    if (!mark || !mark->segment()) return Gesture::None;
    const qreal radius = 7 * m_scale;
    const qreal start = QLineF(point, mark->start).length(), end = QLineF(point, mark->end).length();
    if (qMin(start, end) > radius) return Gesture::None;
    // 短箭头的两个热区可能重叠，优先拖动离鼠标更近的端点。
    return start < end ? Gesture::MoveStart : Gesture::MoveEnd;
}

int Editor::moveTarget(QPoint point, Tool tool) const
{
    const auto* mark = selected();
    if (tool == Tool::Select) {
        // 选择工具先找实际可见的标注，空心框不能挡住框内的文字、线段等内容。
        if (const int top = hit(point); top >= 0) return top;
    } else {
        // 绘图工具只直接操作当前选中的同类标注，其他位置可以继续绘制。
        if (!mark || mark->tool != tool) return -1;
        if (mark->segment()) return hit(point) == m_selected ? m_selected : -1;
        if (!mark->box()) return -1;
        if (mark->hit(point, m_scale)) return m_selected;
    }
    // 八个缩放手柄已单独命中。虚线框其余边缘和图形内部都可拖动。
    if (mark && mark->box() && (edges(mark->bounds(m_scale), point, qRound(3 * m_scale))
                               || insideOutline(*mark, point)))
        return m_selected;
    if (tool == Tool::Select) {
        for (int i = int(marks().size()) - 1; i >= 0; --i)
            if (insideOutline(marks()[i], point)) return i;
    }
    return -1;
}

Qt::Edges Editor::markEdges(QPoint point) const
{
    const auto* mark = selected();
    if (mark && mark->box()) {
        const auto box = mark->bounds(m_scale);
        for (auto handle : handles(box))
            if (QLineF(point, handle).length() <= 6 * m_scale) return edges(box, point, qRound(6 * m_scale));
    }
    return {};
}

Qt::CursorShape Editor::cursor(QPoint point, Tool tool) const
{
    if (movingEndpoint()) return m_endpointCursor;
    if (m_gesture == Gesture::MoveMark) return Qt::SizeAllCursor;
    if (m_gesture == Gesture::Draw) return m_movingDraft ? Qt::SizeAllCursor : Qt::CrossCursor;
    if (tool == Tool::Watermark) tool = Tool::Select;
    const auto frame = frameHit(crop(), m_screen, m_scale, point, tool == Tool::Select);
    if (frame.resize) return resizeCursor(frame.resize);
    if (frame.move) return Qt::SizeAllCursor;
    if (endpointAt(point) != Gesture::None) return segmentCursor(*selected());
    if (auto edge = markEdges(point)) return resizeCursor(edge);
    if (tool == Tool::Text) return Qt::IBeamCursor;
    if (moveTarget(point, tool) >= 0) return Qt::SizeAllCursor;
    return tool == Tool::Select && crop().contains(point) ? Qt::ArrowCursor : Qt::CrossCursor;
}

bool Editor::press(QPoint point, Tool tool, Style style)
{
    if (busy()) return true;
    if (crop().isEmpty() || !m_screen.contains(point)) return false;
    if (tool == Tool::Watermark) tool = Tool::Select;
    m_origin = point;
    const auto frame = frameHit(crop(), m_screen, m_scale, point, tool == Tool::Select);
    if (frame.resize || frame.move) {
        deselect();
        m_edges = frame.resize;
        m_gesture = frame.resize ? Gesture::ResizeCrop : Gesture::MoveCrop;
    } else if (const auto endpoint = endpointAt(point); endpoint != Gesture::None) {
        m_gesture = endpoint;
        m_directionOrigin = point;
        m_endpointCursor = segmentCursor(*selected());
    } else if ((m_edges = markEdges(point))) {
        m_gesture = Gesture::ResizeMark;
    } else if (const int target = moveTarget(point, tool); target >= 0) {
        m_selected = target;
        m_gesture = Gesture::MoveMark;
    } else if (tool == Tool::Select) {
        // 选择模式下优先编辑已有标注。框外空白交给覆盖层重新框选，框内空白只取消选择。
        deselect();
        return crop().contains(point);
    } else {
        if (tool == Tool::Text) return false;
        m_gesture = Gesture::Draw;
    }
    m_before = m_scene;
    if (m_gesture == Gesture::Draw) {
        m_movingDraft = false;
        m_drawOffset = {};
        Mark mark{tool, style, point, point};
        if (tool == Tool::Highlight) {
            const int opacity = highlightOpacity();
            mark.style.size = opacity < 0 ? qBound(0, style.size, 100) : opacity;
        }
        if (tool == Tool::Pen || tool == Tool::Marker) mark.points.append(point);
        if (tool == Tool::Number) {
            int last = 0;
            for (const auto& item : marks()) last = qMax(last, item.number);
            mark.number = last + 1;
        }
        m_selected = int(marks().size());
        m_scene.marks.append(mark);
    }
    return true;
}

void Editor::moveMark(QPoint delta)
{
    auto& mark = m_scene.marks[m_selected];
    const auto actual = motion(inkBounds(mark, m_scale), delta, m_screen);
    if (!actual.isNull()) mark.translate(actual);
}

bool Editor::setDrawingMove(bool enabled, QPoint pointer)
{
    if (m_gesture != Gesture::Draw || !selected()->box() || m_movingDraft == enabled) return false;
    // Shift 约束或屏幕边缘可能让端点偏离鼠标，切换模式时保留偏移，避免框跳动。
    m_drawOffset = selected()->end - pointer;
    m_movingDraft = enabled;
    return true;
}

void Editor::drag(QPoint point, bool constrain)
{
    if (!busy()) return;
    auto delta = point - m_origin;
    // 抓住框外手柄时保留按下偏移，到达屏幕边缘后仍能把选区拖到最边上。
    if (adjustingCrop()) {
        const auto offset = m_origin - bounded(m_origin, m_before.crop);
        if ((offset.x() < 0 && point.x() <= m_screen.left()) || (offset.x() > 0 && point.x() >= m_screen.right()))
            delta.rx() += offset.x();
        if ((offset.y() < 0 && point.y() <= m_screen.top()) || (offset.y() > 0 && point.y() >= m_screen.bottom()))
            delta.ry() += offset.y();
    }
    if (m_gesture == Gesture::ResizeCrop) {
        m_scene.crop = resize(m_before.crop, m_edges, delta, m_screen);
    } else if (m_gesture == Gesture::MoveCrop) {
        m_scene.crop = m_before.crop.translated(motion(m_before.crop, delta, m_screen));
    } else if (m_gesture == Gesture::MoveMark) {
        m_scene.marks[m_selected] = m_before.marks.at(m_selected);
        moveMark(delta);
    } else if (m_gesture == Gesture::ResizeMark || movingEndpoint()) {
        const auto& original = m_before.marks.at(m_selected);
        auto& mark = m_scene.marks[m_selected];
        if (movingEndpoint()) {
            // 按最近一段位移判断方向，转向不必越过按下位置。轻微抖动或斜向移动时保留原光标。
            const auto motion = point - m_directionOrigin;
            const int dx = qAbs(motion.x()), dy = qAbs(motion.y());
            if (qMax(dx, dy) >= qRound(3 * m_scale)) {
                if (qAbs(dx - dy) >= qRound(2 * m_scale))
                    m_endpointCursor = dx > dy ? Qt::SizeHorCursor : Qt::SizeVerCursor;
                m_directionOrigin = point;
            }
            const bool start = m_gesture == Gesture::MoveStart;
            const QPoint anchor = start ? original.end : original.start;
            const QPoint target = (start ? original.start : original.end) + delta;
            auto& moving = start ? mark.start : mark.end;
            moving = constrain && !delta.isNull() ? snapSegment(anchor, target, m_screen) : bounded(target, m_screen);
        } else {
            const auto rect = resize(original.bounds(m_scale), m_edges, delta, m_screen);
            mark.start = rect.topLeft();
            mark.end = rect.bottomRight();
        }
    } else if (m_movingDraft) {
        moveMark(point + m_drawOffset - selected()->end);
        m_origin = selected()->start;
    } else {
        auto& mark = m_scene.marks[m_selected];
        point = bounded(point + m_drawOffset, m_screen);
        if (constrain && mark.box()) {
            const auto d = point - m_origin;
            const int side = qMin(qAbs(d.x()), qAbs(d.y()));
            point = m_origin + QPoint(d.x() < 0 ? -side : side, d.y() < 0 ? -side : side);
        } else if (constrain && mark.segment()) {
            point = snapSegment(m_origin, point, m_screen);
        }
        mark.end = point;
        if (!mark.points.isEmpty() && mark.points.last() != point) mark.points.append(point);
        if (mark.tool == Tool::Number) {
            mark.start = mark.end;
            fitLabel(mark, m_screen, m_scale);
        }
    }
}

void Editor::release(QPoint point, bool constrain)
{
    if (!busy()) return;
    drag(point, constrain);
    bool changed = crop() != m_before.crop;
    if (m_gesture == Gesture::Draw) {
        const auto* mark = selected();
        if (mark->start == mark->end && mark->points.isEmpty() && !mark->number) {
            cancel();
            return;
        }
        changed = true;
    } else if (movingEndpoint() && selected()->start == selected()->end) {
        m_scene = m_before;
    } else if (selected()) {
        const auto& old = m_before.marks.at(m_selected);
        changed = old.start != selected()->start || old.end != selected()->end;
    }
    if (changed) remember(m_before);
    m_before = {};
    m_gesture = Gesture::None;
}

void Editor::cancel()
{
    if (!busy()) return;
    m_scene = m_before;
    m_before = {};
    m_gesture = Gesture::None;
    deselect();
}

void Editor::nudge(QPoint delta)
{
    const Scene before = m_scene;
    if (selected()) {
        moveMark(delta);
        if (selected()->start == before.marks.at(m_selected).start) return;
    } else {
        m_scene.crop.translate(motion(crop(), delta, m_screen));
        if (crop() == before.crop) return;
    }
    remember(before);
}

void Editor::previewHighlight(int opacity)
{
    // 每个亮区各自保留形状，共用同一层背景遮罩。拖动只改预览，松手后整体记入一次撤销。
    opacity = qBound(0, opacity, 100);
    const int original = opacityOfHighlights(m_scene.marks);
    if (original < 0 || original == opacity) {
        m_previewMarks.clear();
        return;
    }
    if (m_previewMarks.isEmpty()) m_previewMarks = m_scene.marks;
    for (auto& item : m_previewMarks)
        if (item.tool == Tool::Highlight) item.style.size = opacity;
}

void Editor::previewSize(int size, Tool active)
{
    if ((selected() ? selected()->tool : active) == Tool::Highlight) {
        previewHighlight(size);
        return;
    }
    if (m_selected < 0) return;
    const auto& original = m_scene.marks.at(m_selected);
    if (size == original.style.size) {
        m_previewMarks.clear();
        return;
    }
    // 同一次拖动复用预览列表，每一帧都从原标注计算，避免文字位置累积变化。
    if (m_previewMarks.isEmpty()) m_previewMarks = m_scene.marks;
    auto& mark = m_previewMarks[m_selected];
    mark = original;
    auto style = original.style;
    style.size = size;
    applyStyle(mark, style);
}

void Editor::setStyle(Style style, Tool active)
{
    m_previewMarks.clear();
    if ((selected() ? selected()->tool : active) == Tool::Highlight) {
        previewHighlight(style.size);
        if (selected() && selected()->style.ellipse != style.ellipse) {
            if (m_previewMarks.isEmpty()) m_previewMarks = m_scene.marks;
            m_previewMarks[m_selected].style.ellipse = style.ellipse;
        }
        if (!m_previewMarks.isEmpty()) {
            remember(m_scene);
            m_scene.marks = std::exchange(m_previewMarks, {});
        }
        return;
    }
    if (!selected()) return;
    const auto& current = selected()->style;
    if (current.size == style.size && current.color == style.color && current.arrow == style.arrow
        && current.filled == style.filled) return;
    remember(m_scene);
    applyStyle(m_scene.marks[m_selected], style);
}

void Editor::applyStyle(Mark& mark, Style style) const
{
    mark.style = style;
    fitLabel(mark, m_screen, m_scale);
}

void Editor::setText(QPoint point, const QString& text, Style style, bool replace)
{
    if (text.trimmed().isEmpty()) return;
    if (replace && selected() && selected()->tool == Tool::Text) {
        if (selected()->text == text) return;
        remember(m_scene);
        m_scene.marks[m_selected].text = text;
    } else {
        remember(m_scene);
        Mark item{Tool::Text, style, point, point};
        item.text = text;
        m_selected = int(marks().size());
        m_scene.marks.append(item);
    }
    fitLabel(m_scene.marks[m_selected], m_screen, m_scale);
}

void Editor::previewWatermark(const Watermark& value)
{
    m_previewWatermark = normalizedWatermark(value);
}

void Editor::setWatermark(const Watermark& value)
{
    auto next = normalizedWatermark(value);
    cancelWatermarkPreview();
    // 空输入只结束预览，已有水印必须显式移除。
    if (next.text.isEmpty() || m_scene.watermark == next) return;
    remember(m_scene);
    m_scene.watermark = std::move(next);
}

void Editor::removeWatermark()
{
    cancelWatermarkPreview();
    if (!m_scene.watermark) return;
    remember(m_scene);
    m_scene.watermark.reset();
}

void Editor::remove()
{
    if (!selected()) return;
    remember(m_scene);
    m_scene.marks.removeAt(m_selected);
    deselect();
}

void Editor::clearMarks()
{
    cancelWatermarkPreview();
    if (marks().isEmpty() && !m_scene.watermark) return;
    remember(m_scene);
    m_scene.marks.clear();
    m_scene.watermark.reset();
    deselect();
}

void Editor::undo()
{
    cancelWatermarkPreview();
    if (!canUndo()) return;
    m_redo.append(m_scene);
    m_scene = m_undo.takeLast();
    deselect();
}

void Editor::redo()
{
    cancelWatermarkPreview();
    if (!canRedo()) return;
    m_undo.append(m_scene);
    m_scene = m_redo.takeLast();
    deselect();
}

} // namespace Capture
