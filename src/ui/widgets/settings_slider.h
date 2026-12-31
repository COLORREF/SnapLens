#pragma once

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
    int m_wheelRemainder = 0;
};

} // namespace SnapUi
