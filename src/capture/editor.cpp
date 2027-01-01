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
        && a.ellipse == b.ellipse && a.angle == b.angle && a.brush == b.brush && a.brushWidth == b.brushWidth;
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

} // namespace

Editor::Editor(QSize pixels, qreal scale) : m_screen(QPoint(), pixels), m_scale(scale) {}

const Mark* Editor::selected() const
{
    return m_selected < 0 ? nullptr : &marks().at(m_selected);
}

void Editor::deselect()
{
    cancel();
    finishText(true);
    cancelPreview();
    m_selected = -1;
}

void Editor::clear()
{
    m_textBefore.reset();
    m_scene = {};
    m_active.reset();
    m_undo.clear();
    m_redo.clear();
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
    deselect();
    if (box != crop()) remember(m_scene);
    m_scene.crop = box;
}

bool Editor::adjustingSegment() const
{
    return movingEndpoint() || (gesture() == Gesture::MoveMark && selected() && selected()->segment());
}

bool Editor::adjustingBox() const
{
    return (gesture() == Gesture::MoveMark || gesture() == Gesture::ResizeMark || gesture() == Gesture::RotateMark)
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
        if (const auto grip = frame.edges(point))
            return {Gesture::ResizeMark, resizeCursor(grip, mark->style.angle), grip};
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
        const bool border = RotationFrame(*mark, m_scale, m_screen).borderHit(point);
        if (border || mark->insideOutline(point)) return m_selected;
    }
    return tool == Tool::Select ? layers().hitOutlineInterior(point) : -1;
}

Editor::Control Editor::hitAt(QPoint point, Tool tool) const
{
    if (tool == Tool::Watermark) tool = Tool::Select;
    if (const auto control = controlAt(point, tool); control.gesture != Gesture::None) return control;
    if (editingText())
        return {Gesture::None, selected()->hit(point, m_scale) ? Qt::IBeamCursor : Qt::ArrowCursor};
    if (const int target = moveTarget(point, tool); target >= 0)
        return {Gesture::MoveMark, Qt::SizeAllCursor, {}, target};
    if (tool == Tool::Text) return {Gesture::None, Qt::IBeamCursor};
    if (tool == Tool::Select) return {Gesture::None, crop().contains(point) ? Qt::ArrowCursor : Qt::CrossCursor};
    return {Gesture::Draw, Qt::CrossCursor};
}

bool Editor::emptyCropHit(QPoint point) const
{
    return !busy() && !editingText() && crop().contains(point)
        && hitAt(point, Tool::Select).gesture == Gesture::None;
}

Qt::CursorShape Editor::cursor(QPoint point, Tool tool) const
{
    if (!m_active) return hitAt(point, tool).cursor;
    if (gesture() == Gesture::RotateMark) return Qt::ClosedHandCursor;
    if (m_active->movingDraft) return Qt::SizeAllCursor;
    return m_active->hit.cursor;
}

bool Editor::press(QPoint point, Tool tool, Style style)
{
    if (busy()) return true;
    if (crop().isEmpty() || !m_screen.contains(point)) return false;
    cancelPreview();
    const auto hit = hitAt(point, tool);
    if (hit.gesture == Gesture::None) {
        if (editingText() || tool == Tool::Text) return false;
        // 框外空白交给覆盖层重新框选，框内空白只取消选择。
        deselect();
        return crop().contains(point);
    }
    m_active = ActiveGesture{hit, m_scene, point, point};
    if (hit.target >= 0) m_selected = hit.target;
    if (adjustingCrop()) m_selected = -1;
    if (hit.gesture == Gesture::Draw) {
        Mark mark{tool, style, point, point};
        // 图形的角度只属于当前标注，连续绘制不继承上一项的旋转。
        if (mark.box() || mark.brush()) mark.style.angle = 0;
        if (tool == Tool::Pen || tool == Tool::Marker || mark.brush()) mark.points.append(point);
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
    if (gesture() != Gesture::Draw || !selected()->box() || m_active->movingDraft == enabled) return false;
    // Shift 约束或屏幕边缘可能让端点偏离鼠标，切换模式时保留偏移，避免框跳动。
    m_active->drawOffset = selected()->end - pointer;
    m_active->movingDraft = enabled;
    return true;
}

void Editor::dragCrop(QPoint point)
{
    const auto& active = *m_active;
    const auto initial = active.before.crop;
    auto delta = point - active.origin;
    // 抓住框外手柄时保留按下偏移，到达屏幕边缘后仍能把选区拖到最边上。
    const auto offset = active.origin - bounded(active.origin, initial);
    if ((offset.x() < 0 && point.x() <= m_screen.left()) || (offset.x() > 0 && point.x() >= m_screen.right()))
        delta.rx() += offset.x();
    if ((offset.y() < 0 && point.y() <= m_screen.top()) || (offset.y() > 0 && point.y() >= m_screen.bottom()))
        delta.ry() += offset.y();
    m_scene.crop = gesture() == Gesture::ResizeCrop ? resize(initial, active.hit.edges, delta, m_screen)
                                                   : initial.translated(motion(initial, delta, m_screen));
}

void Editor::dragDraft(QPoint point, bool constrain)
{
    auto& active = *m_active;
    if (active.movingDraft) {
        moveMark(point + active.drawOffset - selected()->end);
        active.origin = selected()->start;
        return;
    }
    auto& mark = m_scene.layers.edit(m_selected);
    point = bounded(point + active.drawOffset, m_screen);
    if (constrain && mark.box()) {
        const auto d = point - active.origin;
        const int side = qMin(qAbs(d.x()), qAbs(d.y()));
        point = active.origin + QPoint(d.x() < 0 ? -side : side, d.y() < 0 ? -side : side);
    } else if (constrain && mark.segment()) {
        point = snapSegment(active.origin, point, m_screen);
    }
    mark.end = point;
    if (!mark.points.isEmpty() && mark.points.last() != point) mark.points.append(point);
    if (mark.tool == Tool::Number) {
        mark.start = mark.end;
        fitToCanvas(mark, m_screen, m_scale);
    }
}

void Editor::dragEndpoint(Mark& mark, QPoint point, bool constrain)
{
    auto& active = *m_active;
    // 按最近一段位移判断方向，转向不必越过按下位置。轻微抖动或斜向移动时保留原光标。
    const auto movement = point - active.directionOrigin;
    const int dx = qAbs(movement.x()), dy = qAbs(movement.y());
    if (qMax(dx, dy) >= qRound(3 * m_scale)) {
        if (qAbs(dx - dy) >= qRound(2 * m_scale))
            active.hit.cursor = dx > dy ? Qt::SizeHorCursor : Qt::SizeVerCursor;
        active.directionOrigin = point;
    }
    const bool start = gesture() == Gesture::MoveStart;
    const QPoint anchor = start ? mark.end : mark.start;
    auto& moving = start ? mark.start : mark.end;
    const QPoint target = moving + (point - active.origin);
    moving = constrain && point != active.origin ? snapSegment(anchor, target, m_screen) : bounded(target, m_screen);
}

void Editor::dragFrame(Mark& mark, QPoint point, bool constrain)
{
    const auto& active = *m_active;
    if (gesture() == Gesture::ResizeMark && mark.box() && !mark.style.angle) {
        const auto initial = mark.bounds(m_scale);
        const auto rect = resize(initial, active.hit.edges, point - active.origin, m_screen);
        // 逆向绘制的起终点不一定是左上和右下。缩放受限时仍保留原值。
        if (rect == initial) return;
        mark.start = rect.topLeft();
        mark.end = rect.bottomRight();
        return;
    }

    // 旋转及换行都会改变外接矩形，沿标注自身的局部坐标轴调整。
    const auto transform = [&](const auto& frame) {
        if (gesture() == Gesture::RotateMark)
            mark.style.angle = frame.angleForDrag(active.origin, point, constrain);
        else
            frame.resize(mark, active.hit.edges, bounded(point, m_screen) - active.origin);
    };
    if (mark.tool == Tool::Text) transform(TextFrame(mark, m_scale, m_screen));
    else transform(RotationFrame(mark, m_scale, m_screen));
    fitToCanvas(mark, m_screen, m_scale);
}

void Editor::drag(QPoint point, bool constrain)
{
    if (!m_active) return;
    if (adjustingCrop()) return dragCrop(point);
    if (gesture() == Gesture::Draw) return dragDraft(point, constrain);

    // 单击选择或拖回起点时直接复用原图层，不拆分共享的标注列表。
    if (point == m_active->origin && !movingEndpoint()) {
        m_scene.layers = m_active->before.layers;
        return;
    }
    // 每帧从按下时的原标注重新计算，避免拖动时累积舍入误差。
    auto& mark = m_scene.layers.edit(m_selected);
    mark = m_active->before.layers.marks().at(m_selected);
    if (gesture() == Gesture::MoveMark) return moveMark(point - m_active->origin);
    if (movingEndpoint()) return dragEndpoint(mark, point, constrain);
    dragFrame(mark, point, constrain);
}

void Editor::release(QPoint point, bool constrain)
{
    if (!m_active) return;
    drag(point, constrain);
    const auto& before = m_active->before;
    const auto* mark = selected();
    bool changed = crop() != before.crop;
    if (gesture() == Gesture::Draw) {
        if (mark->start == mark->end && mark->points.isEmpty() && !mark->number) return cancel();
        changed = true;
    } else if (movingEndpoint() && mark->start == mark->end) {
        m_scene = before;
    } else if (mark) {
        const auto& old = before.layers.marks().at(m_selected);
        changed = old.start != mark->start || old.end != mark->end
            || old.textBox != mark->textBox || old.style.angle != mark->style.angle;
    }
    if (changed) remember(before);
    m_active.reset();
}

void Editor::cancel()
{
    if (!m_active) return;
    m_scene = std::move(m_active->before);
    m_active.reset();
    if (!editingText()) m_selected = -1;
}

void Editor::nudge(QPoint delta)
{
    cancelPreview();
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

void Editor::commitPreview()
{
    if (!m_previewLayers) return;
    if (!m_previewLayers->sharesContentWith(m_scene.layers)) {
        remember(m_scene);
        m_scene.layers = std::move(*m_previewLayers);
    }
    cancelPreview();
}

void Editor::previewSize(int size, Tool active)
{
    auto style = m_selected < 0 ? Style{} : m_scene.layers.marks().at(m_selected).style;
    style.size = size;
    previewStyle(style, active);
}

void Editor::previewBrushWidth(int width, Tool active)
{
    if (!selected() || !selected()->brush()) return;
    auto style = m_scene.layers.marks().at(m_selected).style;
    style.brushWidth = width;
    previewStyle(style, active);
}

void Editor::previewAngle(int angle)
{
    if (!selected() || selected()->tool != Tool::Text) return;
    auto style = m_scene.layers.marks().at(m_selected).style;
    style.angle = qBound(-180, angle, 180);
    previewStyle(style, Tool::Text);
}

void Editor::previewStyle(Style style, Tool active)
{
    const auto* original = m_selected < 0 ? nullptr : &m_scene.layers.marks().at(m_selected);
    if ((original ? original->tool : active) == Tool::Highlight) {
        // 不透明度由所有亮区共享，形状只属于当前亮区。
        m_previewLayers = m_scene.layers;
        m_previewLayers->setHighlightOpacity(style.size);
        if (original && original->style.ellipse != style.ellipse)
            m_previewLayers->edit(m_selected).style.ellipse = style.ellipse;
        return;
    }
    if (original && isFilterTool(original->tool)) {
        // 框选和画笔是两种不同的几何形状，切换工具模式不改变已有标注。
        auto filter = original->style;
        filter.size = style.size;
        if (original->brush() && style.brush)
            filter.brushWidth = qBound(BrushWidthRange.minimum, style.brushWidth, BrushWidthRange.maximum);
        style = filter;
    } else if (original && original->box()) {
        style.angle = original->style.angle;
    }
    if (!original || sameStyle(style, original->style)) {
        cancelPreview();
        return;
    }
    // 同一次拖动复用预览图层，每一帧都从原标注计算，避免文字位置累积变化。
    if (!m_previewLayers) m_previewLayers = m_scene.layers;
    auto& mark = m_previewLayers->edit(m_selected);
    mark = *original;
    mark.style = style;
    if (mark.tool == Tool::Text || mark.tool == Tool::Number) fitToCanvas(mark, m_screen, m_scale);
}

void Editor::setStyle(Style style, Tool active)
{
    previewStyle(style, active);
    commitPreview();
}

void Editor::beginText(QPoint point, Style style, bool replace, int logicalWidth)
{
    if (busy()) return;
    finishText(true);
    cancelPreview();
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
    cancelPreview();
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
    cancel();
    cancelPreview();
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
    auto next = normalizedWatermark(value);
    m_previewLayers = m_scene.layers;
    m_previewLayers->setWatermark(std::move(next));
}

void Editor::setWatermark(const Watermark& value)
{
    previewWatermark(value);
    // 空输入只结束预览，已有水印必须显式移除。
    if (watermark()) commitPreview();
    else cancelPreview();
}

void Editor::removeWatermark()
{
    m_previewLayers = m_scene.layers;
    m_previewLayers->removeWatermark();
    commitPreview();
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
    deselect();
    if (layers().count() == 0) return;
    remember(m_scene);
    m_scene.layers = {};
}

void Editor::undo()
{
    deselect();
    if (!canUndo()) return;
    m_redo.append(m_scene);
    m_scene = m_undo.takeLast();
}

void Editor::redo()
{
    deselect();
    if (!canRedo()) return;
    m_undo.append(m_scene);
    m_scene = m_redo.takeLast();
}

} // namespace Capture
