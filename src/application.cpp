#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "application.h"
#include "settings.h"
#include "notify/notify_manager.h"
#include "ui/tray_icon.h"
#include "ui/pin_window.h"
#include "ui/snapkit.h"
#include "capture/snip_session.h"
#include "ui/image_input.h"
#include "ui/capture_options.h"
#include "ui/capture_results.h"
#include "ui/main_window.h"
#include "platform/platform_base.h"
#include "platform/platform_factory.h"
#include "log/log_manager.h"

#include <QDir>
#include <QKeySequence>
#include <QStandardPaths>
#include <QDateTime>
#include <QFileInfo>
#include <QFileDialog>

// ============================================================================
// AppController
// ============================================================================

AppController::AppController(QApplication* app, QObject* parent)
    : QObject(parent)
    , _app(app)
{
    _notifyManager = new NotifyManager();

    _settings = new Settings(Settings::load());
    _notifyManager->setSettings(_settings);
    SnapUi::applyThemeMode(SnapUi::themeModeFromString(_settings->theme_mode));
    initAfterSettings();
}

AppController::~AppController()
{
    if (_session) _session->close();
    if (m_hotkey) m_hotkey->stop();
    delete m_results;
    delete m_mainWindow;
    delete _notifyManager;
    delete _settings;
}

void AppController::createMainWindowIfNeeded()
{
    if (m_mainWindow) return;
    m_mainWindow = new MainWindow(_settings, _notifyManager, m_captureOptions);
    connect(m_mainWindow, &MainWindow::settingsSaved,
            this, &AppController::applySettingsAfterSave);
    connect(m_mainWindow, &MainWindow::snipRequested, this, [this] { startSnip(); });
    connect(m_mainWindow, &MainWindow::imageCaptureRequested, this, [this](ImageInput* target) {
        startSnip(target);
    });
    connect(m_mainWindow, &MainWindow::quitRequested, this, &AppController::shutdown);
    _notifyManager->setDefaultParent(m_mainWindow);
}

void AppController::showMainWindow()
{
    createMainWindowIfNeeded();
    if (m_mainWindow->isMinimized()) {
        m_mainWindow->showNormal();
    } else {
        m_mainWindow->show();
    }
    m_mainWindow->raise();
    m_mainWindow->activateWindow();
}

void AppController::initAfterSettings()
{
    m_results = new CaptureResults(_settings, _notifyManager, this);
    connect(m_results, &CaptureResults::settingsRequested, this, [this](const QString& category) {
        showMainWindow();
        m_mainWindow->showSettings(category);
    });

    // Create tray
    m_captureOptions = new CaptureOptions(_settings, this);
    m_tray = new TrayIcon(m_captureOptions, this);
    m_tray->show();
    _notifyManager->setTray(m_tray);

    connect(m_tray, &TrayIcon::snipRequested, this, [this] { startSnip(); });
    connect(m_tray, &TrayIcon::repeatRequested, this, [this] { startSnip(nullptr, true); });
    connect(m_tray, &TrayIcon::settingsRequested, this, &AppController::openSettings);
    connect(m_tray, &TrayIcon::quitRequested, this, &AppController::quitApp);
    connect(m_tray, &TrayIcon::modeSwitchRequested, this, &AppController::switchMode);
    connect(m_tray, &TrayIcon::translateRequested, this, [this]() {
        // 主窗口按需创建；设置随窗口一起出现（窗口内已是普通页面）
        showMainWindow();
    });

    // Register hotkey
    m_hotkey = createHotkeyProvider(this);
    connect(m_hotkey, &IHotkeyProvider::triggered, this, [this] {
        startSnip(m_mainWindow ? m_mainWindow->activeCaptureTarget() : nullptr);
    }, Qt::QueuedConnection);
    applySettingsAfterSave();

    // A missing tray must never leave a running app without an entry point.
    if (_settings->app_mode == "translate" || !QSystemTrayIcon::isSystemTrayAvailable()) {
        showMainWindow();
    }
}

void AppController::startSnip(ImageInput* target, bool repeat)
{
    if (_session || m_shuttingDown) {
        SNAP_LOG_DEBUG("startSnip: session already active, ignoring");
        return;
    }

    SNAP_LOG_DEBUG("startSnip: starting session");

    auto* session = new SnipSession(_settings, this);
    _session = session;
    const auto destination = target ? target->captureDestination() : Capture::Destination::Standard;
    if (target) connect(session, &SnipSession::imagePicked, target, &ImageInput::setImage);
    connect(session, &SnipSession::regionConfirmed, this, [this](const CaptureArea& area) {
        m_previousArea = area;
        m_tray->setRepeatAvailable(true);
    });
    connect(session, &SnipSession::outputRequested, this, &AppController::onOutput);
    connect(session, &SnipSession::pinRequested, this, &AppController::onPin);
    connect(session, &SnipSession::translateRequested, m_results, &CaptureResults::showTranslation);
    connect(session, &SnipSession::ocrRequested, m_results, &CaptureResults::showOcr);
    connect(session, &SnipSession::finished, this, [this, session] {
        _session = nullptr;
        session->deleteLater();
    });
    session->prepareWindows(m_mainWindow, m_results->windows());
    if (!session->start(destination, m_previousArea, repeat))
        _notifyManager->notify("capture_fail", "SnapLens", "屏幕抓取失败，请重试。");
}

void AppController::onOutput(const QPixmap& pixmap, Capture::Actions actions)
{
    const auto format = _settings->save_format;
    const bool save = actions.testFlag(Capture::Action::Save) || actions == Capture::Action::SaveAs;
    QString fileName = save ? generateFileName(format) : QString();
    if (actions == Capture::Action::SaveAs) {
        QFileDialog dialog(QApplication::activeModalWidget(), "另存截图", _settings->save_dir);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setNameFilters({"PNG 图片 (*.png)", "JPG 图片 (*.jpg)", "BMP 图片 (*.bmp)"});
        dialog.selectNameFilter(QString("%1 图片 (*.%2)").arg(format.toUpper(), format));
        dialog.setDefaultSuffix(format);
        dialog.selectFile(QFileInfo(fileName).fileName());
        if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return;
        fileName = dialog.selectedFiles().first();
    }

    const bool copied = actions.testFlag(Capture::Action::Copy);
    const bool success = Capture::writeOutput(pixmap, actions, fileName);
    if (copied && (!save || !(success ? _settings->notify_save_success : _settings->notify_save_fail)))
        _notifyManager->notify("copy", "SnapLens 截图", "已复制到剪贴板。");
    if (!save) return;
    if (success) {
        SNAP_LOG_INFO("保存成功: " + fileName);
        _notifyManager->notify("save_success", "SnapLens 截图", (copied ? "已复制并保存：" : "已保存：") + fileName);
    } else {
        SNAP_LOG_ERROR("保存失败: " + fileName);
        _notifyManager->notify("save_fail", "SnapLens 截图", copied ? "已复制，保存失败，请检查文件格式和目录权限。"
                                                                   : "保存失败，请检查文件格式和目录权限。");
    }
}

void AppController::onPin(const QPixmap& pixmap)
{
    PinWindow* pin = new PinWindow(pixmap, _settings->save_dir);
    connect(pin, &PinWindow::closed, this, [this, pin]() {
        m_pins.removeAll(pin);
    });
    m_pins.append(pin);
    pin->show();
}

void AppController::openSettings()
{
    // 设置已是主窗口内的一个页面：打开窗口并切到该页，不再弹独立对话框。
    showMainWindow();
    m_mainWindow->showSettings();
}

void AppController::applySettingsAfterSave()
{
    const bool busy = m_results->isBusy() || (m_mainWindow && m_mainWindow->isBusy());
    m_results->refreshSettings();
    const auto native = QKeySequence(_settings->hotkey).toString(QKeySequence::NativeText);
    m_tray->setMode(_settings->app_mode);
    if (!m_hotkey->start(_settings->hotkey)) {
        SNAP_LOG_WARNING("热键注册失败: " + _settings->hotkey);
        _notifyManager->notify("hotkey_fail", "SnapLens 截图",
            QString("快捷键 %1 注册失败，可能被其它程序占用，请在设置中更换。").arg(native));
    }

    // Re-apply log levels
    LogManager::instance().applySettings(
        _settings->log_debug_enabled,
        _settings->log_info_enabled,
        _settings->log_warning_enabled,
        _settings->log_error_enabled
    );

    // 轻提示：保存设置时仍有 OCR/翻译任务在运行 → 修改将在下次任务生效
    // （配置以快照方式在任务启动时读取，运行中的任务不受影响）
    if (busy) {
        _notifyManager->notify("settings_deferred", "SnapLens 设置",
            "有任务正在进行，配置修改将在下次 OCR/翻译时生效。");
    }
}

void AppController::switchMode()
{
    if (_settings->app_mode == "translate") {
        _settings->app_mode = "screenshot";
        if (m_mainWindow) {
            m_mainWindow->hide();
        }
    } else {
        _settings->app_mode = "translate";
        showMainWindow();
    }
    _settings->save();
    if (m_tray) {
        m_tray->setMode(_settings->app_mode);
    }
}

void AppController::quitApp()
{
    if (m_quitPromptOpen || m_shuttingDown) return;
    m_quitPromptOpen = true;
    showMainWindow();
    // The tray exit action confirms once; the window decision already confirmed.
    const bool confirmed = m_mainWindow->confirmExit();
    m_quitPromptOpen = false;
    if (!confirmed) return;

    shutdown();
}

void AppController::shutdown()
{
    if (m_shuttingDown) return;
    m_shuttingDown = true;
    if (_session) _session->close();
    // Close all pin windows
    // 先取出并清空列表，再逐一关闭：close() 会同步触发 closed 信号
    // （其 lambda 执行 m_pins.removeAll），若边遍历边修改容器会迭代器失效并漏关窗口。
    const auto pins = m_pins;
    m_pins.clear();
    for (auto* pin : pins) {
        pin->close();
    }

    m_results->closeAll();
    if (m_mainWindow) m_mainWindow->prepareForQuit();

    // Stop hotkey
    if (m_hotkey) {
        m_hotkey->stop();
    }

    // Hide tray
    if (m_tray) {
        m_tray->hide();
    }


    _app->quit();
}

QString AppController::generateFileName(const QString& format) const
{
    QString dir = _settings->save_dir;
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    QString baseName = QString("SnapLens_%1").arg(timestamp);

    QString path = QDir(dir).filePath(baseName + "." + format);
    if (!QFileInfo::exists(path)) return path;

    // Avoid overwriting: append _2, _3, ...
    for (int i = 2; i < 1000; ++i) {
        path = QDir(dir).filePath(QString("%1_%2.%3").arg(baseName).arg(i).arg(format));
        if (!QFileInfo::exists(path)) return path;
    }
    return path;
}
