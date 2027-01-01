#pragma once

#include "settings_page.h"
#include "translate/ai_catalog.h"

class Settings;
class QComboBox;
class QPlainTextEdit;

class TranslationSettingsPage final : public SnapUi::SettingsPage
{
    Q_OBJECT
public:
    explicit TranslationSettingsPage(const Settings& s);
    void load(const Settings& s, const AiCatalog& catalog);
    void collect(Settings& draft) const;
    void refreshDefaultModels(const AiCatalog& catalog);
    void clearDefaultModels();

signals:
    void streamingChanged(bool enabled);

private:
    void buildDefaultModels();
    QMap<TranslationMode, AiModelRef> m_defaultModels;
    QMap<TranslationMode, QComboBox*> m_modeDefaults;
    QComboBox* m_aiTargetLangCombo = nullptr;
    ElaToggleSwitch* m_aiPreferImage = nullptr;
    ElaToggleSwitch* m_aiConfirmBefore = nullptr;
    ElaToggleSwitch* m_aiStreamThinking = nullptr;
    QPlainTextEdit* m_aiPromptEdit = nullptr;
    QPlainTextEdit* m_textPromptEdit = nullptr;
};
