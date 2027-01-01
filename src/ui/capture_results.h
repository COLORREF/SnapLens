#pragma once

#include "settings.h"
#include <ElaWindow.h>
#include <QList>
#include <QPixmap>

class NotifyManager;

/// 每个截图结果都是独立的顶层窗口，关闭时只释放自己的页面和任务。
class CaptureResultWindow : public ElaWindow
{
    Q_OBJECT
public:
    explicit CaptureResultWindow(QWidget* parent);
    virtual bool isBusy() const = 0;
    virtual void refreshSettings(const SettingsChanges&) {}
};

class CaptureResults final : public QObject
{
    Q_OBJECT
public:
    CaptureResults(Settings* settings, NotifyManager* notify, QObject* parent = nullptr);
    ~CaptureResults() override;

    void showOcr(const QPixmap& image);
    void showTranslation(const QPixmap& image, bool redacted = false);
    void refreshSettings(const SettingsChanges& changes = {});
    bool isBusy() const;
    QList<QWidget*> windows() const;
    void closeAll();

signals:
    void settingsRequested(const QString& category);

private:
    enum class Tool { Ocr, Translation };
    struct Capture {
        Tool tool;
        QPixmap image;
        quint64 number;
        bool redacted = false;
    };
    void open(const Capture& capture, bool resumed = false);
    void showWindow(CaptureResultWindow* window, quint64 number);

    Settings* m_settings;
    NotifyManager* m_notify;
    quint64 m_sequence = 0;
    QList<Capture> m_pending;
    QList<CaptureResultWindow*> m_windows;
};
