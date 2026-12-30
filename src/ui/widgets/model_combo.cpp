#include "model_combo.h"
#include "translate/ai_catalog.h"
#include <QComboBox>
#include <QStyledItemDelegate>

namespace {
class ModelIdDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        const auto alias = index.data(Qt::UserRole).toString();
        if (!alias.isEmpty()) option->text = alias + "  ·  " + option->text;
    }
};
}

void SnapUi::setupModelIdCombo(QComboBox* combo)
{
    combo->setEditable(true);
    combo->setInsertPolicy(QComboBox::NoInsert);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setItemDelegate(new ModelIdDelegate(combo));
}

void SnapUi::addModelIds(QComboBox* combo, const AiProvider& provider, bool includeHidden)
{
    for (const auto& id : provider.models(includeHidden)) {
        combo->addItem(id);
        updateModelLabel(combo, combo->count() - 1, provider);
    }
}

void SnapUi::updateModelLabel(QComboBox* combo, int index, const AiProvider& provider)
{
    if (index < 0) return;
    const auto id = combo->itemText(index);
    combo->setItemData(index, provider.modelAliases.value(id).toString());
    combo->setItemData(index, provider.modelToolTip(id), Qt::ToolTipRole);
}
