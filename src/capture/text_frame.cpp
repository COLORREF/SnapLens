#include "text_frame.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QtMath>
#include <array>

namespace Capture {
namespace {
using Edge = Qt::Edge;
const std::array<Qt::Edges, 8> grips = {
    Edge::TopEdge | Edge::LeftEdge, Edge::TopEdge, Edge::TopEdge | Edge::RightEdge, Edge::RightEdge,
    Edge::BottomEdge | Edge::RightEdge, Edge::BottomEdge, Edge::BottomEdge | Edge::LeftEdge, Edge::LeftEdge
};

QPointF grip(const QRectF& r, Qt::Edges edges)
{
    return {edges & Qt::LeftEdge ? r.left() : edges & Qt::RightEdge ? r.right() : r.center().x(),
            edges & Qt::TopEdge ? r.top() : edges & Qt::BottomEdge ? r.bottom() : r.center().y()};
}
} // namespace

TextFrame::TextFrame(const Mark& mark, qreal scale, QRect screen)
    : m_scale(scale), m_angle(mark.style.angle), m_padding(qRound(5 * scale)),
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
    const int height = qMax(mark.textBox.height(), qCeil(m_document.size().height()) + 2 * m_padding);
    m_rect = QRectF(mark.start, QSize(width, height));
    const auto center = m_rect.center();
    m_transform.translate(center.x(), center.y()).rotate(m_angle).translate(-center.x(), -center.y());

    // 贴屏时让旋转手柄换到仍能操作的一侧。
    const qreal margin = 10 * scale;
    const auto safe = QRectF(screen).adjusted(margin, margin, -margin, -margin);
    for (const auto side : {Qt::TopEdge, Qt::BottomEdge, Qt::RightEdge, Qt::LeftEdge}) {
        const auto base = grip(m_rect, side);
        QLineF normal(center, base);
        normal.setLength(normal.length() + 25 * scale);
        const auto handle = normal.p2();
        if (side != Qt::TopEdge && !safe.contains(m_transform.map(handle))) continue;
        m_handleBase = base;
        m_handle = handle;
        if (screen.isEmpty() || safe.contains(m_transform.map(handle))) break;
    }
}

QTransform TextFrame::documentTransform() const
{
    auto result = m_transform;
    return result.translate(m_rect.left() + m_padding, m_rect.top() + m_padding);
}

bool TextFrame::contains(QPoint point) const
{
    return m_rect.contains(m_transform.inverted().map(QPointF(point)));
}

bool TextFrame::borderHit(QPoint point) const
{
    const auto at = m_transform.inverted().map(QPointF(point));
    const qreal d = 4 * m_scale;
    return m_rect.adjusted(-d, -d, d, d).contains(at) && !m_rect.adjusted(d, d, -d, -d).contains(at);
}

QPoint TextFrame::rotationHandle() const
{
    return m_transform.map(m_handle).toPoint();
}

bool TextFrame::rotationHit(QPoint point) const
{
    return QLineF(point, rotationHandle()).length() <= 11 * m_scale;
}

Qt::Edges TextFrame::edges(QPoint point) const
{
    const auto at = m_transform.inverted().map(QPointF(point));
    for (const auto edges : grips)
        if (QLineF(at, grip(m_rect, edges)).length() <= 6 * m_scale) return edges;
    return {};
}

Qt::CursorShape TextFrame::resizeCursor(Qt::Edges edges) const
{
    const QLineF direction(QPointF(), grip(QRectF(-1, -1, 2, 2), edges));
    const int axis = (qRound((direction.angle() - m_angle) / 45.) % 4 + 4) % 4;
    constexpr Qt::CursorShape cursors[]{Qt::SizeHorCursor, Qt::SizeBDiagCursor,
                                       Qt::SizeVerCursor, Qt::SizeFDiagCursor};
    return cursors[axis];
}

void TextFrame::resize(Mark& out, Qt::Edges edges, QPoint delta) const
{
    // 宽高沿文本框的局部坐标轴变化。换行产生的额外高度永远不写入用户设置的最小高度。
    const QPoint local = QTransform().rotate(-m_angle).map(delta);
    if (edges & (Qt::LeftEdge | Qt::RightEdge))
        out.textBox.setWidth(qMax(m_minWidth, qRound(m_rect.width()) + (edges & Qt::LeftEdge ? -local.x() : local.x())));
    if (edges & (Qt::TopEdge | Qt::BottomEdge)) {
        const int h = qRound(m_rect.height()) + (edges & Qt::TopEdge ? -local.y() : local.y());
        const int natural = qCeil(m_document.size().height()) + 2 * m_padding;
        out.textBox.setHeight(h > natural ? h : 0);
    }
    // 固定未拖动的对边。纯横向调宽时向下换行，首行保持原位。
    const auto fixed = (edges & Qt::LeftEdge ? Qt::RightEdge : Qt::LeftEdge)
                     | (edges & Qt::TopEdge ? Qt::BottomEdge : Qt::TopEdge);
    const TextFrame next(out, m_scale);
    out.translate((m_transform.map(grip(m_rect, fixed)) - next.transform().map(grip(next.rect(), fixed))).toPoint());
}

int TextFrame::angleForDrag(QPoint origin, QPoint current, bool snap) const
{
    const auto center = m_rect.center();
    const QLineF line(center, current);
    if (line.length() < 2 * m_scale) return m_angle;
    const auto angle = m_angle + QLineF(center, origin).angle() - line.angle();
    const int rounded = snap ? 15 * qRound(angle / 15.) : qRound(angle);
    return rounded > 180 ? rounded - 360 : rounded < -180 ? rounded + 360 : rounded;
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

void TextFrame::drawGrips(QPainter& p) const
{
    p.save();
    p.setTransform(m_transform, true);
    const QColor ink(28, 31, 36);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 185), m_scale));
    p.drawRect(m_rect);
    p.drawLine(m_handleBase, m_handle);
    p.setPen(QPen(Qt::white, m_scale, Qt::DashLine));
    p.drawRect(m_rect);
    p.drawLine(m_handleBase, m_handle);
    p.setPen(QPen(ink, m_scale));
    p.setBrush(Qt::white);
    const auto r = 3 * m_scale;
    for (const auto edges : grips) {
        const auto at = grip(m_rect, edges);
        p.drawRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r));
    }
    p.translate(m_handle);
    p.scale(m_scale, m_scale);
    p.setPen(QPen(ink, 1));
    p.drawEllipse(QPointF(), 9, 9);
    p.setPen(QPen(ink, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(-4.6, -4.6, 9.2, 9.2), 5 * 16, 286 * 16);
    p.drawPolyline(QPolygonF{{1.7, -1.9}, {4.6, .2}, {6., -3.}});
    p.restore();
}

} // namespace Capture
