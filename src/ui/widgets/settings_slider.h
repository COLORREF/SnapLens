#pragma once

#include <QSlider>

namespace SnapUi {

class SettingsSlider final : public QSlider
{
public:
    explicit SettingsSlider(QWidget* parent = nullptr);
};

} // namespace SnapUi
