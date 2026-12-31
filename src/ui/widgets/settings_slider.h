#pragma once

#include <QSlider>

namespace SnapUi {

class SettingsSlider final : public QSlider
{
public:
    enum class Appearance { Theme, CaptureOverlay };
    explicit SettingsSlider(QWidget* parent = nullptr, Appearance appearance = Appearance::Theme);
};

} // namespace SnapUi
