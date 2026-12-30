#pragma once

class QComboBox;
struct AiProvider;

namespace SnapUi {
// 可手输 ID 的下拉框仅在候选列表展示别名，编辑框和 currentText() 始终保留原始 ID。
void setupModelIdCombo(QComboBox* combo);
void addModelIds(QComboBox* combo, const AiProvider& provider, bool includeHidden = false);
void updateModelLabel(QComboBox* combo, int index, const AiProvider& provider);
}
