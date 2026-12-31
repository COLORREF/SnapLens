#include "style_button.h"
#include "style_color_editor.h"
#include "ui/theme/theme.h"
#include "ui/widgets/settings_slider.h"
#include "ui/widgets/surfaces.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>

namespace Capture {
namespace {
const QColor accent(131, 211, 252);
constexpr int panelWidth = 280;
constexpr int margin = 14;
constexpr int inner = panelWidth - 2 * margin;

QFont panelFont()
{
    QFont font;
    font.setFamilies({"Segoe UI", "Microsoft YaHei UI"});
    font.setPixelSize(13);
    return font;
}

QString sizeTitle(Tool tool)
{
    if (tool == Tool::Mosaic) return "色块大小";
    if (tool == Tool::Text || tool == Tool::Number) return "字号";
    return "粗细";
}

class Chip final : public QToolButton {
public:
    Chip(const QString& name, QColor color, QWidget* parent) : QToolButton(parent), value(color)
    {
        setToolTip(name);
        setAccessibleName(name);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(28, 30);
        setAttribute(Qt::WA_Hover);
    }
    const QColor value;
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto center = QRectF(rect()).center();
        if (value.isValid()) {
            p.setBrush(value);
        } else {
            QConicalGradient rainbow(center, 45);
            addHueStops(rainbow);
            p.setBrush(rainbow);
        }
        p.setPen(QColor(255, 255, 255, 85));
        p.drawEllipse(center, 10, 10);
        if (!value.isValid()) {
            p.setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(10, 15, 18, 15);
            p.drawLine(14, 11, 14, 19);
        }
        if (isChecked() || underMouse()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(isChecked() ? accent : Qt::white, 1.6));
            p.drawEllipse(center, 12.8, 12.8);
        }
    }
};

} // namespace

class StylePopup final : public QWidget {
public:
    StylePopup(StyleButton* button, QWidget* toolbar)
        : QWidget(toolbar->parentWidget()), m_button(button), m_toolbar(toolbar)
    {
        setObjectName("captureStylePopup");
        setAttribute(Qt::WA_NoMousePropagation);
        setCursor(Qt::ArrowCursor);
        setFont(panelFont());
        const QList<QPair<QString, QColor>> palette{
            {"红色", QColor("#ef4444")}, {"橙色", QColor("#ff922b")}, {"黄色", QColor("#ffdd38")},
            {"绿色", QColor("#30cf78")}, {"蓝色", QColor("#3297ff")}, {"紫色", QColor("#b685ff")},
            {"白色", Qt::white}, {"黑色", Qt::black}, {"自定义颜色", QColor()}};
        for (const auto& [label, color] : palette) {
            auto* chip = new Chip(label, color, this);
            chip->setObjectName(color.isValid() ? "style_" + color.name().mid(1) : "styleCustom");
            chip->move(margin + 28 * m_chips.size(), 32);
            connect(chip, &QToolButton::clicked, this, [this, c = color] {
                if (c.isValid()) apply({c, m_style.size});
                else editColor(true);
            });
            m_chips << chip;
        }
        m_slider = new SnapUi::SettingsSlider(this, SnapUi::SettingsSlider::Appearance::CaptureOverlay);
        m_slider->setObjectName("styleSize");
        m_slider->setFocusPolicy(Qt::NoFocus);
        m_slider->setTracking(false);
        // 拖动期间只刷新样例，松开后一次写入历史。
        m_slider->installEventFilter(this);
        connect(m_slider, &QSlider::sliderMoved, this, [this] { update(); });
        connect(m_slider, &QSlider::sliderReleased, this, [this] {
            m_dragging = false;
            if (m_slider->sliderPosition() != m_style.size) apply({m_style.color, m_slider->sliderPosition()});
        });
        connect(m_slider, &QSlider::valueChanged, this, [this](int value) {
            if (!m_dragging && value != m_style.size) apply({m_style.color, value});
            update();
        });

        m_custom = new StyleColorEditor(this);
        connect(m_custom, &StyleColorEditor::cancelled, this, [this] { editColor(false); });
        connect(m_custom, &StyleColorEditor::accepted, this, [this](QColor color) {
            editColor(false);
            apply({color, m_style.size});
        });
        m_custom->hide();
        hide();
    }

    void open(Tool tool, Style style)
    {
        m_dragging = false;
        m_tool = tool;
        m_style = style;
        const auto range = sizeRange(tool);
        const QSignalBlocker block(m_slider);
        m_slider->setRange(range.minimum, range.maximum);
        m_slider->setValue(style.size);
        m_slider->setAccessibleName(sizeTitle(tool));
        arrange();
        show();
        raise();
    }

    bool custom() const { return !m_custom->isHidden(); }

    void editColor(bool on)
    {
        if (on == custom()) return;
        m_custom->setVisible(on);
        arrange();
        if (on) {
            m_restoreGrab = keyboardGrabber() == parentWidget();
            if (m_restoreGrab) parentWidget()->releaseKeyboard();
            m_custom->begin(m_style.color);
        } else {
            parentWidget()->setFocus();
            if (m_restoreGrab && parentWidget()->isVisible()) parentWidget()->grabKeyboard();
            m_restoreGrab = false;
        }
    }

    void reposition()
    {
        const auto bounds = parentWidget()->rect().adjusted(4, 4, -4, -4);
        const auto center = m_button->mapTo(parentWidget(), m_button->rect().center());
        const int x = qBound(bounds.left(), center.x() - width() / 2, qMax(bounds.left(), bounds.right() + 1 - width()));
        const int below = m_toolbar->geometry().bottom() + 6;
        const int above = m_toolbar->y() - height() - 5;
        const int maxY = qMax(bounds.top(), bounds.bottom() + 1 - height());
        const bool fitsBelow = below <= maxY;
        const bool fitsBothPages = m_tool == Tool::Mosaic || below + m_custom->height() <= bounds.bottom() + 1;
        const bool preferBelow = fitsBelow && (fitsBothPages || m_toolbar->y() < m_custom->height() + 9);
        const int y = preferBelow || (above < bounds.top() && below - maxY < bounds.top() - above) ? below : above;
        move(x, qBound(bounds.top(), y, maxY));
        raise();
    }

    bool handleKey(QKeyEvent* event)
    {
        if (custom()) return true;
        const int key = event->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            m_button->dismiss();
            return true;
        }
        if (key == Qt::Key_Right || key == Qt::Key_Up || key == Qt::Key_Left || key == Qt::Key_Down) {
            if (m_slider->isVisible()) {
                const int delta = event->modifiers().testFlag(Qt::ShiftModifier) ? 5 : 1;
                m_slider->setValue(m_slider->value() + (key == Qt::Key_Right || key == Qt::Key_Up ? delta : -delta));
            }
            return true;
        }
        return false;
    }

private:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        // 点击轨道时 QSlider 会在 sliderPressed 前先更改数值，按下起就合并这次拖动。
        if (watched == m_slider && event->type() == QEvent::MouseButtonPress
            && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton)
            m_dragging = true;
        return QWidget::eventFilter(watched, event);
    }

    void apply(Style style)
    {
        m_style = style;
        refreshChips();
        update();
        emit m_button->changed(style);
    }

    void refreshChips()
    {
        bool preset = false;
        for (auto* chip : m_chips) {
            chip->setChecked(chip->value == m_style.color);
            preset |= chip->isChecked();
        }
        m_chips.last()->setChecked(!preset);
    }

    void arrange()
    {
        const bool colors = !custom() && m_tool != Tool::Mosaic;
        const bool size = !custom() && m_tool != Tool::Cover;
        for (auto* chip : m_chips) chip->setVisible(colors);
        refreshChips();
        m_slider->setVisible(size);
        const int preview = m_tool == Tool::Text || m_tool == Tool::Number ? 80 : m_tool == Tool::Marker ? 68 : 48;
        const int h = custom() ? m_custom->height() : (colors ? 68 : 0) + (size ? preview + 62 : 0);
        setFixedSize(panelWidth, h);
        m_slider->setGeometry(margin - 7, height() - 36, inner + 14, 28);
        reposition();
        update();
    }

    void hideEvent(QHideEvent* event) override
    {
        const QSignalBlocker block(m_slider);
        m_slider->setSliderDown(false);
        m_dragging = false;
        QWidget::hideEvent(event);
    }

    void keyPressEvent(QKeyEvent* e) override
    {
        if (custom() && e->key() == Qt::Key_Escape) editColor(false);
        e->accept();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        SnapUi::paintPanel(p, rect(), 9, QColor(39, 39, 40), QColor(82, 82, 84));
        if (custom()) return;
        if (m_tool != Tool::Mosaic) {
            p.setPen(Qt::white);
            p.drawText(QRect(margin, 8, inner, 22), Qt::AlignVCenter, "颜色");
            p.setPen(QColor("#cccccf"));
            p.drawText(QRect(margin, 8, inner, 22), Qt::AlignVCenter | Qt::AlignRight, m_style.color.name().toUpper());
        }
        if (m_tool == Tool::Cover) return;
        const int y = m_tool == Tool::Mosaic ? 8 : 68;
        const int size = m_slider->sliderPosition();
        p.setPen(Qt::white);
        p.drawText(QRect(margin, y, inner, 21), Qt::AlignVCenter, sizeTitle(m_tool));
        p.setPen(accent);
        p.drawText(QRect(margin, y, inner, 21), Qt::AlignRight | Qt::AlignVCenter, QString("%1 px").arg(size));
        const QRect area(margin, y + 23, inner, m_slider->y() - y - 24);
        p.setClipRect(area);
        if (m_tool == Tool::Mosaic) {
            for (int col = 0; col * size < area.width(); ++col)
                for (int row = 0; row * size < area.height(); ++row)
                    p.fillRect(area.x() + col * size, area.y() + row * size, size, size,
                               (col + row) % 2 ? QColor("#758695") : QColor("#b4cedf"));
            return;
        }
        const bool marker = m_tool == Tool::Marker;
        const bool dark = qGray(m_style.color.rgb()) < 80;
        if (dark) SnapUi::paintPanel(p, area, 5, QColor("#eeeeee"), Qt::transparent);
        auto ink = m_style.color;
        if (marker) ink.setAlpha(90);
        if (m_tool == Tool::Text || m_tool == Tool::Number) {
            p.setPen(ink);
            p.setFont(Mark{m_tool, {ink, size}}.font(1));
            p.drawText(area, Qt::AlignCenter, m_tool == Tool::Number ? "12" : "示例 Aa");
            return;
        }
        p.setPen(QPen(ink, size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const auto center = QRectF(area).center();
        const qreal span = area.width() / 2. - size / 2. - 4;
        const qreal bend = qMin(33., qMax(0., (area.height() - size - 2) * 1.6));
        QPainterPath stroke(center - QPointF(span, 0));
        stroke.cubicTo(center - QPointF(.4 * span, bend), center + QPointF(.4 * span, bend), center + QPointF(span, 0));
        p.drawPath(stroke);
    }

    StyleButton* m_button;
    QWidget* m_toolbar;
    QList<Chip*> m_chips;
    QSlider* m_slider;
    StyleColorEditor* m_custom;
    bool m_restoreGrab = false;
    bool m_dragging = false;
    Style m_style;
    Tool m_tool = Tool::Select;
};

StyleButton::StyleButton(QWidget* toolbar, QWidget* parent) : QToolButton(parent), m_toolbar(toolbar)
{
    setObjectName("captureStyle");
    setFixedSize(70, 32);
    setFont(panelFont());
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    connect(this, &QToolButton::clicked, this, [this] {
        if (dismiss() || m_tool == Tool::Select || !m_toolbar->parentWidget()) return;
        emit opening();
        if (!m_popup) {
            m_popup = new StylePopup(this, m_toolbar);
            connect(this, &QObject::destroyed, m_popup, &QObject::deleteLater);
        }
        m_popup->open(m_tool, m_style);
        update();
    });
}

void StyleButton::sync(Tool tool, Style style)
{
    if (m_tool != tool) dismiss();
    m_tool = tool;
    m_style = style;
    setEnabled(tool != Tool::Select);
    if (!isEnabled()) {
        setToolTip("选择标注后调整样式");
        setAccessibleName(toolTip());
        update();
        return;
    }
    const auto label = tool == Tool::Cover ? QString("颜色") :
        QString("%1 %2 px").arg(sizeTitle(tool)).arg(style.size);
    const auto hint = tool != Tool::Mosaic && tool != Tool::Cover ? "颜色和" + label : label;
    setToolTip(hint);
    setAccessibleName(hint);
    update();
}

bool StyleButton::dismiss()
{
    if (!m_popup || !m_popup->isVisible()) return false;
    if (m_popup->custom()) m_popup->editColor(false);
    m_popup->hide();
    update();
    return true;
}

bool StyleButton::cancelCustom()
{
    if (!m_popup || !m_popup->isVisible() || !m_popup->custom()) return false;
    m_popup->editColor(false);
    return true;
}

bool StyleButton::handleKey(QKeyEvent* event)
{
    return m_popup && m_popup->isVisible() && m_popup->handleKey(event);
}

void StyleButton::reposition()
{
    if (m_popup && m_popup->isVisible()) m_popup->reposition();
}

void StyleButton::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled()) {
        p.setPen(QColor("#999999"));
        p.drawText(rect(), Qt::AlignCenter, "样式");
        return;
    }
    const bool open = m_popup && m_popup->isVisible();
    SnapUi::paintPanel(p, rect(), 5, open || underMouse() ? QColor("#49494b") : QColor("#38383a"),
                       open ? accent : QColor("#535356"));
    if (m_tool != Tool::Mosaic)
        SnapUi::paintPanel(p, {8, 8, m_tool == Tool::Cover ? 36. : 16., 16}, 4, m_style.color, QColor(255, 255, 255, 90));
    else {
        for (int i = 0; i < 4; ++i)
            p.fillRect(8 + 8 * (i % 2), 8 + 8 * (i / 2), 8, 8, (i == 0 || i == 3) ? Qt::white : Qt::gray);
    }
    p.setPen(Qt::white);
    p.drawText(QRect(25, 0, 26, height()), Qt::AlignCenter, m_tool == Tool::Cover ? QString() : QString::number(m_style.size));
    p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF chevron[] = {{54, 14}, {58, 18}, {62, 14}};
    p.drawPolyline(chevron, 3);
}
} // namespace Capture
