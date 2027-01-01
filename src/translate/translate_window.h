#pragma once
#include "ui/capture_results.h"
#include "translation_page.h"

class TranslateWindow : public CaptureResultWindow
{
    Q_OBJECT
public:
    explicit TranslateWindow(const QPixmap& pixmap, Settings* settings,
                             bool autoTranslate = true, NotifyManager* notifyManager = nullptr,
                             QWidget* parent = nullptr);
    bool isBusy() const override { return m_page->isBusy(); }
    void refreshSettings(const SettingsChanges& changes = {}) override { m_page->onSettingsSaved(changes); }

signals:
    void settingsRequested(const QString& category);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    TranslationPage* m_page;
};
