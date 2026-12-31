#include "capture_button.h"
#include "ui/capture_options.h"
#include "ui/theme/metrics.h"
#include <ElaMenu.h>
#include <QKeyEvent>
#include <QProxyStyle>
#include <QStyleOptionToolButton>

namespace {
// 让 Ela 绘制箭头和判断点击区域时使用相同的宽度，避免只能点中箭头本身。
class CaptureButtonMetrics final : public QProxyStyle
{
public:
    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override
    {
        if (metric == PM_MenuButtonIndicator) return SnapUi::Dim::MenuArrowWidth;
        return QProxyStyle::pixelMetric(metric, option, widget);
    }
};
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
        const QString state = options->hideAction()->isChecked() ? "截图时隐藏主窗口和结果窗口" : "截图时保留主窗口和结果窗口";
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
