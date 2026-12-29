#include "hotkey.h"

#include <QKeySequence>
#include <QCoreApplication>

Win32HotkeyProvider::Win32HotkeyProvider(QObject* parent)
    : IHotkeyProvider(parent)
{
    static int nextId = 0x5300;
    m_id = nextId++;
}

Win32HotkeyProvider::~Win32HotkeyProvider()
{
    stop();
}

bool Win32HotkeyProvider::start(const QString& sequence_text)
{
    stop();
    UINT modifiers, vk;
    if (!parse_sequence(sequence_text, modifiers, vk)) return false;
    m_registered = RegisterHotKey(registrationWindow(), m_id, modifiers, vk);
    if (m_registered) QCoreApplication::instance()->installNativeEventFilter(this);
    return m_registered;
}

void Win32HotkeyProvider::stop()
{
    if (!m_registered) return;
    QCoreApplication::instance()->removeNativeEventFilter(this);
    UnregisterHotKey(registrationWindow(), m_id);
    m_registered = false;
}

bool Win32HotkeyProvider::nativeEventFilter(const QByteArray&, void* message, qintptr*)
{
    const auto* msg = static_cast<MSG*>(message);
    if (msg->message != WM_HOTKEY || msg->hwnd != registrationWindow() || msg->wParam != WPARAM(m_id)) return false;
    emit triggered();
    return true;
}

// ---------------------------------------------------------------------------
// 解析 QKeySequence 文本
// ---------------------------------------------------------------------------

bool Win32HotkeyProvider::parse_sequence(const QString& sequence_text,
                                     UINT& out_modifiers, UINT& out_vk)
{
    QKeySequence ks(sequence_text);
    if (ks.count() != 1) {
        return false;
    }

    QKeyCombination combo = ks[0];
    Qt::KeyboardModifiers mods = combo.keyboardModifiers();
    Qt::Key key = combo.key();

    out_modifiers = qt_modifiers_to_win32(mods) | MOD_NOREPEAT;
    out_vk = qt_key_to_vk(key);

    return out_vk != 0;
}

UINT Win32HotkeyProvider::qt_modifiers_to_win32(Qt::KeyboardModifiers modifiers)
{
    UINT result = 0;
    if (modifiers & Qt::AltModifier)     result |= MOD_ALT;
    if (modifiers & Qt::ControlModifier) result |= MOD_CONTROL;
    if (modifiers & Qt::ShiftModifier)   result |= MOD_SHIFT;
    if (modifiers & Qt::MetaModifier)    result |= MOD_WIN;
    return result;
}

UINT Win32HotkeyProvider::qt_key_to_vk(Qt::Key key)
{
    // A-Z 直接映射
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return static_cast<UINT>(key);
    }

    // 0-9 直接映射
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return static_cast<UINT>(key);
    }

    // F1-F24
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        int offset = static_cast<int>(key) - static_cast<int>(Qt::Key_F1);
        return 0x70 + static_cast<UINT>(offset);
    }

    // 特殊键映射表
    static const std::pair<Qt::Key, UINT> kSpecialKeys[] = {
        {Qt::Key_Space,     0x20},  // VK_SPACE
        {Qt::Key_Backspace, 0x08},  // VK_BACK
        {Qt::Key_Tab,       0x09},  // VK_TAB
        {Qt::Key_Return,    0x0D},  // VK_RETURN（主键盘回车）
        {Qt::Key_Enter,     0x0D},  // VK_RETURN（小键盘回车，对齐 Python _SPECIAL_KEYS）
        {Qt::Key_Escape,    0x1B},  // VK_ESCAPE
        {Qt::Key_Print,     0x2C},  // VK_SNAPSHOT
        {Qt::Key_Insert,    0x2D},  // VK_INSERT
        {Qt::Key_Delete,    0x2E},  // VK_DELETE
        {Qt::Key_Home,      0x24},  // VK_HOME
        {Qt::Key_End,       0x23},  // VK_END
        {Qt::Key_PageUp,    0x21},  // VK_PRIOR
        {Qt::Key_PageDown,  0x22},  // VK_NEXT
        {Qt::Key_Left,      0x25},  // VK_LEFT
        {Qt::Key_Up,        0x26},  // VK_UP
        {Qt::Key_Right,     0x27},  // VK_RIGHT
        {Qt::Key_Down,      0x28},  // VK_DOWN
    };

    for (const auto& [qt_key, vk] : kSpecialKeys) {
        if (qt_key == key) {
            return vk;
        }
    }

    return 0;
}
