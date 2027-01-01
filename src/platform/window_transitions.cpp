#include "platform_base.h"

#ifdef _WIN32
#include <QWindow>
#include <utility>
#include <windows.h>
#include <dwmapi.h>

namespace {
void setTransitionsDisabled(WId window, BOOL disabled)
{
    DwmSetWindowAttribute(reinterpret_cast<HWND>(window), DWMWA_TRANSITIONS_FORCEDISABLED,
                          &disabled, sizeof(disabled));
}
} // namespace
#endif

void WindowTransitionGuard::disableFor(QWindow* window)
{
#ifdef _WIN32
    // 离屏测试也会创建 Qt 窗口，只有 Windows 平台插件提供真实的 HWND。
    if (!window || QGuiApplication::platformName() != QStringLiteral("windows")) return;
    const auto id = window->winId();
    m_windows.append(id);
    setTransitionsDisabled(id, TRUE);
#else
    Q_UNUSED(window)
#endif
}

WindowTransitionGuard::~WindowTransitionGuard()
{
#ifdef _WIN32
    if (m_windows.isEmpty()) return;
    DwmFlush();
    for (const auto id : std::as_const(m_windows)) setTransitionsDisabled(id, FALSE);
#endif
}
