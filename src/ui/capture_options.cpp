#include "capture_options.h"
#include "snapkit.h"
#include "settings.h"

#include <QAction>
#include <QApplication>
#include <QHBoxLayout>
#include <QMessageBox>

using namespace SnapUi;

CaptureOptions::CaptureOptions(Settings* settings, QObject* parent)
    : QObject(parent), m_settings(settings), m_hide(new QAction("截图时隐藏主窗口", this))
{
    m_hide->setObjectName("hideMainOnCapture");
    m_hide->setCheckable(true);
    m_hide->setChecked(settings->hide_main_on_capture);
    connect(m_hide, &QAction::triggered, this, [this](bool checked) {
        const bool previous = m_settings->hide_main_on_capture;
        m_settings->hide_main_on_capture = checked;
        if (!m_settings->save()) {
            m_settings->hide_main_on_capture = previous;
            m_hide->setChecked(previous);
            QMessageBox::warning(QApplication::activeWindow(), "保存失败", "无法保存截图偏好，请检查配置目录权限。");
        }
        emit changed();
    });
}

QString CaptureOptions::shortcut() const
{
    return hotkeyText(m_settings->hotkey);
}

void CaptureOptions::refresh()
{
    m_hide->setChecked(m_settings->hide_main_on_capture);
    emit changed();
}

CaptureButton::CaptureButton(CaptureOptions* options, const QString& label, QWidget* parent)
    : QWidget(parent)
{
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    auto* capture = primaryButton(label, this);
    capture->setObjectName("captureImage");
    capture->setMinimumWidth(88);
    auto* arrow = iconButton(ElaIconType::AngleDown, {}, this);
    arrow->setObjectName("captureOptions");
    arrow->setAccessibleName("截图选项");
    arrow->setFocusPolicy(Qt::StrongFocus);
    arrow->setIconSize(QSize(14, 14));
    row->addWidget(capture);
    row->addWidget(arrow);

    auto* menu = new ElaMenu(this);
    menu->setObjectName("captureMenu");
    menu->setMenuItemHeight(34);
    auto* start = menu->addElaIconAction(ElaIconType::CameraViewfinder, label);
    menu->addSeparator();
    menu->addAction(options->hideAction());
    connect(capture, &QPushButton::clicked, this, &CaptureButton::captureRequested);
    connect(start, &QAction::triggered, this, &CaptureButton::captureRequested);
    connect(arrow, &QToolButton::clicked, this, [this, menu] {
        menu->popup(mapToGlobal(QPoint(0, height() + 2)));
    });

    auto refresh = [=] {
        const QString key = options->shortcut();
        const QString state = options->hideAction()->isChecked() ? "截图时隐藏主窗口" : "截图时保留主窗口";
        capture->setToolTip(QString("%1（%2）\n%3").arg(label, key, state));
        arrow->setToolTip(QString("截图选项 · %1\n截图快捷键 %2").arg(state, key));
        // 仅显示按键。系统热键由 AppController 注册，避免一次按键触发两次。
        start->setText(label + '\t' + key);
    };
    connect(options, &CaptureOptions::changed, this, refresh);
    refresh();
}
