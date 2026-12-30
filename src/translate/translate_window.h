#pragma once
#include "ui/ela_widgets.h"
#include "translation_page.h"

class TranslateWindow : public ElaWindow
{
    Q_OBJECT
public:
    explicit TranslateWindow(const QPixmap& pixmap, Settings* settings,
                             bool autoTranslate = true, NotifyManager* notifyManager = nullptr,
                             QWidget* parent = nullptr);
    bool isBusy() const { return m_page->isBusy(); }
    void refreshSettings() { m_page->refreshSettings(); }

signals:
    void closed();
    void settingsRequested(const QString& category);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    TranslationPage* m_page;
};
