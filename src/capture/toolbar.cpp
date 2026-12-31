#include "toolbar.h"

#include "ui/widgets/surfaces.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>

namespace {
QString confirmTip(Capture::Destination destination)
{
    using Capture::Destination;
    switch (destination) {
    case Destination::Clipboard: return QStringLiteral("复制到剪贴板（Enter 或 Ctrl+C）");
    case Destination::OcrPage: return QStringLiteral("在当前 OCR 页自动识别，保留剪贴板内容（Enter）");
    case Destination::ReplaceOcr: return QStringLiteral("替换本页图片并重新识别，保留剪贴板内容（Enter）");
    case Destination::TranslationPage: return QStringLiteral("插入翻译草稿的光标处，不自动发送或复制（Enter）");
    }
    Q_UNREACHABLE();
}

// 直接显示对勾的作用，避免需要悬停才能分辨复制、替换和插入。
class ConfirmButton final : public QPushButton
{
public:
    ConfirmButton(Capture::Destination destination, QWidget* parent)
        : QPushButton(Capture::confirmLabel(destination), parent)
    {
        setObjectName("confirmCapture");
        setToolTip(confirmTip(destination));
        setAccessibleName(text());
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        auto labelFont = font();
        labelFont.setPixelSize(14);
        labelFont.setWeight(QFont::Medium);
        setFont(labelFont);
        setFixedSize(30 + fontMetrics().horizontalAdvance(text()) + 11, SnapUi::Dim::ToolbarButton);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const auto accent = SnapUi::OverlayColor::accent;
        const auto fill = isDown() ? accent.darker(115) : underMouse() ? accent.lighter(112) : accent;
        QPainter painter(this);
        SnapUi::paintPanel(painter, rect(), 6, fill, fill);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::white, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const qreal y = height() / 2.0;
        const QPointF check[] = {{10, y}, {14.5, y + 4.5}, {23, y - 4.5}};
        painter.drawPolyline(check, 3);
        painter.drawText(rect().adjusted(30, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
    }
};
}

SnipToolbar::SnipToolbar(double opacity, QWidget *parent, Capture::Destination destination)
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

    layout->addWidget(makeButton(ElaIconType::FloppyDisk,
                                 QStringLiteral("save"),
                                 QStringLiteral("保存到文件（Ctrl+S）")));
    layout->addWidget(makeButton(ElaIconType::Thumbtack,
                                 QStringLiteral("pin"),
                                 QStringLiteral("钉图置顶")));
    layout->addWidget(makeButton(ElaIconType::Language,
                                 QStringLiteral("translate"),
                                 QStringLiteral("在独立窗口翻译截图")));
    layout->addWidget(makeButton(ElaIconType::Text,
                                 QStringLiteral("ocr"),
                                 QStringLiteral("在独立窗口识别文字（OCR）")));
    // 页面截图的对勾用于回填，因此单独提供复制按钮。
    if (destination != Capture::Destination::Clipboard) {
        layout->addWidget(makeButton(ElaIconType::Copy,
                                     QStringLiteral("copy"),
                                     QStringLiteral("复制到剪贴板（Ctrl+C）")));
    }
    layout->addWidget(makeSeparator());
    layout->addWidget(makeButton(ElaIconType::Xmark,
                                 QStringLiteral("cancel"),
                                 QStringLiteral("取消截图（Esc）")));
    auto* confirm = new ConfirmButton(destination, this);
    connect(confirm, &QPushButton::clicked, this, [this, destination] {
        emit actionChosen(Capture::confirmAction(destination));
    });
    layout->addWidget(confirm);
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
                                     const QString &tooltip)
{
    auto *btn = new ElaIconButton(icon, SnapUi::Dim::ToolbarIcon, SnapUi::Dim::ToolbarButton, SnapUi::Dim::ToolbarButton, this);
    btn->setBorderRadius(6);
    btn->setLightIconColor(Qt::white);
    btn->setDarkIconColor(Qt::white);
    btn->setLightHoverIconColor(Qt::white);
    btn->setDarkHoverIconColor(Qt::white);
    btn->setLightHoverColor(SnapUi::OverlayColor::hover);
    btn->setDarkHoverColor(SnapUi::OverlayColor::hover);
    btn->setToolTip(tooltip);
    btn->setAccessibleName(tooltip);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);

    connect(btn, &QPushButton::clicked, this, [this, action]() {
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
