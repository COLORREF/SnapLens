#ifndef SNAPLENS_UI_TRAY_ICON_H
#define SNAPLENS_UI_TRAY_ICON_H

#include <QSystemTrayIcon>
#include <QMenu>

class CaptureOptions;

class TrayIcon : public QSystemTrayIcon
{
    Q_OBJECT

public:
    explicit TrayIcon(CaptureOptions* options, QObject* parent = nullptr);
    ~TrayIcon() override;
    void setMode(const QString& mode);
    void setRepeatAvailable(bool available) { m_repeatAction->setEnabled(available); }

signals:
    void snipRequested();
    void repeatRequested();
    void settingsRequested();
    void quitRequested();
    void modeSwitchRequested();
    void translateRequested();

private:
    QMenu*  m_menu = nullptr;
    QAction* m_translateAction = nullptr;
    QAction* m_repeatAction = nullptr;
    QAction* m_modeAction = nullptr;
};

#endif
