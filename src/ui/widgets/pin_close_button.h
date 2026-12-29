#pragma once

#include <QToolButton>

namespace SnapUi {

class PinCloseButton final : public QToolButton
{
public:
    explicit PinCloseButton(QWidget* parent);
protected:
    void paintEvent(QPaintEvent*) override;
};

} // namespace SnapUi
