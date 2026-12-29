#include "capture_options.h"
#include "snapkit.h"
#include "settings.h"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QMessageBox>
#include <QProxyStyle>
#include <QStyleOptionToolButton>

using namespace SnapUi;

namespace {
// 让 Ela 绘制箭头和判断点击区域时使用相同的宽度，避免只能点中箭头本身。
class CaptureButtonMetrics final : public QProxyStyle
{
public:
    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override
    {
        if (metric == PM_MenuButtonIndicator) return 28;
        return QProxyStyle::pixelMetric(metric, option, widget);
    }
};
}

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
    : ElaToolButton(parent)
{
    setObjectName("captureImage");
    setIsTransparent(false);
    setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    setText(label);
    setElaIcon(ElaIconType::CameraViewfinder);
    setPopupMode(QToolButton::MenuButtonPopup);
    setFocusPolicy(Qt::StrongFocus);
    if (auto* elaStyle = findChild<QProxyStyle*>(QString(), Qt::FindDirectChildrenOnly))
        elaStyle->setBaseStyle(new CaptureButtonMetrics);

    auto* menu = new ElaMenu(this);
    menu->setObjectName("captureMenu");
    menu->setMenuItemHeight(34);
    auto* start = menu->addElaIconAction(ElaIconType::CameraViewfinder, label);
    menu->addSeparator();
    menu->addAction(options->hideAction());
    setMenu(menu);
    connect(this, &QToolButton::clicked, this, &CaptureButton::captureRequested);
    connect(start, &QAction::triggered, this, &CaptureButton::captureRequested);

    auto refresh = [=] {
        const QString key = options->shortcut();
        const QString state = options->hideAction()->isChecked() ? "截图时隐藏主窗口" : "截图时保留主窗口";
        setToolTip(QString("%1（%2）\n%3，点击右侧箭头更改").arg(label, key, state));
        setAccessibleDescription(QString("%1，按向下方向键打开截图选项").arg(state));
        // 仅显示按键。系统热键由 AppController 注册，避免一次按键触发两次。
        start->setText(label + '\t' + key);
    };
    connect(options, &CaptureOptions::changed, this, refresh);
    refresh();
}

bool CaptureButton::hitButton(const QPoint& pos) const
{
    // 在主区按下、移到箭头上松开时，取消本次截图。
    QStyleOptionToolButton option;
    initStyleOption(&option);
    return style()->subControlRect(QStyle::CC_ToolButton, &option, QStyle::SC_ToolButton, this).contains(pos);
}

void CaptureButton::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Down:
    case Qt::Key_F4:
        if (!event->isAutoRepeat()) showMenu();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!event->isAutoRepeat()) click();
        break;
    default:
        ElaToolButton::keyPressEvent(event);
    }
}
