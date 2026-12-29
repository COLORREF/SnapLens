#include "application_style.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include "ui/widgets/surfaces.h"
#include <QStyleOption>
#include <QPainter>

namespace SnapUi {

int ApplicationStyle::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const
{
    if (metric == PM_SplitterWidth) return Dim::SplitterWidth;
    if (metric == PM_ToolTipLabelFrameWidth) return Dim::TooltipMargin;
    return QProxyStyle::pixelMetric(metric, option, widget);
}

void ApplicationStyle::drawControl(ControlElement element, const QStyleOption* option,
                                   QPainter* painter, const QWidget* widget) const
{
    if (element == CE_Splitter) {
        if (option->state & (State_MouseOver | State_Sunken)) {
            auto ink = colorPrimary();
            ink.setAlphaF(option->state & State_Sunken ? 0.36f : 0.18f);
            painter->fillRect(option->rect, ink);
        }
        return;
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

void ApplicationStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option,
                                     QPainter* painter, const QWidget* widget) const
{
    if (element == PE_PanelTipLabel) {
        paintPanel(*painter, option->rect, Dim::InputRadius, colorSurface(), colorBorder());
        return;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

} // namespace SnapUi
