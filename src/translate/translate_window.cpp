#include "translate_window.h"
#include <QCloseEvent>

TranslateWindow::TranslateWindow(const QPixmap& pixmap, Settings* settings,
                                 bool autoTranslate, NotifyManager* notifyManager,
                                 QWidget* parent)
    : ElaWindow(parent)
{
    setWindowTitle("SnapLens · AI 翻译");
    resize(1100, 720);
    setMinimumSize(900, 560);
    setIsNavigationBarEnable(false);
    setIsStayTop(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setIsDefaultClosed(false);
    connect(this, &ElaWindow::closeButtonClicked, this, [this] { close(); });

    m_page = new TranslationPage(settings, notifyManager, nullptr, this);
    addCentralWidget(m_page);
    setCurrentStackIndex(1);
    connect(m_page, &TranslationPage::settingsRequested, this, &TranslateWindow::settingsRequested);
    m_page->setCapture(pixmap, autoTranslate);
}

void TranslateWindow::closeEvent(QCloseEvent* event)
{
    m_page->prepareForQuit();
    emit closed();
    ElaWindow::closeEvent(event);
}
