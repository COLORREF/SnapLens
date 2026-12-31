#include "edit_bar.h"
#include "editor.h"
#include "watermark_popup.h"
#include "ui/ela_widgets.h"
#include "ui/theme/theme.h"
#include "ui/widgets/surfaces.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

namespace Capture {

void drawEffectIcon(QPainter& painter, Tool tool, QPointF center, QColor ink)
{
    painter.save();
    painter.translate(center);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(-8, -8, 16, 16), 4, 4);
    if (tool == Tool::Highlight) {
        shape.addEllipse(QPointF(), 4, 4);
        painter.fillPath(shape, ink);
    } else if (tool == Tool::Watermark) {
        painter.setClipPath(shape, Qt::IntersectClip);
        painter.setPen(QPen(ink, 1.6));
        for (int offset = -10; offset <= 10; offset += 5)
            painter.drawLine(QPointF(-8, 8 + offset), QPointF(8, -8 + offset));
    } else {
        painter.setClipPath(shape, Qt::IntersectClip);
        painter.fillRect(-8, -8, 8, 8, ink);
        painter.fillRect(0, 0, 8, 8, ink);
        ink.setAlpha(95);
        painter.fillRect(0, -8, 8, 8, ink);
        painter.fillRect(-8, 0, 8, 8, ink);
    }
    painter.restore();
}

namespace {
using Icon = ElaIconType::IconName;
const QColor accent(131, 211, 252);
bool isEffect(Tool tool)
{
    return tool == Tool::Mosaic || tool == Tool::Highlight || tool == Tool::Watermark;
}
} // namespace

class EditBar::Button final : public QToolButton {
public:
    Button(Icon icon, const QString& hint, QWidget* parent)
        : QToolButton(parent)
    {
        setGlyph(icon, hint);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setFixedSize(32, 32);
    }
    void setGlyph(Icon icon, const QString& hint)
    {
        m_icon = icon;
        setToolTip(hint);
        setAccessibleName(hint);
        update();
    }
    Tool tool() const { return m_tool; }
    void setTool(Tool tool)
    {
        if (m_tool == tool) return;
        m_tool = tool;
        if (!isEffect(tool) && !isBoxTool(tool)) return;
        if (tool == Tool::Watermark) {
            setObjectName("mark_watermark");
            setToolTip("水印（W） · 在选区内平铺文字");
        } else if (tool == Tool::Highlight) {
            setObjectName("mark_highlight");
            setToolTip("高亮（G） · 形状和遮罩不透明度");
        } else if (tool == Tool::Mosaic) {
            setObjectName("mark_mosaic");
            setToolTip("马赛克（M） · 色块大小");
        }
        setAccessibleName(toolTip());
        if (isBoxTool(tool))
            setToolTip(toolTip() + "\n拖动框内或虚线边缘移动，绘制时按住空格平移"
                                  "\n拖动圆形手柄旋转，按住 Shift 每 15° 对齐");
        update();
    }
    void showStyle(bool target, const Style& style)
    {
        const bool hasColor = target && !isEffect(m_tool);
        const QColor ink = hasColor ? style.color : QColor();
        const bool editing = target && !isChecked();
        if (m_ink == ink && m_editing == editing) return;
        m_ink = ink;
        m_editing = editing;
        setAccessibleDescription(editing ? "点击调整选中标注的样式" : QString());
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (isChecked() || m_editing || (isEnabled() && underMouse()))
            SnapUi::paintPanel(p, rect(), 5, isChecked() ? QColor(44, 78, 97) : SnapUi::OverlayColor::hover,
                               isChecked() || m_editing ? QColor(99, 180, 221) : Qt::transparent);
        if (m_ink.isValid()) {
            p.setPen(Qt::NoPen);
            p.setBrush(m_ink);
            p.drawRoundedRect(QRectF(8, 26, 16, 3), 1.5, 1.5);
        }
        p.setPen(!isEnabled() ? QColor(112, 112, 112) : isChecked() ? accent : Qt::white);
        if (isEffect(m_tool)) {
            drawEffectIcon(p, m_tool, {16, 16}, p.pen().color());
        } else if (m_icon != ElaIconType::None) {
            QFont icons("ElaAwesome");
            icons.setPixelSize(16);
            p.setFont(icons);
            p.drawText(rect(), Qt::AlignCenter, QChar(ushort(m_icon)));
        } else {
            p.translate(width() / 2., height() / 2.);
            if (isChecked()) p.rotate(180);
            p.setPen(QPen(p.pen().color(), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF chevron[] = {{-3.5, -1.75}, {0, 1.75}, {3.5, -1.75}};
            p.drawPolyline(chevron, 3);
        }
    }
private:
    Icon m_icon;
    Tool m_tool = Tool::Select;
    bool m_editing = false;
    QColor m_ink;
};

EditBar::EditBar(QWidget* parent) : QWidget(parent)
{
    for (int i = 0; i < int(m_styles.size()); ++i) m_styles[i].size = sizeRange(Tool(i)).initial;
    m_styles[int(Tool::Marker)].color = QColor("#ffdd38");
    auto* rows = new QVBoxLayout(this);
    rows->setContentsMargins(0, 2, 0, 0);
    rows->setSpacing(3);
    rows->addWidget(new SnapUi::Separator(Qt::Horizontal, this, SnapUi::OverlayColor::separator));
    auto* tools = new QHBoxLayout;
    tools->setSpacing(2);
    tools->addStretch();
    struct Def { Tool tool; Icon icon; const char* title; const char* name; };
    const Def defs[] = {
        {Tool::Select, ElaIconType::ArrowPointer, "选择 / 移动（V） · 拖边框移动 · 拖白色手柄缩放", "select"},
        {Tool::Rectangle, ElaIconType::Rectangle, "矩形（R） · 描边或填充，Shift 画正方形", "rectangle"},
        {Tool::Ellipse, ElaIconType::Circle, "椭圆（O） · 描边或填充，Shift 画正圆", "ellipse"},
        {Tool::Line, ElaIconType::Minus, "直线（L） · 拖动端点调整，拖动线身移动，Shift 限制角度", "line"},
        {Tool::Arrow, ElaIconType::ArrowUpRight, "箭头（A） · 拖动端点调整，拖动箭身移动，Shift 限制角度", "arrow"},
        {Tool::Pen, ElaIconType::Pen, "画笔（P）", "pen"},
        {Tool::Marker, ElaIconType::Highlighter, "荧光笔（H）", "marker"},
        {Tool::Text, ElaIconType::T, "文字（T） · 点击输入，拖动边框移动，拖动圆形手柄旋转", "text"},
        {Tool::Number, ElaIconType::Circle1, "自动编号（N） · 点击递增，可选空心或填充", "number"},
        {Tool::Mosaic, ElaIconType::None, "马赛克（M）", "mosaic"}
    };
    for (const auto& def : defs) {
        auto* button = new Button(def.icon, def.title, this);
        button->setObjectName("mark_" + QString::fromLatin1(def.name));
        button->setCheckable(true);
        button->setTool(def.tool);
        if (def.tool == Tool::Mosaic) m_effectButton = button;
        connect(button, &QToolButton::clicked, this, [this, button] {
            activate(button->tool());
            button->setChecked(button->tool() == m_tool);
        });
        tools->addWidget(button);
        m_tools.append(button);
    }
    m_effectArrow = new Button(ElaIconType::None, "选择马赛克、高亮或水印", this);
    m_effectArrow->setObjectName("captureEffectArrow");
    m_effectArrow->setCheckable(true);
    m_effectArrow->setFixedWidth(18);
    tools->addWidget(m_effectArrow);
    tools->addSpacing(4);
    auto* separator = new SnapUi::Separator(Qt::Vertical, this, SnapUi::OverlayColor::separator);
    separator->setFixedHeight(20);
    tools->addWidget(separator);
    tools->addSpacing(4);
    m_delete = new Button(ElaIconType::DeleteLeft, "删除选中的标注（Delete）", this);
    m_clear = new Button(ElaIconType::TrashCan, "清空全部标注（可撤销）", this);
    connect(m_delete, &QToolButton::clicked, this, [this] { emit command(Command::Delete); });
    connect(m_clear, &QToolButton::clicked, this, [this] { emit command(Command::Clear); });
    tools->addWidget(m_delete);
    tools->addWidget(m_clear);
    tools->addStretch();
    rows->addLayout(tools);
}

void EditBar::addControls(QHBoxLayout* row)
{
    m_toggle = new Button(ElaIconType::Plus, {}, parentWidget());
    m_toggle->setObjectName("editCapture");
    m_toggle->setCheckable(true);
    connect(m_toggle, &QToolButton::toggled, this, [this](bool expanded) {
        m_toggle->setGlyph(expanded ? ElaIconType::Minus : ElaIconType::Plus,
                           expanded ? "收起标注工具（E）" : "展开标注工具（E）");
        setVisible(expanded);
    });
    m_toggle->setChecked(true);
    m_undo = new Button(ElaIconType::ArrowRotateLeft, "撤销（Ctrl+Z）", parentWidget());
    m_redo = new Button(ElaIconType::ArrowRotateRight, "重做（Ctrl+Y）", parentWidget());
    m_undo->setEnabled(false);
    m_redo->setEnabled(false);
    connect(m_toggle, &QToolButton::clicked, this, [this] { select(Tool::Select); });
    connect(m_undo, &QToolButton::clicked, this, [this] { emit command(Command::Undo); });
    connect(m_redo, &QToolButton::clicked, this, [this] { emit command(Command::Redo); });
    row->addWidget(m_toggle);
    row->addWidget(m_undo);
    row->addWidget(m_redo);
}

void EditBar::select(Tool tool)
{
    dismissStyle();
    m_tool = tool;
    if (isEffect(tool)) m_effectButton->setTool(tool);
    if (tool != Tool::Select) m_toggle->setChecked(true);
    emit toolChanged();
    if (tool == Tool::Watermark && parentWidget()->parentWidget()) openWatermark();
}

void EditBar::activate(Tool tool)
{
    if (tool == Tool::Watermark && m_watermarkPopup && m_watermarkPopup->dismiss()) return;
    if (tool == Tool::Select || tool == Tool::Watermark) return select(tool);
    // 在选择模式下点击已选标注对应的图标，保留选择，仅编辑该标注的样式。
    if (tool == m_properties && m_popup && m_popup->dismiss()) return;
    if (tool != m_properties) select(tool);
    if (!parentWidget()->parentWidget()) return;
    emit styleOpening();
    if (!m_popup) {
        m_popup = new StylePopup(parentWidget());
        connect(m_popup, &StylePopup::changed, this, &EditBar::apply);
        connect(m_popup, &StylePopup::sizePreview, this, &EditBar::sizePreview);
        connect(m_popup, &StylePopup::anglePreview, this, &EditBar::anglePreview);
    }
    for (auto* button : m_tools) {
        if (button->tool() == tool) {
            m_popup->open(button, tool, m_current, m_selection);
            break;
        }
    }
}

void EditBar::openWatermark()
{
    emit styleOpening();
    if (!m_watermarkPopup) {
        m_watermarkPopup = new WatermarkPopup(parentWidget());
        connect(m_watermarkPopup, &WatermarkPopup::previewed, this, &EditBar::watermarkPreviewed);
        // 水印作用于整个选区，结束编辑后回到选择模式，保留效果按钮供再次编辑。
        connect(m_watermarkPopup, &WatermarkPopup::accepted, this, [this](Watermark value) {
            m_tool = Tool::Select;
            emit watermarkAccepted(value);
        });
        connect(m_watermarkPopup, &WatermarkPopup::removed, this, [this] {
            m_tool = Tool::Select;
            emit watermarkRemoved();
        });
        connect(m_watermarkPopup, &WatermarkPopup::cancelled, this, [this] {
            m_tool = Tool::Select;
            emit watermarkCancelled();
        });
    }
    m_watermarkPopup->open(m_effectButton, m_watermark.value_or(Watermark{}), m_watermark.has_value(), m_selection);
}

bool EditBar::dismissStyle()
{
    return (m_watermarkPopup && m_watermarkPopup->dismiss()) || (m_popup && m_popup->dismiss());
}

bool EditBar::cancelCustom()
{
    return (m_watermarkPopup && m_watermarkPopup->cancelCustom()) || (m_popup && m_popup->cancelCustom());
}

bool EditBar::handleStyleKey(QKeyEvent* event)
{
    if (m_watermarkPopup && m_watermarkPopup->isVisible()) return m_watermarkPopup->handleKey(event);
    return m_popup && m_popup->isVisible() && m_popup->handleKey(event);
}

void EditBar::positionStyle(const QRect& selection)
{
    m_selection = selection;
    if (m_popup && m_popup->isVisible()) m_popup->reposition();
    if (m_watermarkPopup && m_watermarkPopup->isVisible()) m_watermarkPopup->reposition();
}

Tool EditBar::effect() const { return m_effectButton->tool(); }
bool EditBar::expanded() const { return m_toggle->isChecked(); }
void EditBar::toggle() { m_toggle->click(); }

void EditBar::apply(Style style)
{
    m_current = style;
    m_styles[int(m_properties)] = style;
    emit styleChanged(style);
}

void EditBar::sync(const Editor& editor)
{
    m_undo->setEnabled(editor.canUndo());
    m_redo->setEnabled(editor.canRedo());
    m_delete->setEnabled(editor.selected());
    if (const auto* value = editor.watermark()) m_watermark = *value;
    else m_watermark.reset();
    m_clear->setEnabled(!editor.marks().isEmpty() || m_watermark.has_value());
    const int opacity = editor.highlightOpacity();
    if (opacity >= 0) m_styles[int(Tool::Highlight)].size = opacity;
    m_properties = editor.selected() ? editor.selected()->tool : m_tool;
    m_current = editor.selected() ? editor.selected()->style : style();
    if (isEffect(m_properties))
        m_effectButton->setTool(m_properties);
    for (auto* button : m_tools) {
        button->setChecked(button->tool() == m_tool);
        button->showStyle(m_properties != Tool::Select && button->tool() == m_properties, m_current);
    }
    emit layoutChanged();
}

} // namespace Capture
