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
#include <Windows.h>

#include "platform_base.h"

// 在 Qt GUI 线程处理 WM_HOTKEY，不需要轮询线程或隐藏窗口。
class Win32HotkeyProvider : public IHotkeyProvider, public QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    explicit Win32HotkeyProvider(QObject* parent = nullptr);
    ~Win32HotkeyProvider() override;

    bool start(const QString& sequence_text) override;
    void stop() override;
    int registrationId() const { return m_id; }

private:
    bool parse_sequence(const QString& sequence_text, UINT& out_modifiers, UINT& out_vk);
    static UINT qt_modifiers_to_win32(Qt::KeyboardModifiers modifiers);
    static UINT qt_key_to_vk(Qt::Key key);

    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override;
    int m_id;
    bool m_registered = false;
};

#endif // SNAPLENS_PLATFORM_HOTKEY_H
