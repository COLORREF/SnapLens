#pragma once

#include "settings.h"
#include "ui/snapkit.h"
#include <functional>

class QStackedWidget;
class NotifyManager;
class AiProviderPage;
class CaptureSettingsPage;
class ColorSettingsPage;
class GeneralSettingsPage;
class MagnifierSettingsPage;
class OcrSettingsPage;
class StorageSettingsPage;
class TranslationSettingsPage;

// 负责设置导航、跨页联动和一次性保存。每页独立管理自己的控件和字段。
class SettingsView : public QWidget {
    Q_OBJECT
public:
    explicit SettingsView(Settings* settings, NotifyManager* notifyManager,
                          QWidget* parent = nullptr);

    /// 供快照/自动化切页。
    void selectPage(int index);
    void selectCategory(const QString& id);
    int  pageCount() const;
    const SettingsChanges& lastChanges() const { return m_lastChanges; }

signals:
    /// 配置已通过校验并成功落盘（宿主窗口据此重新应用热键/日志级别/启动模式等）。
    void settingsSaved();

protected:
    void showEvent(QShowEvent* event) override;

private slots:
    void onSave();
    void onRevert();
    void onResetAll();

private:
    // ---- 装配 ----
    void buildUi();
    QWidget* buildBody();
    void appendPageReset(SnapUi::SettingsPage* page, const QString& scope,
                         std::function<void(const Settings&)> reset);
    bool confirmReset(const QString& scope);
    bool saveToSettings();
    bool persist(Settings& draft);
    void loadFromSettings();

    Settings* m_settings;
    SettingsChanges m_lastChanges;
    NotifyManager* m_notifyManager;

    /// @brief 使用与主窗口相同的 Ela 导航；页面键对应右侧堆叠页索引。
    ElaNavigationBar* m_nav = nullptr;
    QStringList m_navPages;
    QStringList m_navGroups;
    ElaLineEdit* m_navSearch = nullptr;
    QMap<QString, int> m_categories;
    QStackedWidget* m_stack = nullptr;

    GeneralSettingsPage* m_general = nullptr;
    StorageSettingsPage* m_storage = nullptr;
    AiProviderPage* m_aiProviders = nullptr;
    OcrSettingsPage* m_ocr = nullptr;
    CaptureSettingsPage* m_capture = nullptr;
    MagnifierSettingsPage* m_magnifier = nullptr;
    ColorSettingsPage* m_colors = nullptr;
    TranslationSettingsPage* m_translation = nullptr;
};
