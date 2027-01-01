#include "snapkit.h"
#include <QApplication>
#include <QKeySequence>
#include <QPainter>
#include <QScreen>

namespace SnapUi {

QWidget* pageHeader(const QString& title, const QString& subtitle, QWidget* parent)
{
    auto* host = new QWidget(parent);
    auto* layout = new QVBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(pageTitle(title, host));
    if (!subtitle.isEmpty())
        layout->addWidget(pageSubtitle(subtitle, host));
    return host;
}
// ============================================================================
// 控件工厂
// ============================================================================

ElaPushButton* primaryButton(const QString& text, QWidget* parent)
{
    auto* button = new ElaPushButton(text, parent);
    button->setBorderRadius(5);
    button->setMinimumHeight(32);
    button->setMinimumWidth(104);
    button->setLightDefaultColor(QColor(QStringLiteral("#0067C0")));
    button->setLightHoverColor(QColor(QStringLiteral("#1975C5")));
    button->setLightPressColor(QColor(QStringLiteral("#005A9E")));
    button->setDarkDefaultColor(QColor(QStringLiteral("#4CC2FF")));
    button->setDarkHoverColor(QColor(QStringLiteral("#5FCBFF")));
    button->setDarkPressColor(QColor(QStringLiteral("#3FB2EF")));
    button->setLightTextColor(Qt::white);
    button->setDarkTextColor(QColor(QStringLiteral("#102030")));
    return button;
}

ElaPushButton* secondaryButton(const QString& text, QWidget* parent)
{
    auto* button = new ElaPushButton(text, parent);
    button->setBorderRadius(5);
    button->setMinimumHeight(32);
    button->setMinimumWidth(88);
    return button;
}

ElaPushButton* subtleButton(const QString& text, QWidget* parent)
{
    auto* button = secondaryButton(text, parent);
    button->setMinimumHeight(28);
    return button;
}

ElaToolButton* iconButton(ElaIconType::IconName icon, const QString& tooltip,
                          QWidget* parent)
{
    auto* button = new ElaToolButton(parent);
    button->setFixedSize(32, 32);
    button->setIsTransparent(false);
    button->setElaIcon(icon);
    button->setToolTip(tooltip);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QToolButton* actionIcon(ElaIconType::IconName glyph, const QString& name, QWidget* parent)
{
    auto* button = iconButton(glyph, name, parent);
    button->setIsTransparent(true);
    button->setFocusPolicy(Qt::StrongFocus);
    button->setAccessibleName(name);
    return button;
}

ElaToggleSwitch* toggleSwitch(bool checked, QWidget* parent)
{
    auto* toggle = new ElaToggleSwitch(parent);
    // ElaToggleSwitch::setIsToggled 会播放位移动画并异步发出 toggled，
    // 初始化阶段静默设置，避免把"载入已有配置"误当成用户操作。
    const bool blocked = toggle->blockSignals(true);
    toggle->setIsToggled(checked);
    toggle->blockSignals(blocked);
    return toggle;
}
QString hotkeyText(const QString& keySequence)
{
    if (keySequence.isEmpty())
        return QString();
    return QKeySequence(keySequence).toString(QKeySequence::NativeText);
}

QPixmap makeAppIcon(int size)
{
    const qreal dpr = qApp->primaryScreen()
        ? qMax<qreal>(1.0, qApp->primaryScreen()->devicePixelRatio())
        : 1.0;
    QPixmap pixmap(QSize(size, size) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const QRectF bounds(1, 1, size - 2, size - 2);
    QLinearGradient gradient(bounds.topLeft(), bounds.bottomRight());
    gradient.setColorAt(0.0, QColor(QStringLiteral("#62D7FF")));
    gradient.setColorAt(0.52, QColor(QStringLiteral("#1677D2")));
    gradient.setColorAt(1.0, QColor(QStringLiteral("#6750D8")));
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient);
    painter.drawRoundedRect(bounds, size * 0.22, size * 0.22);

    // 取景框四角
    const qreal inset = size * 0.24;
    const qreal arm = size * 0.15;
    painter.setPen(QPen(QColor(255, 255, 255, 235), qMax(1.6, size * 0.05),
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawLine(QPointF(inset, inset + arm), QPointF(inset, inset));
    painter.drawLine(QPointF(inset, inset), QPointF(inset + arm, inset));
    painter.drawLine(QPointF(size - inset - arm, inset), QPointF(size - inset, inset));
    painter.drawLine(QPointF(size - inset, inset), QPointF(size - inset, inset + arm));
    painter.drawLine(QPointF(inset, size - inset - arm), QPointF(inset, size - inset));
    painter.drawLine(QPointF(inset, size - inset), QPointF(inset + arm, size - inset));

    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPixelSize(qRound(size * 0.32));
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRectF(0, size * 0.35, size, size * 0.48),
                     Qt::AlignCenter, QStringLiteral("文"));
    return pixmap;
}

} // namespace SnapUi
