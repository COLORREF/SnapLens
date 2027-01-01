#include "text_frame.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QtMath>

namespace Capture {

TextFrame::TextFrame(const Mark& mark, qreal scale, QRect screen)
    : RotationFrame(scale, mark.style.angle), m_padding(qRound(5 * scale)),
      m_minWidth(qMax(qRound(40 * scale), mark.width(scale) + 2 * m_padding))
{
    m_document.setUndoRedoEnabled(false);
    m_document.setDocumentMargin(0);
    m_document.setDefaultFont(mark.font(scale));
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_document.setDefaultTextOption(option);
    m_document.setPlainText(mark.text);
    const int width = qMax(m_minWidth, mark.textBox.width() > 0 ? mark.textBox.width()
        : qCeil(m_document.idealWidth()) + 2 * m_padding);
    m_document.setTextWidth(width - 2 * m_padding);
    const int height = qMax(mark.textBox.height(), naturalHeight());
    setGeometry(QRectF(mark.start, QSize(width, height)), screen);
}

int TextFrame::naturalHeight() const
{
    return qCeil(m_document.size().height()) + 2 * m_padding;
}

QTransform TextFrame::documentTransform() const
{
    auto result = m_transform;
    return result.translate(m_rect.left() + m_padding, m_rect.top() + m_padding);
}

void TextFrame::resize(Mark& out, Qt::Edges edges, QPoint delta) const
{
    // 宽高沿文本框的局部坐标轴变化。换行产生的额外高度永远不写入用户设置的最小高度。
    const QPoint local = QTransform().rotate(-m_angle).map(delta);
    if (edges & (Qt::LeftEdge | Qt::RightEdge))
        out.textBox.setWidth(qMax(m_minWidth, qRound(m_rect.width()) + (edges & Qt::LeftEdge ? -local.x() : local.x())));
    const auto vertical = edges & (Qt::TopEdge | Qt::BottomEdge);
    if (vertical) {
        const int h = qRound(m_rect.height()) + (edges & Qt::TopEdge ? -local.y() : local.y());
        out.textBox.setHeight(qMax(0, h));
    }
    // 角手柄同时改变宽高，以新宽度折行后的内容高度判断是否需要保留手动高度。
    const TextFrame next(out, m_scale);
    if (vertical && out.textBox.height() <= next.naturalHeight()) out.textBox.setHeight(0);
    out.translate(anchorOffset(next, edges));
}

void TextFrame::drawText(QPainter& p, QColor color) const
{
    p.save();
    p.setTransform(documentTransform(), true);
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(QPalette::Text, color);
    m_document.documentLayout()->draw(&p, context);
    p.restore();
}

} // namespace Capture
