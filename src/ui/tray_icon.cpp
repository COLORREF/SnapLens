#include "tray_icon.h"
#include "capture_options.h"

#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QApplication>
#include <QStyle>
#include "ui/ela_widgets.h"
#include "snapkit.h"

static QIcon createTrayIcon()
{
    return QIcon(SnapUi::makeAppIcon(32));
}

TrayIcon::TrayIcon(CaptureOptions* options, QObject* parent)
    : QSystemTrayIcon(parent)
{
    setIcon(createTrayIcon());

    auto* fluentMenu = new ElaMenu();
    fluentMenu->setMenuItemHeight(34);
    m_menu = fluentMenu;

    auto* snip = fluentMenu->addElaIconAction(ElaIconType::CameraViewfinder, "截图");
    connect(snip, &QAction::triggered, this, &TrayIcon::snipRequested);
    m_repeatAction = fluentMenu->addElaIconAction(ElaIconType::CropSimple, "重新截取上次区域");
    setRepeatAvailable(false);
    connect(m_repeatAction, &QAction::triggered, this, &TrayIcon::repeatRequested);
    m_menu->addAction(options->hideAction());
    auto refresh = [this, options, snip] {
        snip->setText("截图\t" + options->shortcut());
        setToolTip("SnapLens 工具箱\n截图 " + options->shortcut() + " · 中键截图");
    };
    connect(options, &CaptureOptions::changed, this, refresh);
    refresh();
    m_menu->addSeparator();

    m_translateAction = fluentMenu->addElaIconAction(ElaIconType::House, "打开工具箱");
    connect(m_translateAction, &QAction::triggered, this, &TrayIcon::translateRequested);

    m_modeAction = fluentMenu->addElaIconAction(ElaIconType::ArrowRightArrowLeft, "切换模式");
    connect(m_modeAction, &QAction::triggered, this, &TrayIcon::modeSwitchRequested);

    m_menu->addSeparator();

    QAction* settingsAction = fluentMenu->addElaIconAction(ElaIconType::GearComplex, "设置…");
    connect(settingsAction, &QAction::triggered, this, &TrayIcon::settingsRequested);

    QAction* quitAction = fluentMenu->addElaIconAction(ElaIconType::ArrowRightFromBracket, "退出");
    connect(quitAction, &QAction::triggered, this, &TrayIcon::quitRequested);

    setContextMenu(m_menu);

    connect(this, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick)
            emit translateRequested();
        else if (reason == QSystemTrayIcon::MiddleClick)
            emit snipRequested();
    });
}

TrayIcon::~TrayIcon()
{
    setContextMenu(nullptr);
    delete m_menu;
}

void TrayIcon::setMode(const QString& mode)
{
    if (mode == "screenshot") {
        m_modeAction->setText("启动时打开工具箱");
    } else {
        m_modeAction->setText("启动时后台运行");
    }
}
