#include "surfaces.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include <QPainter>

namespace SnapUi {

void paintPanel(QPainter& painter, QRectF bounds, qreal radius,
                QColor fill, QColor border, qreal stroke)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(border, stroke));
    painter.setBrush(fill);
    const auto half = stroke / 2;
    painter.drawRoundedRect(bounds.adjusted(half, half, -half, -half), radius, radius);
    painter.restore();
}

Separator::Separator(Qt::Orientation orientation, QWidget* parent, QColor color)
    : QFrame(parent), m_color(color)
{
    setObjectName("SnapSeparator");
    if (orientation == Qt::Horizontal) setFixedHeight(Dim::FrameWidth);
    else setFixedWidth(Dim::FrameWidth);
    if (!color.isValid()) bindTheme(this, [this] { update(); });
}

void Separator::paintEvent(QPaintEvent*)
{
    QPainter(this).fillRect(rect(), m_color.isValid() ? m_color : colorBorder());
}

QFrame* separator(Qt::Orientation orientation, QWidget* parent)
{
    return new Separator(orientation, parent);
}

RailPanel::RailPanel(QWidget* parent) : QWidget(parent)
{
    setFixedWidth(Dim::RailWidth);
    bindTheme(this, [this] { update(); });
}

void RailPanel::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), colorRail());
    painter.fillRect(width() - Dim::FrameWidth, 0, Dim::FrameWidth, height(), colorBorder());
}

} // namespace SnapUi
