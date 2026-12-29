#include "pin_close_button.h"
#include "surfaces.h"
#include "ui/theme/metrics.h"
#include "ui/theme/theme.h"
#include <QPainter>

namespace SnapUi {

PinCloseButton::PinCloseButton(QWidget* parent) : QToolButton(parent)
{
    setAccessibleName("关闭钉图");
    setCursor(Qt::ArrowCursor);
    setAttribute(Qt::WA_Hover);
    setFixedSize(Dim::PinCloseSize, Dim::PinCloseSize);
}

void PinCloseButton::paintEvent(QPaintEvent*)
{
    const bool active = underMouse() || hasFocus();
    const auto fill = isDown() ? OverlayColor::pinPressed : active ? OverlayColor::pinHover : OverlayColor::pinClose;
    QPainter painter(this);
    paintPanel(painter, rect(), Dim::CardRadius, fill, QColor(255, 255, 255, active ? 70 : 40));
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap));
    const QPointF center = QRectF(rect()).center();
    for (const QPointF arm : {QPointF(4, 4), QPointF(4, -4)})
        painter.drawLine(center - arm, center + arm);
}

} // namespace SnapUi
