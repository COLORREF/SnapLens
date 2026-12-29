#include "color_picker.h"

#include "ui/dialogs/color_dialog.h"
#include "ui/widgets/surfaces.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include <QPainter>

ColorPickerButton::ColorPickerButton(const QString& hexColor, QWidget* parent)
    : QPushButton(parent)
    , m_hex(hexColor)
{
    setMinimumSize(SnapUi::Dim::SwatchWidth, SnapUi::Dim::SwatchHeight);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setToolTip(QStringLiteral("点击打开取色器"));
    connect(this, &QPushButton::clicked, this, &ColorPickerButton::pick);
    setText(m_hex.toUpper());
}

QString ColorPickerButton::color() const { return m_hex; }

void ColorPickerButton::setColor(const QString& hexColor)
{
    m_hex = hexColor;
    setText(m_hex.toUpper());
}

void ColorPickerButton::pick()
{
    QColor current(m_hex);
    if (!current.isValid()) current = QColor(Qt::white);

    SnapUi::ColorDialog dialog(this);
    dialog.setCurrentColor(current);
    connect(&dialog, &ElaColorDialog::colorSelected, this, [this](const QColor& selected) {
        if (selected.isValid()) {
            m_hex = selected.name();
            setText(m_hex.toUpper());
            emit colorChanged(m_hex);
        }
    });
    dialog.exec();
}

void ColorPickerButton::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const QColor color(m_hex);
    const bool focused = hasFocus();
    const QColor outline = focused ? SnapUi::colorPrimary() : QColor(128, 128, 128, underMouse() ? 220 : 140);
    if (!isEnabled()) painter.setOpacity(0.5);
    SnapUi::paintPanel(painter, rect(), SnapUi::Dim::InputRadius, color, outline,
                       focused ? SnapUi::Dim::FocusWidth : SnapUi::Dim::FrameWidth);
    QFont mono = font();
    mono.setFamily("Consolas");
    painter.setFont(mono);
    painter.setPen(qGray(color.rgb()) > 140 ? Qt::black : Qt::white);
    painter.drawText(rect(), Qt::AlignCenter, text());
}
