#pragma once

#include <QKeySequenceEdit>

namespace SnapUi {

class ShortcutEdit final : public QKeySequenceEdit
{
public:
    explicit ShortcutEdit(const QString& sequence, QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent*) override;
};

} // namespace SnapUi
