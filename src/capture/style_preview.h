#pragma once

#include "mark.h"
#include <QImage>
#include <QWidget>

namespace Capture {

// 普通画笔、荧光笔和滤镜画笔共用同一条预览曲线。
QPainterPath previewStroke(const QRectF& area, qreal width);

// 样图仅包含固定的文字与表情。以屏幕物理分辨率调用与截图相同的滤镜。
class FilterPreview final : public QWidget
{
public:
    explicit FilterPreview(QWidget* parent);
    void setFilter(Tool tool, int strength, int brushWidth);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    Tool m_tool = Tool::Mosaic;
    int m_strength = 0;
    int m_brushWidth = 0; // 0 表示框选模式
    QImage m_source;
    QImage m_result;
    qreal m_scale = 0;
};

} // namespace Capture
