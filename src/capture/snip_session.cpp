#include "snip_session.h"
#include "screen_capture.h"
#include "overlay.h"
#include <QApplication>
#include <QClipboard>
#include <QWidget>
#include "settings.h"
#include <windows.h>
#include <dwmapi.h>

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

bool SnipSession::start(bool pickImage, QWidget* toolbox)
{
    if (m_closed || m_desktop) return false;
    if (toolbox && m_settings->hide_main_on_capture && toolbox->isVisible() && !toolbox->isMinimized()) {
        // 隐藏动画可能跨越多帧。仅本次隐藏禁用过渡，等待合成完成后再读屏。
        const HWND hwnd = reinterpret_cast<HWND>(toolbox->winId());
        BOOL disabled = TRUE;
        DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled, sizeof(disabled));
        toolbox->hide();
        DwmFlush();
        disabled = FALSE;
        DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled, sizeof(disabled));
        connect(this, &SnipSession::finished, toolbox, &QWidget::show);
    }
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
    for (const auto &shot : m_desktop->shots) {
        auto *overlay = new SnipOverlay(shot, windows, m_cursorProvider, m_settings, modal);
        overlay->setPickImage(pickImage);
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

    for (auto *overlay : m_overlays)
        overlay->show();

    // 覆盖层失焦时也能取消。若 Esc 已被占用，仍由覆盖层处理按键。
    m_cancelProvider = createHotkeyProvider(this);
    connect(m_cancelProvider, &IHotkeyProvider::triggered, this, &SnipSession::close, Qt::QueuedConnection);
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
    active->raise();
    active->activateWindow();
    active->setFocus();
    active->grabKeyboard();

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

void SnipSession::onRegionSelected(SnipOverlay *overlay, QRect rect)
{
    for (auto *other : m_overlays) {
        if (other != overlay) {
            other->clearSelection();
            other->hide();
        }
    }
    m_clipProvider->release();
    m_activeOverlay = overlay;
    m_activeRect = rect;
}

void SnipSession::onAction(const QString &action)
{
    if (action == QStringLiteral("cancel") || !m_activeOverlay) {
        close();
        return;
    }

    // 先裁剪，再关闭覆盖层，最后执行动作
    QPixmap pixmap = m_desktop->crop(m_activeOverlay->m_shot, m_activeRect);
    close();

    if (pixmap.isNull()) return;
    if (action == "save") emit saveRequested(pixmap);
    else if (action == "pin") emit pinRequested(pixmap);
    else if (action == "pick") emit imagePicked(pixmap);
    else if (action == "copy") emit copyRequested(pixmap);
    else if (action == "translate") emit translateRequested(pixmap);
    else if (action == "ocr") emit ocrRequested(pixmap);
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
