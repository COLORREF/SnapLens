#include "toolbar.h"

#include "ui/widgets/surfaces.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include <QGraphicsDropShadowEffect>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QPainter>
#include <QSize>

#include "log/log_manager.h"

SnipToolbar::SnipToolbar(double opacity, QWidget *parent, bool pickImage)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_StyledBackground, false);

    if (opacity < 1.0) {
        auto *effect = new QGraphicsOpacityEffect(this);
        effect->setOpacity(qBound(0.1, opacity, 1.0));
        setGraphicsEffect(effect);
    }

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 5, 6, 5);
    layout->setSpacing(2);

    if (!pickImage) {
        layout->addWidget(makeButton(ElaIconType::FloppyDisk,
                                     QStringLiteral("save"),
                                     QStringLiteral("保存到文件（Ctrl+S）")));
        layout->addWidget(makeButton(ElaIconType::Thumbtack,
                                     QStringLiteral("pin"),
                                     QStringLiteral("钉图置顶")));
        layout->addWidget(makeButton(ElaIconType::Language,
                                     QStringLiteral("translate"),
                                     QStringLiteral("截图翻译（OCR 或直接发图）")));
        layout->addWidget(makeButton(ElaIconType::Text,
                                     QStringLiteral("ocr"),
                                     QStringLiteral("OCR 识别文字")));

        layout->addWidget(makeSeparator());

    }
    layout->addWidget(makeButton(ElaIconType::Xmark,
                                 QStringLiteral("cancel"),
                                 QStringLiteral("取消截图（Esc）")));
    layout->addWidget(makeButton(ElaIconType::Check,
                                 pickImage ? QStringLiteral("pick") : QStringLiteral("copy"),
                                 pickImage ? QStringLiteral("使用选区（Enter）") : QStringLiteral("复制到剪贴板（Enter）"),
                                 true));
}

void SnipToolbar::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    SnapUi::paintPanel(painter, rect(), SnapUi::Dim::ToolbarRadius,
                       SnapUi::OverlayColor::panel, SnapUi::OverlayColor::border);
}

ElaIconButton *SnipToolbar::makeButton(ElaIconType::IconName icon,
                                     const QString &action,
                                     const QString &tooltip,
                                     bool accent)
{
    auto *btn = new ElaIconButton(icon, SnapUi::Dim::ToolbarIcon, SnapUi::Dim::ToolbarButton, SnapUi::Dim::ToolbarButton, this);
    btn->setBorderRadius(6);
    btn->setLightIconColor(Qt::white);
    btn->setDarkIconColor(Qt::white);
    btn->setLightHoverIconColor(Qt::white);
    btn->setDarkHoverIconColor(Qt::white);
    btn->setLightHoverColor(accent ? SnapUi::OverlayColor::accent : SnapUi::OverlayColor::hover);
    btn->setDarkHoverColor(accent ? SnapUi::OverlayColor::accent : SnapUi::OverlayColor::hover);
    btn->setIsSelected(accent);
    btn->setToolTip(tooltip);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);

    connect(btn, &QToolButton::clicked, this, [this, action]() {
        emit actionChosen(action);
    });
    return btn;
}

QWidget *SnipToolbar::makeSeparator()
{
    auto* line = new SnapUi::Separator(Qt::Vertical, this, SnapUi::OverlayColor::separator);
    line->setFixedHeight(22);
    auto *host = new QWidget(this);
    auto *layout = new QHBoxLayout(host);
    layout->setContentsMargins(5, 0, 5, 0);
    layout->setSpacing(0);
    layout->addWidget(line);
    return host;
}
