#pragma once

#include "wheel_steps.h"
#include <QSlider>

namespace SnapUi {

class SettingsSlider final : public QSlider
{
public:
    enum class Appearance { Theme, CaptureOverlay };
    explicit SettingsSlider(QWidget* parent = nullptr, Appearance appearance = Appearance::Theme);

protected:
    void wheelEvent(QWheelEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    WheelSteps m_wheel;
};

} // namespace SnapUi
