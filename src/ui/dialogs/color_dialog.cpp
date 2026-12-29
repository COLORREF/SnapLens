#include "color_dialog.h"
#include <QMouseEvent>

namespace SnapUi {

ColorDialog::ColorDialog(QWidget* parent)
    : ElaColorDialog(parent), m_plane(findChild<ElaColorPicker*>())
{
    m_plane->installEventFilter(this);
    // 数值框用 0° 表示红色，调节亮度时保留用户选择的色环端点。
    connect(this, &ElaColorDialog::pCurrentColorChanged, this, [this] {
        const auto& color = getCurrentColor();
        if (m_rightEdge && color.hueF() == 0.f)
            m_plane->setSelectedColor(QColor::fromHsvF(1.f, color.saturationF(), color.valueF()));
    });
}

bool ColorDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_plane || (event->type() != QEvent::MouseButtonPress
        && event->type() != QEvent::MouseMove && event->type() != QEvent::MouseButtonRelease
        && event->type() != QEvent::MouseButtonDblClick))
        return ElaColorDialog::eventFilter(watched, event);

    // Ela 的色盘有 3 像素边距。按首尾可见像素映射完整色环，拖到边框外仍取端点。
    const auto bounds = m_plane->rect().adjusted(3, 3, -3, -3);
    const auto point = static_cast<QMouseEvent*>(event)->pos();
    const float hue = qBound(0.f, float(point.x() - bounds.left()) / (bounds.width() - 1), 1.f);
    const float saturation = qBound(0.f, float(bounds.bottom() - point.y()) / (bounds.height() - 1), 1.f);
    m_rightEdge = hue == 1.f;
    setCurrentColor(QColor::fromHsvF(m_rightEdge ? 0.f : hue, saturation, getCurrentColor().valueF()));
    return true;
}

} // namespace SnapUi
