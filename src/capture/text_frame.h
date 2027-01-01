#pragma once

#include "rotation_frame.h"
#include <QTextDocument>

namespace Capture {

// 文字在旋转前的物理坐标系内排版，调整宽度后按实际内容重新计算高度。
class TextFrame final : public RotationFrame {
public:
    TextFrame(const Mark& mark, qreal scale, QRect screen = {});
    QTransform documentTransform() const;
    const QTextDocument& document() const { return m_document; }
    void resize(Mark& out, Qt::Edges edges, QPoint delta) const;
    void drawText(QPainter& painter, QColor color) const;

private:
    int naturalHeight() const;
    int m_padding;
    int m_minWidth;
    QTextDocument m_document;
};

} // namespace Capture
