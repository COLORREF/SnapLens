#include "editor.h"
#include "rendering/selection_geometry.h"
#include <QFontMetrics>
#include <QLineF>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <cmath>

namespace Capture {
namespace {
QPoint bounded(QPoint point, QRect area)
{
    return {qBound(area.left(), point.x(), area.right()), qBound(area.top(), point.y(), area.bottom())};
}

QPoint motion(QRect box, QPoint delta, QRect area)
{
    const auto range = [](int a, int b, int value) { return qBound(qMin(a, 0), value, qMax(b, 0)); };
    return {range(area.left() - box.left(), area.right() - box.right(), delta.x()),
            range(area.top() - box.top(), area.bottom() - box.bottom(), delta.y())};
}

void fitLabel(Mark& mark, QRect crop, qreal scale)
{
    if (mark.tool != Tool::Text && mark.tool != Tool::Number) return;
    const auto box = mark.bounds(scale);
    const int x = qBound(crop.left(), box.left(), crop.left() + qMax(0, crop.width() - box.width()));
    const int y = qBound(crop.top(), box.top(), crop.top() + qMax(0, crop.height() - box.height()));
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

int Mark::width(qreal scale) const
{
    static constexpr int strokes[] = {2, 3, 5, 8};
    static constexpr int letters[] = {16, 22, 30, 42};
    static constexpr int blocks[] = {8, 14, 22, 32};
    const int i = qBound(0, style.size, 3);
    int value = strokes[i];
    if (tool == Tool::Text || tool == Tool::Number) value = letters[i];
    if (tool == Tool::Marker || tool == Tool::Mosaic) value = blocks[i];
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
    return points.isEmpty() ? dragBounds(start, end) : points.boundingRect();
}

bool Mark::hit(QPoint point, qreal scale) const
{
    const QRect box = bounds(scale);
    if (privacy() || tool == Tool::Text || tool == Tool::Number) return box.contains(point);
    const int tolerance = qRound(5 * scale + width(scale) / 2.);
    if (!box.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(point)) return false;
    QPainterPath path;
    if (tool == Tool::Rectangle) path.addRect(box);
    else if (tool == Tool::Ellipse) path.addEllipse(box);
    else if (points.size() > 1) path.addPolygon(QPolygonF(points));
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

const Mark* Editor::selected() const
{
    return m_selected < 0 ? nullptr : &m_scene.marks.at(m_selected);
}

bool Editor::hasPrivacy() const
{
    for (const auto& mark : marks())
        if (mark.privacy() && mark.bounds(m_scale).intersects(crop())) return true;
    return false;
}

void Editor::clear()
{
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
    for (auto layer : {Tool::Cover, Tool::Mosaic, Tool::Select}) {
        for (int i = int(marks().size()) - 1; i >= 0; --i) {
            const auto& mark = marks()[i];
            if ((mark.privacy() ? mark.tool : Tool::Select) == layer && mark.hit(point, m_scale)) return i;
        }
    }
    return -1;
}

Qt::Edges Editor::markEdges(QPoint point) const
{
    const auto* mark = selected();
    if (!mark || !crop().contains(point)) return {};
    if (mark->segment()) {
        if (QLineF(point, mark->start).length() <= 6 * m_scale) return Qt::LeftEdge;
        if (QLineF(point, mark->end).length() <= 6 * m_scale) return Qt::RightEdge;
    }
    if (mark->box()) {
        const auto box = mark->bounds(m_scale);
        for (auto handle : handles(box))
            if (QLineF(point, handle).length() <= 6 * m_scale) return edges(box, point, qRound(6 * m_scale));
    }
    return {};
}

Qt::CursorShape Editor::cursor(QPoint point, Tool tool) const
{
    const auto frame = frameHit(crop(), m_screen, m_scale, point);
    if (frame.resize) return resizeCursor(frame.resize);
    if (frame.move) return Qt::SizeAllCursor;
    if (auto edge = markEdges(point)) return selected()->segment() ? Qt::CrossCursor : resizeCursor(edge);
    if (!crop().contains(point)) return Qt::CrossCursor;
    if (tool == Tool::Text) return Qt::IBeamCursor;
    if (tool == Tool::Select) return hit(point) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor;
    return Qt::CrossCursor;
}

bool Editor::press(QPoint point, Tool tool, Style style)
{
    if (busy()) return true;
    m_origin = point;
    const auto frame = frameHit(crop(), m_screen, m_scale, point);
    if (frame.resize || frame.move) {
        deselect();
        m_edges = frame.resize;
        m_gesture = frame.resize ? Gesture::ResizeCrop : Gesture::MoveCrop;
    } else if ((m_edges = markEdges(point))) {
        m_gesture = Gesture::ResizeMark;
    } else if (!crop().contains(point)) {
        return false;
    } else if (tool == Tool::Select) {
        m_selected = hit(point);
        // 空白处只取消标注选择，等待可能的双击，不建立拖动手势。
        if (!selected()) return true;
        m_gesture = Gesture::MoveMark;
    } else {
        if (tool == Tool::Text) return false;
        m_gesture = Gesture::Draw;
    }
    m_before = m_scene;
    if (m_gesture == Gesture::Draw) {
        Mark mark{tool, style, point, point};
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
    mark.translate(motion(mark.bounds(m_scale), delta, crop()));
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
    } else if (m_gesture == Gesture::ResizeMark) {
        const auto& original = m_before.marks.at(m_selected);
        auto& mark = m_scene.marks[m_selected];
        if (mark.segment()) {
            if (m_edges == Qt::LeftEdge) mark.start = bounded(original.start + delta, crop());
            else mark.end = bounded(original.end + delta, crop());
        } else {
            const auto rect = resize(original.bounds(m_scale), m_edges, delta, crop());
            mark.start = rect.topLeft();
            mark.end = rect.bottomRight();
        }
    } else {
        auto& mark = m_scene.marks[m_selected];
        if (constrain && mark.box()) {
            const auto d = bounded(point, crop()) - m_origin;
            const int side = qMin(qAbs(d.x()), qAbs(d.y()));
            point = m_origin + QPoint(d.x() < 0 ? -side : side, d.y() < 0 ? -side : side);
        } else if (constrain && mark.segment()) {
            QLineF line(m_origin, point);
            line.setAngle(qRound(line.angle() / 45.) * 45.);
            point = line.p2().toPoint();
        }
        mark.end = bounded(point, crop());
        if (!mark.points.isEmpty() && mark.points.last() != mark.end) mark.points.append(mark.end);
        if (mark.tool == Tool::Number) {
            mark.start = mark.end;
            fitLabel(mark, crop(), m_scale);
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

void Editor::setStyle(Style style)
{
    if (!selected()) return;
    if (selected()->style.size == style.size && selected()->style.color == style.color) return;
    remember(m_scene);
    m_scene.marks[m_selected].style = style;
    fitLabel(m_scene.marks[m_selected], crop(), m_scale);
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
    fitLabel(m_scene.marks[m_selected], crop(), m_scale);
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
    if (marks().isEmpty()) return;
    remember(m_scene);
    m_scene.marks.clear();
    deselect();
}

void Editor::undo()
{
    if (!canUndo()) return;
    m_redo.append(m_scene);
    m_scene = m_undo.takeLast();
    deselect();
}

void Editor::redo()
{
    if (!canRedo()) return;
    m_undo.append(m_scene);
    m_scene = m_redo.takeLast();
    deselect();
}

} // namespace Capture
