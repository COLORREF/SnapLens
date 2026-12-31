#include "style_button.h"
#include "style_color_editor.h"
#include "rendering/annotations.h"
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
constexpr int choiceRow = 44;

QFont panelFont()
{
    QFont font;
    font.setFamilies({"Segoe UI", "Microsoft YaHei UI"});
    font.setPixelSize(13);
    return font;
}

QString sizeTitle(Tool tool)
{
    if (tool == Tool::Highlight) return "遮罩不透明度";
    if (tool == Tool::Mosaic) return "色块大小";
    if (tool == Tool::Text || tool == Tool::Number) return "字号";
    return "粗细";
}

QString sizeText(Tool tool, int value)
{
    return QString::number(value) + (tool == Tool::Highlight ? "%" : " px");
}

bool hasColor(Tool tool)
{
    return tool != Tool::Mosaic && tool != Tool::Highlight;
}

void drawHighlightIcon(QPainter& painter, const QRectF& bounds, bool ellipse, const QColor& ink)
{
    SnapUi::paintPanel(painter, bounds, 3, QColor(0, 0, 0, 100), QColor(255, 255, 255, 105));
    const QRectF light = bounds.adjusted(3, 4, -3, -4);
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(ink);
    if (ellipse) painter.drawEllipse(light);
    else painter.drawRect(light);
    painter.restore();
}

class StyleChoice final : public QToolButton {
public:
    StyleChoice(bool alternate, QWidget* parent) : QToolButton(parent), m_alternate(alternate)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setFixedSize((inner - 8) / 2, 32);
    }

    void configure(Tool tool)
    {
        m_tool = tool;
        if (tool == Tool::Arrow) {
            setObjectName(m_alternate ? "styleArrowTapered" : "styleArrowStandard");
            setText(m_alternate ? "渐粗" : "标准");
            setToolTip(m_alternate ? "渐粗箭头 · 尾部细，向前逐渐加宽" : "标准箭头 · 箭身等宽");
            setAccessibleName(text() + "箭头");
        } else if (tool == Tool::Highlight) {
            setObjectName(m_alternate ? "styleHighlightEllipse" : "styleHighlightRectangle");
            setText(m_alternate ? "椭圆" : "矩形");
            setToolTip(text() + "高亮 · 保留框内亮度，压暗周围画面");
            setAccessibleName(text() + "高亮");
        } else {
            setObjectName(m_alternate ? "styleFill" : "styleOutline");
            setText(m_alternate ? "填充" : tool == Tool::Number ? "空心" : "描边");
            if (tool == Tool::Number)
                setToolTip(m_alternate ? "填充编号背景，数字自动切换黑白" : "仅绘制圆环和数字");
            else
                setToolTip(m_alternate ? "使用当前颜色实心填充" : "仅绘制边线");
            setAccessibleName(text());
        }
    }

    void sync(const Style& style)
    {
        const bool alternate = m_tool == Tool::Arrow ? style.arrow == ArrowStyle::Tapered :
                               m_tool == Tool::Highlight ? style.ellipse : style.filled;
        setChecked(m_alternate == alternate);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto ink = isChecked() ? accent : QColor(Qt::white);
        const auto background = underMouse() ? QColor("#49494b") : QColor("#38383a");
        SnapUi::paintPanel(p, rect(), 5, isChecked() ? QColor(44, 78, 97) : background,
                           isChecked() ? accent : QColor("#535356"));
        if (m_tool == Tool::Arrow) {
            const auto arrow = m_alternate ? ArrowStyle::Tapered : ArrowStyle::Standard;
            drawArrow(p, Mark{Tool::Arrow, {ink, 3, arrow}, {15, 16}, {65, 16}}, 1.);
        } else if (m_tool == Tool::Highlight) {
            drawHighlightIcon(p, {30, 7, 22, 18}, m_alternate, ink);
        } else if (m_tool == Tool::Number) {
            Mark icon{Tool::Number, {ink, 12}, {41, 15}};
            icon.style.filled = m_alternate;
            icon.number = 1;
            p.save();
            drawNumber(p, icon, 1.);
            p.restore();
        } else {
            p.setPen(QPen(ink, 1.6));
            if (m_alternate) p.setBrush(ink);
            const QRectF shape(30, 8, 22, 16);
            if (m_tool == Tool::Ellipse) p.drawEllipse(shape);
            else p.drawRect(shape);
        }
        p.setPen(ink);
        p.drawText(QRect(m_tool == Tool::Arrow ? 74 : 61, 0, 36, height()), Qt::AlignCenter, text());
    }

private:
    const bool m_alternate;
    Tool m_tool = Tool::Select;
};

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
        for (bool alternate : {false, true}) {
            auto* choice = new StyleChoice(alternate, this);
            choice->move(margin + (choice->width() + 8) * m_choices.size(), 12);
            connect(choice, &QToolButton::clicked, this, [this, alternate] {
                if (m_tool == Tool::Arrow) {
                    m_style.arrow = alternate ? ArrowStyle::Tapered : ArrowStyle::Standard;
                } else if (m_tool == Tool::Highlight) {
                    m_style.ellipse = alternate;
                } else {
                    m_style.filled = alternate;
                    arrange();
                }
                apply();
            });
            m_choices << choice;
        }
        const QList<QPair<QString, QColor>> palette{
            {"红色", QColor("#ef4444")}, {"橙色", QColor("#ff922b")}, {"黄色", QColor("#ffdd38")},
            {"绿色", QColor("#30cf78")}, {"蓝色", QColor("#3297ff")}, {"紫色", QColor("#b685ff")},
            {"白色", Qt::white}, {"黑色", Qt::black}, {"自定义颜色", QColor()}};
        for (const auto& [label, color] : palette) {
            auto* chip = new Chip(label, color, this);
            chip->setObjectName(color.isValid() ? "style_" + color.name().mid(1) : "styleCustom");
            connect(chip, &QToolButton::clicked, this, [this, c = color] {
                if (!c.isValid()) return editColor(true);
                m_style.color = c;
                apply();
            });
            m_chips << chip;
        }
        m_slider = new SnapUi::SettingsSlider(this, SnapUi::SettingsSlider::Appearance::CaptureOverlay);
        m_slider->setObjectName("styleSize");
        m_slider->setFocusPolicy(Qt::NoFocus);
        // 拖动时同步画布、样例和按钮，松开后只提交一次。
        m_slider->installEventFilter(this);
        connect(m_slider, &QSlider::sliderReleased, this, [this] {
            if (!m_dragging) return;
            m_dragging = false;
            applySize(m_slider->sliderPosition());
        });
        connect(m_slider, &QSlider::valueChanged, this, [this](int value) {
            if (m_dragging) {
                emit m_button->sizePreview(value);
                m_button->update();
            } else {
                applySize(value);
            }
            update();
        });

        m_custom = new StyleColorEditor(this);
        connect(m_custom, &StyleColorEditor::cancelled, this, [this] { editColor(false); });
        connect(m_custom, &StyleColorEditor::accepted, this, [this](QColor color) {
            editColor(false);
            m_style.color = color;
            apply();
        });
        m_custom->hide();
        hide();
    }

    void open(Tool tool, Style style)
    {
        m_dragging = false;
        m_tool = tool;
        m_style = style;
        if (choiceOffset())
            for (auto* choice : m_choices) choice->configure(tool);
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
    int displaySize() const { return m_slider->sliderPosition(); }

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
        const int taller = hasColor(m_tool) ? qMax(optionsHeight(false), m_custom->height()) : height();
        const bool fitsBothPages = below + taller <= bounds.bottom() + 1;
        const bool preferBelow = fitsBelow && (fitsBothPages || m_toolbar->y() < taller + 9);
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

    void applySize(int size)
    {
        if (size == m_style.size) return;
        m_style.size = size;
        apply();
    }

    void apply()
    {
        refreshChoices();
        update();
        emit m_button->changed(m_style);
    }

    void refreshChoices()
    {
        for (auto* choice : m_choices) choice->sync(m_style);
        bool preset = false;
        for (auto* chip : m_chips) {
            chip->setChecked(chip->value == m_style.color);
            preset |= chip->isChecked();
        }
        m_chips.last()->setChecked(!preset);
    }

    int choiceOffset() const { return m_tool == Tool::Arrow || m_tool == Tool::Highlight || canFill(m_tool) ? choiceRow : 0; }
    bool solidShape() const { return isAreaShape(m_tool) && m_style.filled; }

    int optionsHeight(bool fill) const
    {
        if (m_tool == Tool::Highlight) return choiceRow + 68;
        const int preview = m_tool == Tool::Text || m_tool == Tool::Number ? 80 :
            m_tool == Tool::Marker || m_tool == Tool::Arrow ? 68 : 48;
        return choiceOffset() + (hasColor(m_tool) ? 68 : 0) + (fill ? 0 : preview + 62);
    }

    void arrange()
    {
        const bool colors = !custom() && hasColor(m_tool);
        const bool size = !custom() && !solidShape();
        for (auto* choice : m_choices) choice->setVisible(!custom() && choiceOffset());
        for (int i = 0; i < m_chips.size(); ++i) {
            m_chips[i]->move(margin + 28 * i, 32 + choiceOffset());
            m_chips[i]->setVisible(colors);
        }
        refreshChoices();
        m_slider->setVisible(size);
        setFixedSize(panelWidth, custom() ? m_custom->height() : optionsHeight(solidShape()));
        m_slider->setGeometry(margin - 7, height() - 36, inner + 14, 28);
        reposition();
        update();
    }

    void hideEvent(QHideEvent* event) override
    {
        const QSignalBlocker block(m_slider);
        m_slider->setSliderDown(false);
        if (m_dragging) {
            m_dragging = false;
            m_slider->setValue(m_style.size);
            emit m_button->sizePreview(m_style.size);
        }
        QWidget::hideEvent(event);
    }

    void keyPressEvent(QKeyEvent* e) override
    {
        // 颜色输入框释放了键盘抓取，将 Esc 交给截图窗口统一取消。
        e->setAccepted(e->key() != Qt::Key_Escape);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        SnapUi::paintPanel(p, rect(), 9, QColor(39, 39, 40), QColor(82, 82, 84));
        if (custom()) return;
        if (hasColor(m_tool)) {
            const QRect header(margin, 8 + choiceOffset(), inner, 22);
            p.setPen(Qt::white);
            p.drawText(header, Qt::AlignVCenter, "颜色");
            p.setPen(QColor("#cccccf"));
            p.drawText(header, Qt::AlignVCenter | Qt::AlignRight, m_style.color.name().toUpper());
        }
        if (solidShape()) return;
        const int y = choiceOffset() + (hasColor(m_tool) ? 68 : 8);
        const int size = m_slider->sliderPosition();
        p.setPen(Qt::white);
        p.drawText(QRect(margin, y, inner, 21), Qt::AlignVCenter, sizeTitle(m_tool));
        p.setPen(accent);
        p.drawText(QRect(margin, y, inner, 21), Qt::AlignRight | Qt::AlignVCenter, sizeText(m_tool, size));
        if (m_tool == Tool::Highlight) return;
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
        if (m_tool == Tool::Arrow) {
            // 按同一长度比较两种箭型。粗箭头整体等比缩放，确保两翼完整可见。
            const Mark arrow{Tool::Arrow, {ink, size, m_style.arrow}, {0, 0}, {300, 0}};
            const auto bounds = arrow.arrowShape(1.).bounds(size);
            const qreal zoom = qMin((area.width() - 8) / bounds.width(), (area.height() - 6) / bounds.height());
            p.translate(QRectF(area).center());
            p.scale(zoom, zoom);
            p.translate(-bounds.center());
            drawArrow(p, arrow, 1.);
            return;
        }
        if (m_tool == Tool::Number) {
            Mark number{Tool::Number, m_style, area.center()};
            number.number = 12;
            number.style.size = size;
            const qreal zoom = qMin(1., (area.height() - 4.) / number.bounds(1.).height());
            p.translate(area.center());
            p.scale(zoom, zoom);
            p.translate(-area.center());
            drawNumber(p, number, 1.);
            return;
        }
        if (m_tool == Tool::Text) {
            p.setPen(ink);
            p.setFont(Mark{m_tool, {ink, size}}.font(1));
            p.drawText(area, Qt::AlignCenter, "示例 Aa");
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
    QList<StyleChoice*> m_choices;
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
    const auto label = sizeTitle(tool) + " " + sizeText(tool, style.size);
    QString hint = hasColor(tool) ? "颜色和" + label : label;
    if (tool == Tool::Highlight) hint = (style.ellipse ? "椭圆高亮 · " : "矩形高亮 · ") + label;
    if (tool == Tool::Arrow) hint = (style.arrow == ArrowStyle::Tapered ? "渐粗箭头 · " : "标准箭头 · ") + label;
    if (tool == Tool::Number) hint = (style.filled ? "填充编号 · " : "空心编号 · ") + label;
    if (isAreaShape(tool)) hint = style.filled ? "填充颜色" : "描边颜色和" + label;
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
    if (m_tool == Tool::Highlight)
        drawHighlightIcon(p, {5, 8, 16, 16}, m_style.ellipse, Qt::white);
    else if (m_tool != Tool::Mosaic)
        SnapUi::paintPanel(p, {8, 8, 16, 16}, 4, m_style.color, QColor(255, 255, 255, 90));
    else {
        for (int i = 0; i < 4; ++i)
            p.fillRect(8 + 8 * (i % 2), 8 + 8 * (i / 2), 8, 8, (i == 0 || i == 3) ? Qt::white : Qt::gray);
    }
    p.setPen(Qt::white);
    const bool filled = isAreaShape(m_tool) && m_style.filled;
    const int size = open ? m_popup->displaySize() : m_style.size;
    if (m_tool == Tool::Highlight) {
        auto font = p.font();
        font.setPixelSize(12);
        p.setFont(font);
        p.drawText(QRect(21, 0, 33, height()), Qt::AlignCenter, sizeText(m_tool, size));
    } else {
        p.drawText(QRect(24, 0, 30, height()), Qt::AlignCenter, filled ? QString("填充") : QString::number(size));
    }
    p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF chevron[] = {{54, 14}, {58, 18}, {62, 14}};
    p.drawPolyline(chevron, 3);
}
} // namespace Capture
