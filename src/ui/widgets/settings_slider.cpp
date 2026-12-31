#include "settings_slider.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include <QProxyStyle>
#include <QStyleOptionSlider>
#include <QPainter>
#include <QWheelEvent>

namespace SnapUi {

// 轨道、手柄绘制和 QSlider 的命中测试必须使用同一套逻辑坐标。
class SettingsSliderStyle final : public QProxyStyle
{
public:
    explicit SettingsSliderStyle(SettingsSlider::Appearance appearance)
        : m_overlay(appearance == SettingsSlider::Appearance::CaptureOverlay) {}

    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex* opt,
                         SubControl part, const QWidget* widget) const override
    {
        const auto* slider = qstyleoption_cast<const QStyleOptionSlider*>(opt);
        if (cc != CC_Slider || !slider)
            return QProxyStyle::subControlRect(cc, opt, part, widget);
        const QRect r = slider->rect;
        const int mid = r.y() + r.height() / 2;
        if (part == SC_SliderGroove) return {r.x(), mid - Dim::SliderTrack / 2, r.width(), Dim::SliderTrack};
        if (part == SC_SliderHandle) {
            // QSlider 用整数 QRect::center() 计算按下时的偏移，奇数宽度提供唯一中心点。
            constexpr int size = Dim::SliderHandle;
            int offset = sliderPositionFromValue(slider->minimum, slider->maximum,
                                                slider->sliderPosition, r.width() - size, slider->upsideDown);
            return {r.x() + offset, mid - size / 2, size, size};
        }
        return QProxyStyle::subControlRect(cc, opt, part, widget);
    }

    int styleHint(StyleHint hint, const QStyleOption* opt, const QWidget* widget,
                  QStyleHintReturn* data) const override
    {
        return hint == SH_Slider_AbsoluteSetButtons ? int(Qt::LeftButton)
            : QProxyStyle::styleHint(hint, opt, widget, data);
    }

    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex* opt,
                            QPainter* painter, const QWidget* widget) const override
    {
        if (cc != CC_Slider) return QProxyStyle::drawComplexControl(cc, opt, painter, widget);
        const auto* slider = static_cast<const QStyleOptionSlider*>(opt);
        const QRectF handle = subControlRect(cc, opt, SC_SliderHandle, widget);
        const auto center = handle.center();
        QRectF rail = subControlRect(cc, opt, SC_SliderGroove, widget);
        rail.adjust(handle.width() / 2, 0, -handle.width() / 2, 0);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (!(opt->state & State_Enabled)) painter->setOpacity(0.55);
        painter->setPen(Qt::NoPen);
        const QColor accent = m_overlay ? QColor(131, 211, 252) : colorPrimary();
        const QColor border = m_overlay ? QColor(99, 99, 102) : colorBorder();
        painter->setBrush(m_overlay ? QColor(135, 135, 138) : colorIndicator());
        painter->drawRoundedRect(rail, 2, 2);
        if (slider->upsideDown) rail.setLeft(center.x());
        else rail.setRight(center.x());
        painter->setBrush(accent);
        painter->drawRoundedRect(rail, 2, 2);
        painter->setPen(opt->state & State_HasFocus ? accent : border);
        painter->setBrush(m_overlay ? QColor(67, 67, 70) : colorSolid());
        painter->drawEllipse(center, 9, 9);
        painter->setPen(Qt::NoPen);
        painter->setBrush(accent);
        const int radius = opt->state & State_Sunken ? 4 : opt->state & State_MouseOver ? 6 : 5;
        painter->drawEllipse(center, radius, radius);
        painter->restore();
    }
private:
    const bool m_overlay;
};


SettingsSlider::SettingsSlider(QWidget* parent, Appearance appearance) : QSlider(Qt::Horizontal, parent)
{
    auto* style = new SettingsSliderStyle(appearance);
    style->setParent(this);
    setStyle(style);
    setMinimumWidth(108);
    setFixedHeight(Dim::SliderHeight);
    bindTheme(this, [this] { update(); });
}

void SettingsSlider::wheelEvent(QWheelEvent* event)
{
    // 每格只走一个刻度，不受系统滚动行数影响。高精度滚轮可能分多次送达一格。
    const auto angle = event->angleDelta();
    const int delta = angle.y() ? angle.y() : angle.x();
    if (event->phase() == Qt::ScrollBegin || (delta && (delta < 0) != (m_wheelRemainder < 0)))
        m_wheelRemainder = 0;
    m_wheelRemainder += delta;
    const int steps = m_wheelRemainder / QWheelEvent::DefaultDeltasPerStep;
    m_wheelRemainder %= QWheelEvent::DefaultDeltasPerStep;
    if (event->phase() == Qt::ScrollEnd) m_wheelRemainder = 0;
    if (steps) setValue(value() + (invertedControls() ? -steps : steps));
    event->accept();
}

void SettingsSlider::hideEvent(QHideEvent* event)
{
    // 标注工具复用同一个滑杆，切换工具时不继承上一轮的零头。
    m_wheelRemainder = 0;
    QSlider::hideEvent(event);
}

} // namespace SnapUi
