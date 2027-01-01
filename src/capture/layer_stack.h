#pragma once

#include "mark.h"
#include <optional>

namespace Capture {

// depth 是从底到顶的图层位置。只有普通标注有可供编辑的 markIndex。
struct Layer {
    LayerKind kind;
    int markIndex = -1;
};

struct HighlightMask {
    QPainterPath lights;
    int depth = -1;
    int opacity = 0;
};

// 场景和预览都持有同一种图层栈。读取顺序、命中和增删集中在这里，编辑属性不会重排图层。
class LayerStack {
public:
    int count() const { return int(m_marks.size()) + int(m_watermark.has_value()); }
    Layer at(int depth) const;
    bool sharesContentWith(const LayerStack& other) const;

    const QList<Mark>& marks() const { return m_marks; }
    Mark& edit(int index) { return m_marks[index]; }
    int append(Mark mark);
    void remove(int index);

    const Watermark* watermark() const { return m_watermark ? &*m_watermark : nullptr; }
    void setWatermark(Watermark value);
    void removeWatermark();

    int hit(QPoint point, qreal scale) const;
    int hitOutlineInterior(QPoint point) const;
    QRegion fillsAbove(int depth, const QRect& area) const;
    HighlightMask highlightMask(const QRect& frame) const;
    int highlightOpacity() const { return m_highlightOpacity; }
    void setHighlightOpacity(int opacity);
    bool hasPrivacy(const QRect& crop, qreal scale) const;

private:
    // 标注按创建顺序存放。平铺水印是唯一没有手柄的图层，记录其插入位置。
    QList<Mark> m_marks;
    std::optional<Watermark> m_watermark;
    int m_watermarkDepth = -1;
    int m_highlightOpacity = -1; // 所有亮区共享一层遮罩，-1 表示没有亮区
};

} // namespace Capture
