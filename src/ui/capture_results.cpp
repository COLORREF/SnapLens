#include "capture_results.h"
#include "notify/notify_manager.h"
#include "ocr/language_packs.h"
#include "ocr/ocr_window.h"
#include "translate/ai_request_options.h"
#include "translate/translate_window.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <algorithm>
#include <utility>

CaptureResultWindow::CaptureResultWindow(QWidget* parent) : ElaWindow(parent)
{
    setIsNavigationBarEnable(false);
    setIsStayTop(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setIsDefaultClosed(false);
    connect(this, &ElaWindow::closeButtonClicked, this, &QWidget::close);
}

CaptureResults::CaptureResults(Settings* settings, NotifyManager* notify, QObject* parent)
    : QObject(parent), m_settings(settings), m_notify(notify)
{
}

CaptureResults::~CaptureResults()
{
    // 事件循环已退出时，仍须在配置和通知服务析构前释放顶层窗口。
    while (!m_windows.isEmpty()) delete m_windows.takeLast();
}

void CaptureResults::showOcr(const QPixmap& image)
{
    open({Tool::Ocr, image, ++m_sequence});
}

void CaptureResults::showTranslation(const QPixmap& image, bool redacted)
{
    open({Tool::Translation, image, ++m_sequence, redacted});
}

void CaptureResults::open(const Capture& capture, bool resumed)
{
    const bool ocr = capture.tool == Tool::Ocr;
    const auto mode = m_settings->ai_prefer_image ? TranslationMode::Image : TranslationMode::Ocr;
    const bool ready = ocr
        ? LanguagePacks::ready(LanguagePacks::directory(m_settings->ocr_tessdata_dir), m_settings->ai_ocr_langs)
        : AiRequestOptions::forModel(*m_settings, m_settings->ai.forMode(mode)).isConfigured();
    if (!ready) {
        m_pending.append(capture);
        if (resumed) return;
        emit settingsRequested(ocr ? "ocr" : "ai");
        if (m_notify) {
            if (ocr) m_notify->info("配置文字识别", "请安装所选语言包并保存设置，随后继续处理待识别的截图。");
            else m_notify->info("配置 AI 服务", "请配置接口地址和模型，预设服务还需要 API Key。保存后可逐张核对截图并翻译。");
        }
        return;
    }

    if (ocr) {
        showWindow(new OcrWindow(capture.image, m_settings, m_notify), capture.number);
    } else {
        // 补齐配置后只恢复草稿，避免将积压的截图自动发送给新配置的服务。
        const bool automatic = !resumed && !capture.redacted && !m_settings->ai_confirm_before_translate;
        auto* window = new TranslateWindow(capture.image, m_settings, automatic, m_notify);
        if (capture.redacted)
            window->setWindowTitle(window->windowTitle() + " · 已保留遮挡，请核对后翻译");
        connect(window, &TranslateWindow::settingsRequested, this, &CaptureResults::settingsRequested);
        showWindow(window, capture.number);
    }
}

void CaptureResults::showWindow(CaptureResultWindow* window, quint64 number)
{
    window->setWindowTitle(window->windowTitle() + QString(" #%1").arg(number));
    // 在当前屏幕错开相邻窗口，越过工作区边缘后从另一侧重新排列。
    if (auto* screen = QGuiApplication::screenAt(QCursor::pos())) {
        const QRect area = screen->availableGeometry();
        window->resize(window->size().boundedTo(area.size()));
        QPoint pos = area.center() - window->rect().center();
        for (auto it = m_windows.crbegin(); it != m_windows.crend(); ++it) {
            auto* previous = *it;
            if (!previous->isVisible() || previous->isMinimized() || previous->screen() != screen) continue;
            pos = previous->pos() + QPoint(36, 36);
            if (pos.x() + window->width() > area.right() + 1) pos.setX(area.left());
            if (pos.y() + window->height() > area.bottom() + 1) pos.setY(area.top());
            break;
        }
        window->move(qMax(area.left(), pos.x()), qMax(area.top(), pos.y()));
    }
    m_windows.append(window);
    connect(window, &QObject::destroyed, this, [this, window] { m_windows.removeOne(window); });
    window->show();
}

QList<QWidget*> CaptureResults::windows() const
{
    return {m_windows.cbegin(), m_windows.cend()};
}

bool CaptureResults::isBusy() const
{
    return std::any_of(m_windows.cbegin(), m_windows.cend(), [](auto* window) { return window->isBusy(); });
}

void CaptureResults::refreshSettings()
{
    for (auto* window : std::as_const(m_windows)) window->refreshSettings();
    const auto pending = std::exchange(m_pending, {});
    for (const auto& capture : pending) open(capture, true);
}

void CaptureResults::closeAll()
{
    m_pending.clear();
    const auto openWindows = m_windows;
    for (auto* window : openWindows) window->close();
}
