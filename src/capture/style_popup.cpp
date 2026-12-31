#include "style_popup.h"
#include "style_color_editor.h"
#include "rendering/annotations.h"
#include "ui/theme/theme.h"
#include "ui/widgets/settings_slider.h"
#include "ui/widgets/surfaces.h"

#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QToolButton>

namespace Capture {
namespace {
const QColor accent(131, 211, 252);
constexpr int panelWidth = 280;
constexpr int margin = 14;
constexpr int inner = panelWidth - 2 * margin;
constexpr int choiceRow = 44;
constexpr int angleRow = 54;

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

} // namespace

class StylePopup::StyleChoice final : public QToolButton {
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

StylePopup::StylePopup(QWidget* toolbar)
    : QWidget(toolbar->parentWidget()), m_toolbar(toolbar)
{
    setObjectName("captureStylePopup");
    connect(toolbar, &QObject::destroyed, this, &QObject::deleteLater);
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
    m_colors = new ColorSwatches(this, "style");
    connect(m_colors, &ColorSwatches::customRequested, this, [this] { editColor(true); });
    connect(m_colors, &ColorSwatches::picked, this, [this](QColor color) {
        m_style.color = color;
        apply();
    });
    m_slider = new SnapUi::SettingsSlider(this, SnapUi::SettingsSlider::Appearance::CaptureOverlay);
    m_slider->setObjectName("styleSize");
    m_angle = new SnapUi::SettingsSlider(this, SnapUi::SettingsSlider::Appearance::CaptureOverlay);
    m_angle->setObjectName("styleAngle");
    m_angle->setAccessibleName("旋转角度");
    m_angle->setRange(-180, 180);
    m_angle->setSingleStep(1);
    // 拖动时同步画布和样例，松开后只提交一次。
    for (auto* slider : {m_slider, m_angle}) {
        slider->setFocusPolicy(Qt::NoFocus);
        slider->installEventFilter(this);
        connect(slider, &QSlider::sliderReleased, this, [this, slider] {
            if (m_dragging != slider) return;
            m_dragging = nullptr;
            adjustSlider(slider, slider->sliderPosition());
        });
        connect(slider, &QSlider::valueChanged, this, [this, slider](int value) {
            adjustSlider(slider, value);
        });
    }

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

void StylePopup::open(QWidget* anchor, Tool tool, Style style, const QRect& selection)
{
    m_anchor = anchor;
    m_preferAbove = m_toolbar->geometry().bottom() < selection.top();
    m_dragging = nullptr;
    m_tool = tool;
    m_style = style;
    if (choiceOffset())
        for (auto* choice : m_choices) choice->configure(tool);
    const auto range = sizeRange(tool);
    const QSignalBlocker block(m_slider);
    const QSignalBlocker blockAngle(m_angle);
    m_slider->setRange(range.minimum, range.maximum);
    m_slider->setValue(style.size);
    m_slider->setAccessibleName(sizeTitle(tool));
    m_angle->setValue(style.angle);
    arrange();
    show();
    raise();
}

bool StylePopup::custom() const { return !m_custom->isHidden(); }

void StylePopup::editColor(bool on)
{
    if (on == custom()) return;
    if (on) m_previousFocus = parentWidget()->focusWidget();
    m_custom->setVisible(on);
    arrange();
    if (on) {
        m_restoreGrab = keyboardGrabber() == parentWidget();
        if (m_restoreGrab) parentWidget()->releaseKeyboard();
        m_custom->begin(m_style.color);
    } else {
        if (m_previousFocus && m_previousFocus->isVisible()) m_previousFocus->setFocus();
        else parentWidget()->setFocus();
        m_previousFocus.clear();
        if (m_restoreGrab && parentWidget()->isVisible()) parentWidget()->grabKeyboard();
        m_restoreGrab = false;
    }
}

void StylePopup::reposition()
{
    const auto bounds = parentWidget()->rect().adjusted(4, 4, -4, -4);
    const int below = m_toolbar->geometry().bottom() + 6;
    const int above = m_toolbar->y() - 5;
    const int spaceBelow = bounds.bottom() + 1 - below;
    const int spaceAbove = above - bounds.top();
    // 优先在背向选区的一侧弹出。允许缩短可缩放的样例，不压缩按钮和滑杆。
    const int preferred = m_preferAbove ? spaceAbove : spaceBelow;
    const int required = qMax(optionsHeight(false, preferred), hasColor(m_tool) ? m_custom->height() : 0);
    const bool useAbove = required <= preferred ? m_preferAbove : spaceAbove > spaceBelow;
    const int space = useAbove ? spaceAbove : spaceBelow;
    setFixedSize(panelWidth, custom() ? m_custom->height() : optionsHeight(solidShape(), space));
    const int bottomRow = height() - 36;
    m_slider->setGeometry(margin - 7, bottomRow - (m_tool == Tool::Text ? angleRow : 0), inner + 14, 28);
    m_angle->setGeometry(margin - 7, bottomRow, inner + 14, 28);
    const auto center = m_anchor->mapTo(parentWidget(), m_anchor->rect().center());
    const int x = qBound(bounds.left(), center.x() - width() / 2, qMax(bounds.left(), bounds.right() + 1 - width()));
    const int maxY = qMax(bounds.top(), bounds.bottom() + 1 - height());
    move(x, qBound(bounds.top(), useAbove ? above - height() : below, maxY));
    raise();
}

bool StylePopup::handleKey(QKeyEvent* event)
{
    if (custom()) return true;
    const int key = event->key();
    if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
        dismiss();
        return true;
    }
    if (key == Qt::Key_Right || key == Qt::Key_Up || key == Qt::Key_Left || key == Qt::Key_Down) {
        auto* slider = m_angle->isVisible() && m_angle->underMouse() ? m_angle : m_slider;
        if (slider->isVisible()) {
            const int delta = event->modifiers().testFlag(Qt::ShiftModifier) ? 5 : 1;
            slider->setValue(slider->value() + (key == Qt::Key_Right || key == Qt::Key_Up ? delta : -delta));
        }
        return true;
    }
    return false;
}

bool StylePopup::eventFilter(QObject* watched, QEvent* event)
{
    // 点击轨道时 QSlider 会在 sliderPressed 前先更改数值，按下起就合并这次拖动。
    if ((watched == m_slider || watched == m_angle) && event->type() == QEvent::MouseButtonPress
        && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton)
        m_dragging = static_cast<QSlider*>(watched);
    return QWidget::eventFilter(watched, event);
}

void StylePopup::adjustSlider(QSlider* slider, int value)
{
    if (m_dragging == slider) {
        if (slider == m_angle) emit anglePreview(value);
        else emit sizePreview(value);
        update();
        return;
    }
    int& current = slider == m_angle ? m_style.angle : m_style.size;
    if (current == value) return;
    current = value;
    apply();
}

void StylePopup::apply()
{
    refreshChoices();
    update();
    emit changed(m_style);
}

void StylePopup::refreshChoices()
{
    for (auto* choice : m_choices) choice->sync(m_style);
    m_colors->setColor(m_style.color);
}

int StylePopup::choiceOffset() const { return m_tool == Tool::Arrow || m_tool == Tool::Highlight || canFill(m_tool) ? choiceRow : 0; }
bool StylePopup::solidShape() const { return isAreaShape(m_tool) && m_style.filled; }

int StylePopup::optionsHeight(bool fill, int available) const
{
    if (m_tool == Tool::Highlight) return choiceRow + 68;
    const int header = choiceOffset() + (hasColor(m_tool) ? 68 : 0);
    if (fill) return header;
    const int controls = 62 + (m_tool == Tool::Text ? angleRow : 0);
    int preview = m_tool == Tool::Text || m_tool == Tool::Number ? 80 :
        m_tool == Tool::Marker || m_tool == Tool::Arrow ? 68 : 48;
    if (m_tool == Tool::Arrow || m_tool == Tool::Number || m_tool == Tool::Text)
        preview = qBound(40, available - header - controls, preview);
    return header + preview + controls;
}

void StylePopup::arrange()
{
    const bool colors = !custom() && hasColor(m_tool);
    const bool size = !custom() && !solidShape();
    for (auto* choice : m_choices) choice->setVisible(!custom() && choiceOffset());
    m_colors->move(margin, 32 + choiceOffset());
    m_colors->setVisible(colors);
    refreshChoices();
    m_slider->setVisible(size);
    m_angle->setVisible(!custom() && m_tool == Tool::Text);
    reposition();
    update();
}

void StylePopup::hideEvent(QHideEvent* event)
{
    if (m_dragging) {
        auto* slider = m_dragging;
        m_dragging = nullptr;
        const QSignalBlocker block(slider);
        slider->setSliderDown(false);
        slider->setValue(slider == m_angle ? m_style.angle : m_style.size);
        if (slider == m_angle) emit anglePreview(m_style.angle);
        else emit sizePreview(m_style.size);
    }
    QWidget::hideEvent(event);
}

void StylePopup::keyPressEvent(QKeyEvent* e)
{
    // 颜色输入框释放了键盘抓取，将 Esc 交给截图窗口统一取消。
    e->setAccepted(e->key() != Qt::Key_Escape);
}

void StylePopup::paintEvent(QPaintEvent*)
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
    if (m_tool == Tool::Text) {
        const QRect label(margin, m_angle->y() - 22, inner, 21);
        p.setPen(Qt::white);
        p.drawText(label, Qt::AlignVCenter, "旋转角度");
        p.setPen(accent);
        p.drawText(label, Qt::AlignRight | Qt::AlignVCenter, QString::number(m_angle->sliderPosition()) + "°");
    }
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
        const QString sample = QStringLiteral("示例 Aa");
        const auto inkBounds = QFontMetricsF(p.font()).boundingRect(sample);
        const int angle = m_angle->sliderPosition();
        const auto bounds = QTransform().rotate(angle).mapRect(inkBounds);
        const qreal zoom = qMin(1., qMin((area.width() - 6.) / bounds.width(), (area.height() - 4.) / bounds.height()));
        p.translate(QRectF(area).center());
        p.rotate(angle);
        p.scale(zoom, zoom);
        p.drawText(-inkBounds.center(), sample);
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

bool StylePopup::dismiss()
{
    if (!isVisible()) return false;
    cancelCustom();
    hide();
    return true;
}

bool StylePopup::cancelCustom()
{
    if (!isVisible() || !custom()) return false;
    editColor(false);
    return true;
}

} // namespace Capture
