#pragma once

#include "settings_page.h"

class Settings;
class NotifyManager;
class OcrLangManager;
class QComboBox;
class QLineEdit;

class GeneralSettingsPage final : public SnapUi::SettingsPage
{
public:
    explicit GeneralSettingsPage(const Settings& s);
    void load(const Settings& s, bool reset = false);
    void collect(Settings& draft) const;
    void syncWindowPreferences(const Settings& s);
    void markSaved(const Settings& s);

private:
    struct Toggle {
        bool Settings::* field;
        ElaToggleSwitch* control;
    };
    QList<Toggle> m_toggles;
    QComboBox* m_themeCombo = nullptr;
    QComboBox* m_appModeCombo = nullptr;
    QComboBox* m_closeToTrayCombo = nullptr;
    bool m_appModeEdited = false;
    bool m_closeToTrayEdited = false;
};

class StorageSettingsPage final : public SnapUi::SettingsPage
{
public:
    explicit StorageSettingsPage(const Settings& s);
    void load(const Settings& s);
    void collect(Settings& draft) const;
    QString validationError() const;

private:
    QLineEdit* m_dirEdit = nullptr;
    QComboBox* m_formatCombo = nullptr;
    QLineEdit* m_configEdit = nullptr;
};

class OcrSettingsPage final : public SnapUi::SettingsPage
{
public:
    OcrSettingsPage(const Settings& s, NotifyManager* notify);
    void load(const Settings& s);
    void collect(Settings& draft) const;

private:
    OcrLangManager* m_ocrLangList = nullptr;
    QLineEdit* m_ocrTessdataEdit = nullptr;
};
