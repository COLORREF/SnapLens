#include "watermark_popup.h"
#include "style_color_editor.h"
#include "ui/widgets/surfaces.h"
#include "ui/widgets/wheel_steps.h"

#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QSignalBlocker>
#include <QSpinBox>

namespace Capture {
namespace {
const QColor accent(131, 211, 252);
constexpr int margin = 14;
constexpr int inner = 280;
constexpr int panelHeight = 220;
constexpr int actionTop = panelHeight - 42;
constexpr int columnWidth = (inner - 16) / 2;
constexpr int inputWidth = 72;

constexpr struct {
    const char* name;
    const char* label;
    const char* unit;
    SizeRange range;
    int Watermark::* field;
} controls[] = {
    {"watermarkFontSize", "字号", " px", Watermark::FontSize, &Watermark::fontSize},
    {"watermarkOpacity", "不透明度", "%", Watermark::Opacity, &Watermark::opacity},
    {"watermarkAngle", "旋转角度", "°", Watermark::Angle, &Watermark::angle},
    {"watermarkSpacing", "间距", " px", Watermark::Spacing, &Watermark::spacing}
};

class WatermarkInput final : public QSpinBox
{
public:
    explicit WatermarkInput(QWidget* parent) : QSpinBox(parent)
    {
        setButtonSymbols(QAbstractSpinBox::NoButtons);
        setFrame(false);
        setAlignment(Qt::AlignCenter);
        setFocusPolicy(Qt::StrongFocus);
        setContextMenuPolicy(Qt::NoContextMenu);
        setAttribute(Qt::WA_Hover);
        auto colors = palette();
        colors.setColor(QPalette::Base, Qt::transparent);
        colors.setColor(QPalette::Text, accent);
        colors.setColor(QPalette::Highlight, accent);
        colors.setColor(QPalette::HighlightedText, QColor(16, 41, 56));
        setPalette(colors);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        SnapUi::paintPanel(p, rect(), 5, QColor("#414141"),
                           hasFocus() ? accent : underMouse() ? QColor("#949494") : QColor("#646466"));
    }

    void wheelEvent(QWheelEvent* event) override
    {
        if (const int steps = m_wheel.consume(*event)) {
            stepBy(steps);
            // stepBy 会自动选中数字，悬停滚动时不要留下多个选中态。
            if (!hasFocus()) lineEdit()->deselect();
        }
        event->accept();
    }

    void focusOutEvent(QFocusEvent* event) override
    {
        QSpinBox::focusOutEvent(event);
        lineEdit()->deselect();
    }

    void hideEvent(QHideEvent* event) override
    {
        m_wheel.reset();
        QSpinBox::hideEvent(event);
        lineEdit()->deselect();
    }

private:
    SnapUi::WheelSteps m_wheel;
};
} // namespace

WatermarkPopup::WatermarkPopup(QWidget* toolbar)
    : QWidget(toolbar->parentWidget()), m_toolbar(toolbar)
{
    setObjectName("captureWatermarkPopup");
    connect(toolbar, &QObject::destroyed, this, &QObject::deleteLater);
    setAttribute(Qt::WA_NoMousePropagation);
    setCursor(Qt::ArrowCursor);
    QFont font;
    font.setFamilies({"Segoe UI", "Microsoft YaHei UI"});
    font.setPixelSize(13);
    setFont(font);

    m_options = new QWidget(this);
    m_options->setFixedSize(inner + 2 * margin, panelHeight);
    m_text = new QLineEdit(m_options);
    m_text->setObjectName("watermarkText");
    m_text->setAccessibleName("水印文字");
    m_text->setPlaceholderText("输入水印文字");
    m_text->setMaxLength(Watermark::MaxTextLength);
    m_text->setContextMenuPolicy(Qt::NoContextMenu);
    m_text->setFrame(false);
    m_text->setGeometry(margin + 7, 36, inner - 14, 24);
    auto pal = m_text->palette();
    pal.setColor(QPalette::Base, QColor("#414141"));
    pal.setColor(QPalette::Text, Qt::white);
    pal.setColor(QPalette::PlaceholderText, QColor("#b9b9bd"));
    pal.setColor(QPalette::Highlight, accent);
    pal.setColor(QPalette::HighlightedText, QColor(16, 41, 56));
    m_text->setPalette(pal);
    connect(m_text, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_value.text = text;
        preview();
    });

    m_colors = new ColorSwatches(m_options, "watermark", true);
    m_colors->move(margin, 69);
    m_custom = new StyleColorEditor(this);
    m_custom->hide();
    auto pick = [this](QColor color) {
        m_value.color = color;
        editColor(false);
        preview();
    };
    connect(m_colors, &ColorSwatches::picked, this, pick);
    connect(m_colors, &ColorSwatches::customRequested, this, [this] { editColor(true); });
    connect(m_custom, &StyleColorEditor::accepted, this, pick);
    connect(m_custom, &StyleColorEditor::cancelled, this, [this] { editColor(false); });

    for (const auto& control : controls) {
        const int index = int(m_inputs.size());
        const int left = margin + (index % 2) * (columnWidth + 16);
        auto* input = new WatermarkInput(m_options);
        input->setObjectName(control.name);
        input->setAccessibleName(control.label);
        input->setRange(control.range.minimum, control.range.maximum);
        input->setSuffix(control.unit);
        input->setGeometry(left + columnWidth - inputWidth, 105 + 34 * (index / 2), inputWidth, 28);
        connect(input, &QSpinBox::valueChanged, this, [this, field = control.field](int value) {
            m_value.*field = value;
            preview();
        });
        m_inputs << input;
    }

    m_remove = new PanelAction("移除水印", false, m_options);
    m_remove->setObjectName("watermarkRemove");
    m_remove->setGeometry(margin, actionTop, 82, 30);
    auto* cancel = new PanelAction("取消", false, m_options);
    cancel->setObjectName("watermarkCancel");
    cancel->setGeometry(154, actionTop, 66, 30);
    m_accept = new PanelAction("确定", true, m_options);
    m_accept->setObjectName("watermarkAccept");
    m_accept->setGeometry(228, actionTop, 66, 30);
    connect(m_remove, &QToolButton::clicked, this, [this] { hide(); emit removed(); });
    connect(cancel, &QToolButton::clicked, this, [this] { hide(); emit cancelled(); });
    connect(m_accept, &QToolButton::clicked, this, &WatermarkPopup::dismiss);
    connect(m_text, &QLineEdit::returnPressed, m_accept, &QToolButton::click);
    for (auto* input : m_inputs)
        connect(input, &QSpinBox::returnPressed, m_accept, &QToolButton::click);
    hide();
}

void WatermarkPopup::open(QWidget* anchor, const Watermark& value, bool existing, const QRect& selection)
{
    m_anchor = anchor;
    m_preferAbove = m_toolbar->geometry().bottom() < selection.top();
    m_value = value;
    m_options->show();
    m_custom->hide();
    m_remove->setVisible(existing);
    {
        const QSignalBlocker block(m_text);
        m_text->setText(value.text);
    }
    for (int i = 0; i < m_inputs.size(); ++i) {
        const QSignalBlocker block(m_inputs[i]);
        m_inputs[i]->setValue(value.*controls[i].field);
    }
    reposition();
    m_restoreGrab = keyboardGrabber() == parentWidget();
    if (m_restoreGrab) parentWidget()->releaseKeyboard();
    show();
    m_text->setFocus();
    if (!existing) m_text->selectAll();
    preview();
}

void WatermarkPopup::preview()
{
    m_colors->setColor(m_value.color);
    m_accept->setEnabled(!m_value.text.trimmed().isEmpty());
    update();
    emit previewed(m_value);
}

void WatermarkPopup::reposition()
{
    setFixedSize(m_custom->isHidden() ? m_options->size() : m_custom->size());
    const auto bounds = parentWidget()->rect().adjusted(4, 4, -4, -4);
    const int below = m_toolbar->geometry().bottom() + 6;
    const int above = m_toolbar->y() - 5;
    const int spaceBelow = bounds.bottom() + 1 - below;
    const int spaceAbove = above - bounds.top();
    const bool useAbove = (m_preferAbove ? spaceAbove : spaceBelow) >= panelHeight
        ? m_preferAbove : spaceAbove > spaceBelow;
    const auto center = m_anchor->mapTo(parentWidget(), m_anchor->rect().center());
    const int x = qBound(bounds.left(), center.x() - width() / 2, qMax(bounds.left(), bounds.right() + 1 - width()));
    const int y = qBound(bounds.top(), useAbove ? above - height() : below, qMax(bounds.top(), bounds.bottom() + 1 - height()));
    move(x, y);
    raise();
}

void WatermarkPopup::editColor(bool on)
{
    if (on == !m_custom->isHidden()) return;
    m_options->setVisible(!on);
    m_custom->setVisible(on);
    reposition();
    if (on) {
        m_custom->begin(m_value.color);
    } else {
        m_colors->setColor(m_value.color);
        m_text->setFocus();
    }
    update();
}

bool WatermarkPopup::cancelCustom()
{
    if (!isVisible() || m_custom->isHidden()) return false;
    editColor(false);
    return true;
}

bool WatermarkPopup::dismiss()
{
    if (!isVisible()) return false;
    hide();
    if (m_accept->isEnabled()) emit accepted(m_value);
    else emit cancelled();
    return true;
}

void WatermarkPopup::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    if (parentWidget()->isVisible()) {
        parentWidget()->setFocus();
        if (m_restoreGrab) parentWidget()->grabKeyboard();
    }
    m_restoreGrab = false;
}

bool WatermarkPopup::handleKey(QKeyEvent* event)
{
    if (!isVisible() || event->key() == Qt::Key_Escape) return false;
    if (m_custom->isHidden() && !event->isAutoRepeat()
        && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter))
        m_accept->click();
    return true;
}

void WatermarkPopup::keyPressEvent(QKeyEvent* event)
{
    // 输入框自行处理回车。只让 Esc 传回截图窗口，避免编辑水印时触发截图快捷键。
    event->setAccepted(event->key() != Qt::Key_Escape);
}

void WatermarkPopup::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    SnapUi::paintPanel(p, rect(), 9, QColor(39, 39, 40), QColor(82, 82, 84));
    if (!m_custom->isHidden()) return;
    const QRect header(margin, 8, inner, 22);
    p.setPen(Qt::white);
    p.drawText(header, Qt::AlignVCenter, "水印文字");
    p.setPen(QColor("#cccccf"));
    p.drawText(header, Qt::AlignRight | Qt::AlignVCenter,
               QString("%1 / %2").arg(m_value.text.size()).arg(Watermark::MaxTextLength));
    SnapUi::paintPanel(p, {margin, 33, inner, 30}, 5, QColor("#414141"), m_text->hasFocus() ? accent : QColor("#646466"));
    p.setPen(Qt::white);
    for (int i = 0; i < m_inputs.size(); ++i) {
        const auto box = m_inputs[i]->geometry();
        const auto label = QRect(box.right() + 1 - columnWidth, box.y(), columnWidth - inputWidth, box.height());
        p.drawText(label, Qt::AlignLeft | Qt::AlignVCenter, controls[i].label);
    }
}

} // namespace Capture
