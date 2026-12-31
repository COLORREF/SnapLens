#ifndef SNAPLENS_APPLICATION_H
#define SNAPLENS_APPLICATION_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QApplication>
#include "capture/capture_destination.h"
#include "capture/screen_capture.h"
#include <QObject>
#include <QList>
#include <QPixmap>
#include <QString>

class Settings;
class NotifyManager;
class TrayIcon;
class CaptureOptions;
class CaptureResults;
class IHotkeyProvider;
class MainWindow;
class SnipSession;
class ImageInput;
class PinWindow;

/** @brief 应用编排器，负责工具入口、功能前置检查、截图动作及退出流程。
 * @details 所有成员操作在 GUI 线程进行，识别和翻译任务使用自己的配置快照。
 */
class AppController : public QObject
{
    Q_OBJECT

public:
    explicit AppController(QApplication *app, QObject *parent = nullptr);

    ~AppController() override;

private slots:
    void openSettings();

    /// 设置页点击「保存设置」后的重新应用（热键 / 日志级别 / 启动模式 / 托盘文案）。
    void applySettingsAfterSave();

    void switchMode();

    void quitApp();

private:
    void initAfterSettings();
    void startSnip(ImageInput* target = nullptr, bool repeat = false);

    /** @brief 幂等退出：关闭工具窗口、请求取消任务、释放热键后退出事件循环。 */
    void shutdown();

    /// 按需创建主窗口（并接好它与本对象的信号）。
    void createMainWindowIfNeeded();

    /// 显示并激活主窗口。
    void showMainWindow();

    void onOutput(const QPixmap &pixmap, Capture::Actions actions);

    void onPin(const QPixmap &pixmap);

    QString generateFileName(const QString &format) const;

private:
    QApplication *_app;
    SnipSession *_session = nullptr; // 进行中的截图会话（同时只允许有一个）
    Settings *_settings = nullptr;
    NotifyManager *_notifyManager = nullptr;
    CaptureOptions *m_captureOptions = nullptr;
    TrayIcon *m_tray = nullptr;
    CaptureArea m_previousArea;
    IHotkeyProvider *m_hotkey = nullptr;
    MainWindow *m_mainWindow = nullptr;

    CaptureResults *m_results = nullptr;
    QList<PinWindow *> m_pins;
    bool m_quitPromptOpen = false;
    bool m_shuttingDown = false;
};

#endif // SNAPLENS_APPLICATION_H
