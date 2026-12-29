#pragma once

#include "ElaColorDialog.h"
#include "ElaColorPicker.h"

namespace SnapUi {

// 保留 Ela 的调色板和输入框，仅校正色盘鼠标坐标到 HSV 的映射。
class ColorDialog final : public ElaColorDialog
{
public:
    explicit ColorDialog(QWidget* parent);
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    ElaColorPicker* m_plane;
    bool m_rightEdge = false;
};

} // namespace SnapUi
