#include "edit_bar.h"
#include "ui/ela_widgets.h"
#include "ui/theme/theme.h"
#include "ui/widgets/surfaces.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

namespace Capture {
namespace {
using Icon = ElaIconType::IconName;
const QColor accent(131, 211, 252);

class Button final : public QToolButton {
public:
    Button(Icon icon, const QString& hint, QWidget* parent, const QString& label = {})
        : QToolButton(parent), m_icon(icon)
    {
        setToolTip(hint);
        setAccessibleName(hint);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setText(label);
        setFixedSize(label.isEmpty() ? 32 : 40 + fontMetrics().horizontalAdvance(label), 32);
    }
    QColor swatch;
    int weight = 0;
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto center = QRectF(rect()).center();
        if (swatch.isValid()) {
            p.setBrush(swatch);
            p.setPen(QColor(255, 255, 255, 110));
            p.drawEllipse(center, 8, 8);
            if (isChecked() || underMouse()) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(isChecked() ? accent : Qt::white, 1.5));
                p.drawEllipse(center, 11, 11);
            }
            return;
        }
        if (isChecked() || (isEnabled() && underMouse()))
            SnapUi::paintPanel(p, rect(), 5, isChecked() ? QColor(44, 78, 97) : SnapUi::OverlayColor::hover,
                               isChecked() ? QColor(99, 180, 221) : Qt::transparent);
        p.setPen(!isEnabled() ? QColor(112, 112, 112) : isChecked() ? accent : Qt::white);
        if (weight) {
            p.setBrush(p.pen().color());
            p.setPen(Qt::NoPen);
            p.drawEllipse(center, weight, weight);
        } else if (m_icon != ElaIconType::None) {
            QFont icons("ElaAwesome");
            icons.setPixelSize(16);
            p.setFont(icons);
            p.drawText(QRect(0, 0, 32, height()), Qt::AlignCenter, QChar(ushort(m_icon)));
            if (!text().isEmpty()) {
                p.setFont(font());
                p.drawText(rect().adjusted(30, 0, -7, 0), Qt::AlignCenter, text());
            }
        } else p.drawText(rect(), Qt::AlignCenter, text());
    }
private:
    Icon m_icon;
};

QLabel* note(QWidget* parent, const QString& text)
{
    auto* label = new QLabel(text, parent);
    auto palette = label->palette();
    palette.setColor(QPalette::WindowText, QColor(212, 215, 220));
    label->setPalette(palette);
    QFont font = label->font();
    font.setPixelSize(12);
    label->setFont(font);
    label->setAlignment(Qt::AlignCenter);
    label->setFixedHeight(24);
    return label;
}
} // namespace

EditBar::EditBar(QWidget* parent) : QWidget(parent)
{
    m_styles[int(Tool::Marker)] = {QColor("#ffdd38"), 2};
    m_styles[int(Tool::Cover)] = {Qt::black, 1};
    auto* root = new QVBoxLayout(this);
    root->setSpacing(2);
    root->setContentsMargins(0, 0, 0, 0);
    m_rows = new QWidget(this);
    auto* rows = new QVBoxLayout(m_rows);
    rows->setContentsMargins(0, 2, 0, 0);
    rows->setSpacing(3);
    rows->addWidget(new SnapUi::Separator(Qt::Horizontal, m_rows, SnapUi::OverlayColor::separator));
    auto* tools = new QHBoxLayout;
    tools->setSpacing(2);
    tools->addStretch();
    struct Def { Tool tool; Icon icon; const char* title; const char* name; };
    const Def defs[] = {
        {Tool::Select, ElaIconType::ArrowPointer, "选择 / 移动（V）", "select"},
        {Tool::Rectangle, ElaIconType::Rectangle, "矩形（R） · 按住 Shift 画正方形", "rectangle"},
        {Tool::Ellipse, ElaIconType::Circle, "椭圆（O） · 按住 Shift 画正圆", "ellipse"},
        {Tool::Line, ElaIconType::Minus, "直线（L） · 按住 Shift 限制角度", "line"},
        {Tool::Arrow, ElaIconType::ArrowUpRight, "箭头（A） · 按住 Shift 限制角度", "arrow"},
        {Tool::Pen, ElaIconType::Pen, "画笔（P）", "pen"},
        {Tool::Marker, ElaIconType::Highlighter, "荧光笔（H）", "marker"},
        {Tool::Text, ElaIconType::T, "文字（T） · 点击输入", "text"},
        {Tool::Number, ElaIconType::Circle1, "自动编号（N）", "number"},
        {Tool::Mosaic, ElaIconType::Grid4, "马赛克（M） · 敏感内容请用实色遮挡", "mosaic"},
        {Tool::Cover, ElaIconType::SquareFull, "实色遮挡（B） · 完全覆盖选定区域", "cover"}
    };
    for (const auto& def : defs) {
        auto* button = new Button(def.icon, def.title, m_rows);
        button->setObjectName("mark_" + QString::fromLatin1(def.name));
        button->setCheckable(true);
        connect(button, &QToolButton::clicked, this, [this, tool = def.tool] { select(tool); });
        tools->addWidget(button);
        m_tools.append(button);
    }
    tools->addSpacing(6);
    m_delete = new Button(ElaIconType::DeleteLeft, "删除选中的标注（Delete）", m_rows);
    m_clear = new Button(ElaIconType::TrashCan, "清空全部标注（可撤销）", m_rows);
    connect(m_delete, &QToolButton::clicked, this, [this] { emit command(Command::Delete); });
    connect(m_clear, &QToolButton::clicked, this, [this] { emit command(Command::Clear); });
    tools->addWidget(m_delete);
    tools->addWidget(m_clear);
    tools->addStretch();
    rows->addLayout(tools);

    auto* options = new QHBoxLayout;
    options->setSpacing(2);
    options->addStretch();
    m_hint = note(m_rows, "拖动标注或选区 · 双击文字编辑 · 方向键微调 · Delete 删除");
    options->addWidget(m_hint);
    const QList<QPair<QString, QColor>> colors{
        {"红色", QColor("#ef4444")}, {"橙色", QColor("#ff922b")}, {"黄色", QColor("#ffdd38")},
        {"绿色", QColor("#30cf78")}, {"蓝色", QColor("#3297ff")}, {"紫色", QColor("#b685ff")},
        {"白色", Qt::white}, {"黑色", Qt::black}};
    for (const auto& [name, color] : colors) {
        auto* button = new Button(ElaIconType::None, name, m_rows);
        button->setFixedSize(26, 28);
        button->swatch = color;
        button->setCheckable(true);
        connect(button, &QToolButton::clicked, this, [this, value = color] { apply({value, m_current.size}); });
        m_colors << button;
        options->addWidget(button);
    }
    options->addSpacing(8);
    for (int i = 0; i < 4; ++i) {
        auto* button = new Button(ElaIconType::None, {}, m_rows);
        button->setFixedSize(34, 28);
        button->setCheckable(true);
        connect(button, &QToolButton::clicked, this, [this, i] { apply({m_current.color, i}); });
        m_sizes << button;
        options->addWidget(button);
    }
    options->addStretch();
    rows->addLayout(options);
    root->addWidget(m_rows);
    m_rows->hide();
    m_note = note(this, "OCR 和翻译仅保留遮挡 · 敏感信息请用实色遮挡");
    root->addWidget(m_note);
    m_note->hide();
    hide();
}

void EditBar::addControls(QHBoxLayout* row)
{
    m_toggle = new Button(ElaIconType::PenToSquare, "展开或收起标注工具（E）", parentWidget(), "标注");
    m_toggle->setObjectName("editCapture");
    m_toggle->setCheckable(true);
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
    m_tool = tool;
    if (tool != Tool::Select) m_toggle->setChecked(true);
    emit toolChanged();
}

bool EditBar::expanded() const { return m_toggle->isChecked(); }
void EditBar::toggle() { m_toggle->click(); }

bool EditBar::collapse()
{
    if (!expanded()) return false;
    m_toggle->click();
    return true;
}

void EditBar::apply(Style style)
{
    m_styles[int(m_properties)] = style;
    m_current = style;
    emit styleChanged(style);
}

void EditBar::sync(const Editor& editor)
{
    m_undo->setEnabled(editor.canUndo());
    m_redo->setEnabled(editor.canRedo());
    m_delete->setEnabled(editor.selected());
    m_clear->setEnabled(!editor.marks().isEmpty());
    m_properties = editor.selected() ? editor.selected()->tool : m_tool;
    m_current = editor.selected() ? editor.selected()->style : style();
    m_rows->setVisible(expanded());
    m_note->setVisible(editor.hasPrivacy());
    setVisible(expanded() || editor.hasPrivacy());
    refresh();
}

void EditBar::refresh()
{
    for (int i = 0; i < m_tools.size(); ++i) m_tools[i]->setChecked(i == int(m_tool));
    const bool select = m_properties == Tool::Select;
    const bool mosaic = m_properties == Tool::Mosaic;
    m_hint->setVisible(select || mosaic);
    m_hint->setText(mosaic ? "马赛克块大小" : "拖动标注或选区 · 双击文字编辑 · 方向键微调 · Delete 删除");
    for (auto* item : m_colors) {
        item->setVisible(!select && !mosaic);
        item->setChecked(static_cast<Button*>(item)->swatch == m_current.color);
    }
    for (int i = 0; i < m_sizes.size(); ++i) {
        auto* button = static_cast<Button*>(m_sizes[i]);
        button->setVisible(!select && m_properties != Tool::Cover);
        button->setChecked(m_current.size == i);
        const int value = Mark{m_properties, Style{m_current.color, i}}.width(1);
        const QString hint = QString("%1 px").arg(value);
        button->setAccessibleName(hint);
        button->setToolTip(hint);
        const bool numeric = mosaic || m_properties == Tool::Text || m_properties == Tool::Number;
        button->weight = numeric ? 0 : 2 + i * 1.6;
        button->setText(numeric ? QString::number(value) : QString());
        button->update();
    }
    emit layoutChanged();
}

} // namespace Capture
