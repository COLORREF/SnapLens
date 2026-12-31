#include "snip_session.h"
#include "screen_capture.h"
#include "overlay.h"
#include <QApplication>
#include <QClipboard>
#include <QWidget>
#include "settings.h"
#include <windows.h>
#include <dwmapi.h>
#include <utility>

#include "platform/platform_base.h"
#include "platform/platform_factory.h"
#include "log/log_manager.h"

SnipSession::SnipSession(const Settings *settings, QObject *parent)
    : QObject(parent), m_settings(settings)
{
}

SnipSession::~SnipSession()
{
    close();
}

// ============================================================================
// start
// ============================================================================

void SnipSession::prepareWindows(QWidget* toolbox, const QList<QWidget*>& results)
{
    if (m_closed || m_desktop || !m_settings->hide_main_on_capture) return;
    // 仅恢复本次隐藏的窗口，最小化的结果和钉图保持原状。所有窗口只等待一次桌面合成。
    QList<HWND> hidden;
    auto* active = QApplication::activeWindow();
    auto hide = [&](QWidget* window) {
        if (!window || !window->isVisible() || window->isMinimized()) return;
        if (QGuiApplication::platformName() == "windows") {
            const HWND hwnd = reinterpret_cast<HWND>(window->winId());
            BOOL disabled = TRUE;
            DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled, sizeof(disabled));
            hidden.append(hwnd);
        }
        const bool keepInactive = window != toolbox && window != active;
        window->hide();
        connect(this, &SnipSession::finished, window, [window, keepInactive] {
            const bool previous = window->testAttribute(Qt::WA_ShowWithoutActivating);
            if (keepInactive) window->setAttribute(Qt::WA_ShowWithoutActivating);
            window->show();
            if (keepInactive) window->setAttribute(Qt::WA_ShowWithoutActivating, previous);
        });
    };
    hide(toolbox);
    for (auto* result : results) hide(result);
    if (!hidden.isEmpty()) DwmFlush();
    BOOL disabled = FALSE;
    for (const auto hwnd : std::as_const(hidden))
        DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled, sizeof(disabled));
}

bool SnipSession::start(Capture::Destination destination, const CaptureArea& previous, bool repeat)
{
    if (m_closed || m_desktop) return false;
    m_desktop = std::make_unique<CapturedDesktop>();
    if (m_desktop->shots.isEmpty()) {
        close();
        return false;
    }

    // 在创建截图遮罩前枚举，保留 SnapLens 自身可见的窗口，遮罩不会参与命中。
    m_windowProvider = createWindowProvider(this);
    m_windowProvider->enumWindows();
    const QVector<WindowInfo> &windows = m_windowProvider->items();

    // 先保留菜单画面和窗口边界，再释放 Qt 弹出菜单对鼠标和键盘的独占。
    while (auto* popup = QApplication::activePopupWidget()) popup->hide();

    // 光标坐标（供 overlay 放大镜/坐标标签使用）
    m_cursorProvider = createCursorProvider(this);

    // 应用模态弹窗会阻止无关窗口的输入。各屏的 Qt::Tool 覆盖层共用当前弹窗作为所有者。
    auto* modal = QApplication::activeModalWidget();
    if (modal) connect(modal, &QObject::destroyed, this, &SnipSession::close);
    const auto plan = Capture::Plan::fromSettings(destination, *m_settings);
    SnipOverlay* last = nullptr;
    for (const auto &shot : m_desktop->shots) {
        auto *overlay = new SnipOverlay(shot, windows, m_cursorProvider, m_settings, modal);
        if (previous.matches(shot)) last = overlay;
        overlay->setPlan(plan);
        connect(overlay, &SnipOverlay::selectionStarted,
                this, &SnipSession::onSelectionStarted);
        connect(overlay, &SnipOverlay::regionSelected,
                this, &SnipSession::onRegionSelected);
        connect(overlay, &SnipOverlay::cancelled,
                this, &SnipSession::close);
        connect(overlay, &SnipOverlay::actionChosen,
                this, &SnipSession::onAction);
        connect(overlay, &SnipOverlay::copyColorRequested, this, [](const QString& text) {
            QApplication::clipboard()->setText(text);
        });
        m_overlays.append(overlay);
        connect(overlay, &SnipOverlay::cursorNudged, this, [this] {
            for (auto* item : m_overlays) item->syncCursorPosition();
        });
    }

    const auto restore = [this, last, pixels = previous.pixels] {
        if (m_closed || !last || m_activeOverlay) return;
        last->raise();
        last->activateWindow();
        last->setFocus();
        last->grabKeyboard();
        last->restoreSelection(pixels);
    };
    for (auto *overlay : m_overlays) {
        overlay->setCanRepeat(last != nullptr);
        connect(overlay, &SnipOverlay::repeatRequested, this, restore);
        overlay->show();
    }

    // 覆盖层失焦时也能取消。若 Esc 已被占用，仍由覆盖层处理按键。
    m_cancelProvider = createHotkeyProvider(this);
    connect(m_cancelProvider, &IHotkeyProvider::triggered, this, [this] {
        if (!m_activeOverlay || !m_activeOverlay->escapeEdit()) close();
    }, Qt::QueuedConnection);
    m_cancelProvider->start("Esc");

    // 光标限制
    m_clipProvider = createClipCursorProvider(this);

    auto* active = m_overlays.first();
    int x, y;
    m_cursorProvider->getPos(x, y);
    for (auto* item : m_overlays) {
        item->syncCursorPosition();
        if (QRect(item->m_shot.geometry.topLeft(), item->m_shot.pixmap.size()).contains(x, y))
            active = item;
    }
    if (repeat && last) {
        restore();
    } else {
        active->raise();
        active->activateWindow();
        active->setFocus();
        active->grabKeyboard();
    }

    SNAP_LOG_DEBUG(QStringLiteral("SnipSession started with %1 overlay(s)").arg(m_overlays.size()));
    return true;
}

// ============================================================================
// 覆盖层信号
// ============================================================================

void SnipSession::onSelectionStarted(SnipOverlay *overlay)
{
    overlay->grabKeyboard();
    const auto origin = overlay->m_shot.geometry.topLeft();
    const auto size = overlay->m_shot.pixmap.size();
    m_clipProvider->clipToScreen(origin.x(), origin.y(),
                                 origin.x() + size.width(), origin.y() + size.height());
    for (auto *other : m_overlays) {
        if (other != overlay)
            other->clearSelection();
    }
}

void SnipSession::onRegionSelected(SnipOverlay *overlay, QRect)
{
    for (auto *other : m_overlays) {
        if (other != overlay) {
            other->clearSelection();
            other->hide();
        }
    }
    m_clipProvider->release();
    m_activeOverlay = overlay;
}

void SnipSession::onAction(Capture::Actions actions)
{
    using Capture::Action;
    if (m_closed) return;
    if (!actions || !m_activeOverlay) {
        close();
        return;
    }

    // 一次确认可以同时送入功能页和导出。两份图都已在像素上应用遮挡。
    const auto images = m_activeOverlay->images(actions);
    const auto& shot = m_activeOverlay->m_shot;
    if (!images.recognition.isNull() || !images.output.isNull())
        emit regionConfirmed({shot.screen, shot.pixmap.size(), shot.dpr(), m_activeOverlay->selectionPixels()});
    close();

    if (!images.recognition.isNull()) {
        if (actions.testFlag(Action::Pick)) emit imagePicked(images.recognition);
        if (actions == Action::Translate) emit translateRequested(images.recognition, images.redacted);
        if (actions == Action::Ocr) emit ocrRequested(images.recognition);
    }
    if (!images.output.isNull()) {
        if (actions == Action::Pin) emit pinRequested(images.output);
        else emit outputRequested(images.output, actions);
    }
}

// ============================================================================
// close
// ============================================================================

void SnipSession::close()
{
    if (m_closed)
        return;
    m_closed = true;

    // 先卸载 Esc 拦截
    if (m_cancelProvider) {
        m_cancelProvider->stop();
        m_cancelProvider = nullptr;
    }

    // 释放光标限制
    if (m_clipProvider) {
        m_clipProvider->release();
        m_clipProvider = nullptr;
    }

    for (auto *overlay : m_overlays) {
        overlay->releaseKeyboard();
        overlay->close();
    }
    m_overlays.clear();

    m_activeOverlay = nullptr;
    m_desktop.reset();

    emit finished();
}
