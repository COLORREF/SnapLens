#include "text_label.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include <QPainter>

namespace SnapUi {

namespace {
QColor toneColor(TextTone tone)
{
    switch (tone) {
    case TextTone::Secondary: return colorTextSecondary();
    case TextTone::Tertiary: return colorTextTertiary();
    case TextTone::Accent: return colorPrimary();
    case TextTone::Error: return colorError();
    case TextTone::Hint: return colorHint();
    default: return colorText();
    }
}
}

TextLabel::TextLabel(QWidget* parent) : TextLabel({}, parent) {}

TextLabel::TextLabel(const QString& text, QWidget* parent) : QLabel(text, parent)
{
    setTextFormat(Qt::PlainText);
    bindTheme(this, [this] { refreshColors(); });
}

void TextLabel::setTone(TextTone tone)
{
    m_tone = tone;
    refreshColors();
}

void TextLabel::refreshColors()
{
    auto pal = palette();
    auto ink = toneColor(m_tone);
    pal.setColor(QPalette::WindowText, ink);
    pal.setColor(QPalette::Link, colorPrimary());
    ink.setAlphaF(0.45f);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, ink);
    setPalette(pal);
}

void TextLabel::setTextPixelSize(int size)
{
    auto f = font();
    f.setPixelSize(size);
    setFont(f);
}

void TextLabel::setElaIcon(ElaIconType::IconName icon)
{
    m_icon = icon;
    update();
}

int TextLabel::heightForWidth(int width) const
{
    if (!wordWrap() || textFormat() != Qt::PlainText) return QLabel::heightForWidth(width);
    return fontMetrics().boundingRect(QRect(0, 0, width, 0), Qt::TextWrapAnywhere, text()).height();
}

QSize TextLabel::minimumSizeHint() const
{
    if (!wordWrap() || textFormat() != Qt::PlainText) return QLabel::minimumSizeHint();
    return {fontMetrics().height(), fontMetrics().height()};
}

void TextLabel::paintEvent(QPaintEvent* event)
{
    // 普通文本和超链接交给 QLabel，保留鼠标选取和键盘复制。
    if (m_icon == ElaIconType::None && (!wordWrap() || textFormat() != Qt::PlainText)) {
        QLabel::paintEvent(event);
        return;
    }
    QPainter painter(this);
    painter.setPen(palette().color(foregroundRole()));
    if (m_icon != ElaIconType::None) {
        QFont glyph("ElaAwesome");
        glyph.setPixelSize(fontInfo().pixelSize());
        painter.setFont(glyph);
        painter.drawText(rect(), Qt::AlignCenter, QChar(ushort(m_icon)));
    } else {
        painter.drawText(contentsRect(), int(alignment()) | Qt::TextWrapAnywhere, text());
    }
}

void makeSecondaryText(TextLabel* label) { label->setTone(TextTone::Secondary); }
void makeTertiaryText(TextLabel* label) { label->setTone(TextTone::Tertiary); }

static TextLabel* makeText(const QString& value, int pixelSize, QWidget* parent,
                         bool wrap = false)
{
    auto* text = new TextLabel(value, parent);
    text->setTextPixelSize(pixelSize);
    text->setWordWrap(wrap);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return text;
}

TextLabel* pageTitle(const QString& text, QWidget* parent)
{
    return makeText(text, Dim::PageTitle, parent);
}

TextLabel* pageSubtitle(const QString& text, QWidget* parent)
{
    auto* label = makeText(text, Dim::Body, parent, true);
    makeSecondaryText(label);
    return label;
}

TextLabel* sectionHeader(const QString& text, QWidget* parent)
{
    auto* label = makeText(text, Dim::SectionTitle, parent);
    QFont f = label->font();
    f.setWeight(QFont::DemiBold);
    label->setFont(f);
    return label;
}

TextLabel* cardTitle(const QString& text, QWidget* parent)
{
    return makeText(text, Dim::CardTitle, parent);
}

TextLabel* detailText(const QString& text, QWidget* parent)
{
    auto* label = makeText(text, Dim::Caption, parent, true);
    makeSecondaryText(label);
    return label;
}

TextLabel* caption(const QString& text, QWidget* parent)
{
    auto* label = makeText(text, Dim::Caption, parent);
    makeSecondaryText(label);
    return label;
}

TextLabel* iconGlyph(ElaIconType::IconName icon, int pixelSize, QWidget* parent)
{
    auto* glyph = new TextLabel(QString(), parent);
    glyph->setElaIcon(icon);
    glyph->setTextPixelSize(pixelSize);
    glyph->setAlignment(Qt::AlignCenter);
    glyph->setFixedSize(pixelSize + 12, pixelSize + 12);
    return glyph;
}

} // namespace SnapUi
