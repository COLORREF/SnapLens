#ifndef SNAPLENS_CAPTURE_SNIP_SESSION_H
#define SNAPLENS_CAPTURE_SNIP_SESSION_H

#include "capture_destination.h"
#include "screen_capture.h"

#include <QObject>
#include <QRect>
#include <QPixmap>
#include <QVector>
#include <memory>

class SnipOverlay;
class IHotkeyProvider;
class IClipCursorProvider;
class ICursorProvider;
class IWindowProvider;
class Settings;

/** @brief 一次截图会话，管理多屏覆盖层、Esc 拦截和光标约束。
 * @details 会话只能启动一次；finished 后调用方应通过 deleteLater 释放对象。
 */
class SnipSession : public QObject
{
    Q_OBJECT

public:
    explicit SnipSession(const Settings* settings, QObject* parent = nullptr);
    ~SnipSession() override;

    /// 抓屏前按偏好临时隐藏工具窗口，结束会话时自动恢复。
    void prepareWindows(QWidget* toolbox, const QList<QWidget*>& results = {});
    /** @brief 抓取桌面并显示覆盖层；失败时结束会话并返回 false。 */
    bool start(Capture::Destination destination = Capture::Destination::Standard,
               const CaptureArea& previous = {}, bool repeat = false);
    /** @brief 幂等释放覆盖层和系统输入约束，并发送 finished。 */
    void close();

signals:
    void finished();
    void outputRequested(const QPixmap& image, Capture::Actions actions);
    void pinRequested(const QPixmap& image);
    void imagePicked(const QPixmap& image);
    void translateRequested(const QPixmap& image, bool redacted);
    void regionConfirmed(const CaptureArea& area);
    void ocrRequested(const QPixmap& image);

private slots:
    void onSelectionStarted(SnipOverlay *overlay);
    void onRegionSelected(SnipOverlay *overlay, QRect rect);
    void onAction(Capture::Actions actions);

private:
    const Settings *m_settings = nullptr;

    std::unique_ptr<CapturedDesktop> m_desktop;
    QVector<SnipOverlay *>   m_overlays;
    SnipOverlay             *m_activeOverlay = nullptr;
    bool                     m_closed = false;

    IHotkeyProvider         *m_cancelProvider = nullptr;
    IClipCursorProvider     *m_clipProvider = nullptr;
    ICursorProvider         *m_cursorProvider = nullptr;
    IWindowProvider         *m_windowProvider = nullptr;
};

#endif // SNAPLENS_CAPTURE_SNIP_SESSION_H
