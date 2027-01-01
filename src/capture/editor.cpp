#include "editor.h"
#include "rendering/selection_geometry.h"
#include "rotation_frame.h"
#include "text_frame.h"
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
    if (mark.segment() || (mark.box() && mark.kind() == LayerKind::Annotation)) {
        const int r = (mark.width(scale) + 1) / 2;
        bounds = bounds.adjusted(-r, -r, r, r);
    }
    return bounds;
}

void fitToCanvas(Mark& mark, QRect canvas, qreal scale)
{
    const auto box = inkBounds(mark, scale);
    // 旋转后的外接矩形或长文本超过画布时，仍可拖动查看另一端。
    const auto fit = [](int pos, int start, int space) {
        return qBound(start + qMin(0, space), pos, start + qMax(0, space));
    };
    const int x = fit(box.left(), canvas.left(), canvas.width() - box.width());
    const int y = fit(box.top(), canvas.top(), canvas.height() - box.height());
    mark.translate(QPoint(x, y) - box.topLeft());
}

bool sameStyle(const Style& a, const Style& b)
{
    return a.size == b.size && a.color == b.color && a.arrow == b.arrow && a.filled == b.filled
        && a.ellipse == b.ellipse && a.angle == b.angle;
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

Editor::Editor(QSize pixels, qreal scale) : m_screen(QPoint(), pixels), m_scale(scale) {}

const Mark* Editor::selected() const
{
    return m_selected < 0 ? nullptr : &marks().at(m_selected);
}

void Editor::deselect()
{
    finishText(true);
    m_previewLayers.reset();
    m_selected = -1;
}

void Editor::clear()
{
    m_textBefore.reset();
    m_scene = {};
    m_before = {};
    m_undo.clear();
    m_redo.clear();
    m_gesture = Gesture::None;
    deselect();
}

void Editor::remember(const Scene& before)
{
    // 输入期间移动、调整框大小和修改样式都属于同一次文字编辑。
    if (editingText()) return;
    if (!before.crop.isEmpty()) m_undo.append(before);
    // Qt 容器隐式共享。每个手势只记录一次，历史中不保存桌面位图。
    if (m_undo.size() > 100) m_undo.removeFirst();
    m_redo.clear();
}

void Editor::setCrop(QRect box)
{
    box = box.intersected(m_screen);
    if (box.isEmpty()) return;
    finishText(true);
    if (box != crop()) remember(m_scene);
    m_scene.crop = box;
    deselect();
}

bool Editor::adjustingSegment() const
{
    return movingEndpoint() || (m_gesture == Gesture::MoveMark && selected() && selected()->segment());
}

bool Editor::adjustingBox() const
{
    return (m_gesture == Gesture::MoveMark || m_gesture == Gesture::ResizeMark || m_gesture == Gesture::RotateMark)
        && selected() && selected()->box();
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

Editor::Control Editor::controlAt(QPoint point, Tool tool) const
{
    const auto* mark = selected();
    const auto gripAt = [&](const RotationFrame& frame) -> Control {
        if (frame.rotationHit(point)) return {Gesture::RotateMark, Qt::OpenHandCursor};
        if (mark->tool != Tool::Text && !mark->style.angle) {
            // 未旋转的图形仍以原来的整数像素手柄为准，保留小框的命中范围。
            const auto box = mark->bounds(m_scale);
            for (auto handle : handles(box)) {
                if (QLineF(point, handle).length() > 6 * m_scale) continue;
                if (const auto grip = edges(box, point, qRound(6 * m_scale)))
                    return {Gesture::ResizeMark, resizeCursor(grip), grip};
            }
        } else if (const auto grip = frame.edges(point)) {
            return {Gesture::ResizeMark, frame.resizeCursor(grip), grip};
        }
        if (mark->tool == Tool::Text && frame.borderHit(point)) return {Gesture::MoveMark, Qt::SizeAllCursor};
        return {};
    };

    // 悬停与按下共用一套优先级，文字编辑时仅允许操作文本框。
    if (mark && mark->tool == Tool::Text) {
        const auto control = gripAt(TextFrame(*mark, m_scale, m_screen));
        if (editingText() || control.gesture != Gesture::None) return control;
    }
    const auto cropHit = frameHit(crop(), m_screen, m_scale, point, tool == Tool::Select);
    if (cropHit.resize) return {Gesture::ResizeCrop, resizeCursor(cropHit.resize), cropHit.resize};
    if (cropHit.move) return {Gesture::MoveCrop, Qt::SizeAllCursor};
    if (const auto endpoint = endpointAt(point); endpoint != Gesture::None)
        return {endpoint, segmentCursor(*mark)};
    if (mark && mark->box()) return gripAt(RotationFrame(*mark, m_scale, m_screen));
    return {};
}

bool Editor::textControlHit(QPoint point) const
{
    return editingText() && controlAt(point, Tool::Text).gesture != Gesture::None;
}

int Editor::moveTarget(QPoint point, Tool tool) const
{
    const auto* mark = selected();
    if (tool == Tool::Select) {
        // 选择工具先找实际可见的标注，空心框不能挡住框内的文字、线段等内容。
        if (const int top = layers().hit(point, m_scale); top >= 0) return top;
    } else {
        // 绘图工具只直接操作当前选中的同类标注，其他位置可以继续绘制。
        if (!mark || mark->tool != tool) return -1;
        if (mark->segment() || tool == Tool::Text)
            return layers().hit(point, m_scale) == m_selected ? m_selected : -1;
        if (!mark->box()) return -1;
        if (mark->hit(point, m_scale)) return m_selected;
    }
    // 八个缩放手柄已单独命中。虚线框其余边缘和图形内部都可拖动。
    if (mark && mark->box()) {
        const bool border = mark->style.angle ? RotationFrame(*mark, m_scale, m_screen).borderHit(point)
                                             : bool(edges(mark->bounds(m_scale), point, qRound(3 * m_scale)));
        if (border || mark->insideOutline(point)) return m_selected;
    }
    return tool == Tool::Select ? layers().hitOutlineInterior(point) : -1;
}

Qt::CursorShape Editor::cursor(QPoint point, Tool tool) const
{
    if (movingEndpoint()) return m_endpointCursor;
    if (m_gesture == Gesture::RotateMark) return Qt::ClosedHandCursor;
    if (m_gesture == Gesture::ResizeMark) {
        if (selected()->tool == Tool::Text)
            return TextFrame(*selected(), m_scale, m_screen).resizeCursor(m_edges);
        return RotationFrame(*selected(), m_scale, m_screen).resizeCursor(m_edges);
    }
    if (m_gesture == Gesture::MoveMark) return Qt::SizeAllCursor;
    if (m_gesture == Gesture::Draw) return m_movingDraft ? Qt::SizeAllCursor : Qt::CrossCursor;
    if (tool == Tool::Watermark) tool = Tool::Select;
    if (const auto control = controlAt(point, tool); control.gesture != Gesture::None) return control.cursor;
    if (editingText()) return selected()->hit(point, m_scale) ? Qt::IBeamCursor : Qt::ArrowCursor;
    if (moveTarget(point, tool) >= 0) return Qt::SizeAllCursor;
    if (tool == Tool::Text) return Qt::IBeamCursor;
    return tool == Tool::Select && crop().contains(point) ? Qt::ArrowCursor : Qt::CrossCursor;
}

bool Editor::press(QPoint point, Tool tool, Style style)
{
    if (busy()) return true;
    if (crop().isEmpty() || !m_screen.contains(point)) return false;
    m_previewLayers.reset();
    if (tool == Tool::Watermark) tool = Tool::Select;
    m_origin = point;
    if (const auto control = controlAt(point, tool); control.gesture != Gesture::None) {
        m_gesture = control.gesture;
        m_edges = control.edges;
        if (adjustingCrop()) deselect();
        if (movingEndpoint()) {
            m_directionOrigin = point;
            m_endpointCursor = control.cursor;
        }
    } else if (editingText()) {
        return false;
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
        // 图形的角度只属于当前标注，连续绘制不继承上一项的旋转。
        if (mark.box()) mark.style.angle = 0;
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
        m_selected = m_scene.layers.append(std::move(mark));
    }
    return true;
}

void Editor::moveMark(QPoint delta)
{
    auto& mark = m_scene.layers.edit(m_selected);
    if (mark.tool == Tool::Text || (mark.box() && mark.style.angle)) {
        mark.translate(delta);
        fitToCanvas(mark, m_screen, m_scale);
        return;
    }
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
        m_scene.layers.edit(m_selected) = m_before.layers.marks().at(m_selected);
        moveMark(delta);
    } else if (m_gesture == Gesture::RotateMark
               || (m_gesture == Gesture::ResizeMark && (selected()->tool == Tool::Text || selected()->style.angle))) {
        // 旋转及换行都会改变外接矩形。始终在按下时的局部坐标系计算，避免连续拖动累积误差。
        const auto& original = m_before.layers.marks().at(m_selected);
        auto& mark = m_scene.layers.edit(m_selected);
        mark = original;
        if (delta.isNull()) return;
        const auto transform = [&](const auto& frame) {
            if (m_gesture == Gesture::RotateMark)
                mark.style.angle = frame.angleForDrag(m_origin, point, constrain);
            else
                frame.resize(mark, m_edges, bounded(point, m_screen) - m_origin);
        };
        if (original.tool == Tool::Text) transform(TextFrame(original, m_scale, m_screen));
        else transform(RotationFrame(original, m_scale, m_screen));
        fitToCanvas(mark, m_screen, m_scale);
    } else if (m_gesture == Gesture::ResizeMark || movingEndpoint()) {
        const auto& original = m_before.layers.marks().at(m_selected);
        auto& mark = m_scene.layers.edit(m_selected);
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
            const auto initial = original.bounds(m_scale);
            const auto rect = resize(initial, m_edges, delta, m_screen);
            // 逆向绘制的起终点不一定是左上和右下。原地松开或拖回原位时保留原值。
            if (rect == initial) {
                mark = original;
                return;
            }
            mark.start = rect.topLeft();
            mark.end = rect.bottomRight();
        }
    } else if (m_movingDraft) {
        moveMark(point + m_drawOffset - selected()->end);
        m_origin = selected()->start;
    } else {
        auto& mark = m_scene.layers.edit(m_selected);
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
            fitToCanvas(mark, m_screen, m_scale);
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
        const auto& old = m_before.layers.marks().at(m_selected);
        changed = old.start != selected()->start || old.end != selected()->end
            || old.textBox != selected()->textBox || old.style.angle != selected()->style.angle;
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
    if (!editingText()) deselect();
}

void Editor::nudge(QPoint delta)
{
    const Scene before = m_scene;
    if (selected()) {
        moveMark(delta);
        if (selected()->start == before.layers.marks().at(m_selected).start) return;
    } else {
        m_scene.crop.translate(motion(crop(), delta, m_screen));
        if (crop() == before.crop) return;
    }
    remember(before);
}

LayerStack& Editor::previewLayers()
{
    if (!m_previewLayers) m_previewLayers = m_scene.layers;
    return *m_previewLayers;
}

void Editor::previewHighlight(int opacity)
{
    // 每个亮区各自保留形状，共用同一层背景遮罩。拖动只改预览，松手后整体记入一次撤销。
    opacity = qBound(0, opacity, 100);
    const int original = m_scene.layers.highlightOpacity();
    if (original < 0 || original == opacity) {
        m_previewLayers.reset();
        return;
    }
    previewLayers().setHighlightOpacity(opacity);
}

void Editor::previewSize(int size, Tool active)
{
    if ((selected() ? selected()->tool : active) == Tool::Highlight) {
        previewHighlight(size);
        return;
    }
    if (m_selected < 0) return;
    auto style = m_scene.layers.marks().at(m_selected).style;
    style.size = size;
    previewStyle(style);
}

void Editor::previewAngle(int angle)
{
    if (!selected() || selected()->tool != Tool::Text) return;
    auto style = m_scene.layers.marks().at(m_selected).style;
    style.angle = qBound(-180, angle, 180);
    previewStyle(style);
}

void Editor::previewStyle(Style style)
{
    const auto& original = m_scene.layers.marks().at(m_selected);
    if (sameStyle(style, original.style)) {
        m_previewLayers.reset();
        return;
    }
    // 同一次拖动复用预览图层，每一帧都从原标注计算，避免文字位置累积变化。
    auto& mark = previewLayers().edit(m_selected);
    mark = original;
    applyStyle(mark, style);
}

void Editor::setStyle(Style style, Tool active)
{
    m_previewLayers.reset();
    if ((selected() ? selected()->tool : active) == Tool::Highlight) {
        previewHighlight(style.size);
        if (selected() && selected()->style.ellipse != style.ellipse)
            previewLayers().edit(m_selected).style.ellipse = style.ellipse;
        if (m_previewLayers) {
            remember(m_scene);
            m_scene.layers = std::move(*m_previewLayers);
            m_previewLayers.reset();
        }
        return;
    }
    if (!selected()) return;
    if (selected()->box()) style.angle = selected()->style.angle;
    if (sameStyle(selected()->style, style)) return;
    remember(m_scene);
    applyStyle(m_scene.layers.edit(m_selected), style);
}

void Editor::applyStyle(Mark& mark, Style style) const
{
    mark.style = style;
    if (mark.tool == Tool::Text || mark.tool == Tool::Number) fitToCanvas(mark, m_screen, m_scale);
}

void Editor::beginText(QPoint point, Style style, bool replace, int logicalWidth)
{
    if (busy()) return;
    finishText(true);
    m_previewLayers.reset();
    m_textBefore = m_scene;
    if (replace && selected() && selected()->tool == Tool::Text) return;
    Mark item{Tool::Text, style, point, point};
    item.textBox.setWidth(qBound(0, qRound(logicalWidth * m_scale), m_screen.width()));
    m_selected = m_scene.layers.append(std::move(item));
    fitToCanvas(m_scene.layers.edit(m_selected), m_screen, m_scale);
}

void Editor::updateText(const QString& text)
{
    if (!editingText()) return;
    auto& item = m_scene.layers.edit(m_selected);
    if (item.text == text) return;
    m_previewLayers.reset();
    // 旋转后换行会改变框中心，保持首行起点不动，让后续行沿文字的局部纵轴增长。
    const auto origin = [&] { return TextFrame(item, m_scale).documentTransform().map(QPointF()); };
    const auto before = item.style.angle ? origin() : QPointF();
    item.text = text;
    if (item.style.angle) item.translate((before - origin()).toPoint());
    fitToCanvas(item, m_screen, m_scale);
}

void Editor::finishText(bool commit)
{
    if (!editingText()) return;
    if (busy()) cancel();
    m_previewLayers.reset();
    Scene before = std::move(*m_textBefore);
    m_textBefore.reset();
    const bool added = m_selected >= before.layers.marks().size();
    const auto& item = *selected();
    if (!commit || item.text.trimmed().isEmpty()) {
        m_scene = std::move(before);
        if (added) m_selected = -1;
        return;
    }
    if (!added) {
        const auto& original = before.layers.marks().at(m_selected);
        if (item.text == original.text && item.start == original.start && item.textBox == original.textBox
            && sameStyle(item.style, original.style)) return;
    }
    remember(before);
}

void Editor::setText(QPoint point, const QString& text, Style style, bool replace)
{
    if (busy() || text.trimmed().isEmpty()) return;
    beginText(point, style, replace, 0);
    updateText(text);
    finishText(true);
}

void Editor::previewWatermark(const Watermark& value)
{
    // 清空文本只临时隐藏水印，再次输入时保留其在已提交图层中的位置。
    m_previewLayers = m_scene.layers;
    m_previewLayers->setWatermark(normalizedWatermark(value));
}

void Editor::setWatermark(const Watermark& value)
{
    auto next = normalizedWatermark(value);
    cancelWatermarkPreview();
    // 空输入只结束预览，已有水印必须显式移除。
    const auto* current = watermark();
    if (next.text.isEmpty() || (current && *current == next)) return;
    remember(m_scene);
    m_scene.layers.setWatermark(std::move(next));
}

void Editor::removeWatermark()
{
    cancelWatermarkPreview();
    if (!watermark()) return;
    remember(m_scene);
    m_scene.layers.removeWatermark();
}

void Editor::remove()
{
    finishText(true);
    if (!selected()) return;
    remember(m_scene);
    m_scene.layers.remove(m_selected);
    deselect();
}

void Editor::clearMarks()
{
    finishText(true);
    m_previewLayers.reset();
    if (marks().isEmpty() && !watermark()) return;
    remember(m_scene);
    m_scene.layers = {};
    deselect();
}

void Editor::undo()
{
    finishText(true);
    m_previewLayers.reset();
    if (!canUndo()) return;
    m_redo.append(m_scene);
    m_scene = m_undo.takeLast();
    deselect();
}

void Editor::redo()
{
    finishText(true);
    m_previewLayers.reset();
    if (!canRedo()) return;
    m_undo.append(m_scene);
    m_scene = m_redo.takeLast();
    deselect();
}

} // namespace Capture
