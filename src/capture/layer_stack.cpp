#include "layer_stack.h"
#include <algorithm>
#include <utility>

namespace Capture {

bool LayerStack::sharesContentWith(const LayerStack& other) const
{
    // 预览快照持有同一份标注数据。编辑任意标注会让 QList 分离。
    return m_marks.isSharedWith(other.m_marks) && m_highlightOpacity == other.m_highlightOpacity
        && m_watermarkDepth == other.m_watermarkDepth && m_watermark == other.m_watermark;
}

Layer LayerStack::at(int depth) const
{
    Q_ASSERT(depth >= 0 && depth < count());
    if (depth == m_watermarkDepth) return {LayerKind::Watermark};
    const int index = m_watermark && depth > m_watermarkDepth ? depth - 1 : depth;
    return {m_marks.at(index).kind(), index};
}

int LayerStack::append(Mark mark)
{
    if (mark.tool == Tool::Highlight) {
        if (m_highlightOpacity < 0) m_highlightOpacity = qBound(0, mark.style.size, 100);
        mark.style.size = 0;
    }
    const int index = int(m_marks.size());
    m_marks.append(std::move(mark));
    return index;
}

void LayerStack::remove(int index)
{
    const bool highlight = m_marks.at(index).tool == Tool::Highlight;
    if (index < m_watermarkDepth) --m_watermarkDepth;
    m_marks.removeAt(index);
    if (highlight && std::none_of(m_marks.cbegin(), m_marks.cend(),
                                  [](const Mark& mark) { return mark.tool == Tool::Highlight; }))
        m_highlightOpacity = -1;
}

void LayerStack::setWatermark(Watermark value)
{
    if (value.text.isEmpty()) {
        removeWatermark();
        return;
    }
    if (!m_watermark) m_watermarkDepth = count();
    m_watermark = std::move(value);
}

void LayerStack::removeWatermark()
{
    m_watermark.reset();
    m_watermarkDepth = -1;
}

int LayerStack::hit(QPoint point, qreal scale) const
{
    for (int depth = count() - 1; depth >= 0; --depth) {
        const auto index = at(depth).markIndex;
        if (index >= 0 && m_marks.at(index).hit(point, scale)) return index;
    }
    return -1;
}

int LayerStack::hitOutlineInterior(QPoint point) const
{
    // 未命中可见笔迹时，选择工具才尝试拖动空心框的内部。
    for (int depth = count() - 1; depth >= 0; --depth) {
        const auto index = at(depth).markIndex;
        if (index >= 0 && m_marks.at(index).insideOutline(point)) return index;
    }
    return -1;
}

QRegion LayerStack::fillsAbove(int depth, const QRect& area) const
{
    QRegion covered;
    for (int i = depth + 1; i < count(); ++i) {
        const auto layer = at(i);
        if (layer.kind == LayerKind::Fill)
            covered += m_marks.at(layer.markIndex).fillRegion().intersected(area);
    }
    return covered;
}

HighlightMask LayerStack::highlightMask(const QRect& frame) const
{
    HighlightMask mask;
    if (frame.isEmpty() || highlightOpacity() <= 0) return mask;
    // 共享遮罩只在最后一个有效亮区的位置合成一次。纯框外的亮区不能改变成图。
    mask.lights.setFillRule(Qt::WindingFill);
    for (int depth = 0; depth < count(); ++depth) {
        const auto layer = at(depth);
        if (layer.kind != LayerKind::Highlight) continue;
        const auto& mark = m_marks.at(layer.markIndex);
        const auto light = mark.highlightPath();
        if (!light.boundingRect().intersects(frame) || !light.intersects(QRectF(frame))) continue;
        mask.lights.addPath(light);
        mask.depth = depth;
        mask.opacity = m_highlightOpacity;
    }
    return mask;
}

bool LayerStack::setHighlightOpacity(int opacity)
{
    opacity = qBound(0, opacity, 100);
    if (m_highlightOpacity < 0 || opacity == m_highlightOpacity) return false;
    m_highlightOpacity = opacity;
    return true;
}

bool LayerStack::hasPrivacy(const QRect& crop, qreal scale) const
{
    for (const auto& mark : m_marks) {
        if ((mark.kind() == LayerKind::Mosaic || mark.kind() == LayerKind::Fill)
            && mark.bounds(scale).intersects(crop) && mark.fillRegion().intersects(crop)) return true;
    }
    return false;
}

} // namespace Capture
