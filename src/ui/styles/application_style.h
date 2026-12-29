#pragma once

#include <QProxyStyle>

namespace SnapUi {

// 只定制 Qt 的公共绘制入口，保留原生控件的布局、操作和无障碍行为。
class ApplicationStyle final : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;
    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override;
    void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                     const QWidget* widget) const override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override;
};

} // namespace SnapUi
