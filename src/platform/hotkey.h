#ifndef SNAPLENS_PLATFORM_HOTKEY_H
#define SNAPLENS_PLATFORM_HOTKEY_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QAbstractNativeEventFilter>
#include <QWindow>
#include <Windows.h>

#include "platform_base.h"

// 将热键绑定到 GUI 线程的隐藏窗口，原生文件对话框的消息循环也能转发 WM_HOTKEY。
class Win32HotkeyProvider : public IHotkeyProvider, public QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    explicit Win32HotkeyProvider(QObject* parent = nullptr);
    ~Win32HotkeyProvider() override;

    bool start(const QString& sequence_text) override;
    void stop() override;
    HWND registrationWindow() const { return reinterpret_cast<HWND>(m_receiver.winId()); }
    int registrationId() const { return m_id; }

private:
    bool parse_sequence(const QString& sequence_text, UINT& out_modifiers, UINT& out_vk);
    static UINT qt_modifiers_to_win32(Qt::KeyboardModifiers modifiers);
    static UINT qt_key_to_vk(Qt::Key key);

    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override;
    QWindow m_receiver;
    int m_id;
    bool m_registered = false;
};

#endif // SNAPLENS_PLATFORM_HOTKEY_H
