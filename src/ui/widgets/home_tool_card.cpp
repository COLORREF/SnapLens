#include "ui/widgets/home_tool_card.h"
#include "ui/snapkit.h"

#include <QEnterEvent>
#include <QFocusEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

HomeToolCard::HomeToolCard(const ToolDefinition& tool, QWidget* parent)
    : QPushButton(parent)
{
    setObjectName("homeToolCard");
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(tool.title);
    setAccessibleDescription(tool.description + QStringLiteral("。") + tool.detail);
    setMinimumSize(SnapUi::Dim::ToolCardWidth, SnapUi::Dim::ToolCardHeight);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFlat(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(5);
    auto* top = new QHBoxLayout();
    auto* glyph = SnapUi::iconGlyph(tool.icon, 27, this);
    glyph->setFixedSize(38, 38);
    glyph->setAttribute(Qt::WA_TransparentForMouseEvents);
    top->addWidget(glyph);
    top->addStretch();
    auto* arrow = SnapUi::detailText(QStringLiteral("打开  ›"), this);
    arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
    top->addWidget(arrow);
    layout->addLayout(top);

    auto* title = SnapUi::cardTitle(tool.title, this);
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(title);
    auto* summary = SnapUi::detailText(tool.description, this);
    summary->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(summary);
    layout->addStretch();
    m_detail = SnapUi::detailText(tool.detail, this);
    m_detail->setWordWrap(true);
    m_detail->setFixedHeight(38);
    m_detail->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(m_detail);
    updateDetail();

    SnapUi::bindTheme(this, [this] { update(); });
}

void HomeToolCard::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool highlighted = m_hovered || hasFocus();
    SnapUi::paintPanel(painter, rect(), SnapUi::Dim::ToolCardRadius, SnapUi::colorSurface(),
                       highlighted ? SnapUi::colorPrimary() : SnapUi::colorBorder(),
                       highlighted ? SnapUi::Dim::FocusWidth : SnapUi::Dim::FrameWidth);
}

void HomeToolCard::updateDetail()
{
    m_detail->setVisible(m_hovered || hasFocus());
    update();
}

void HomeToolCard::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    updateDetail();
    QPushButton::enterEvent(event);
}

void HomeToolCard::leaveEvent(QEvent* event)
{
    m_hovered = false;
    updateDetail();
    QPushButton::leaveEvent(event);
}

void HomeToolCard::focusInEvent(QFocusEvent* event)
{
    QPushButton::focusInEvent(event);
    updateDetail();
}

void HomeToolCard::focusOutEvent(QFocusEvent* event)
{
    QPushButton::focusOutEvent(event);
    updateDetail();
}
