#include "cards.h"
#include "surfaces.h"
#include "ui/theme/theme.h"
#include <QPainter>
#include <QResizeEvent>

namespace SnapUi {

Card::Card(QWidget* parent)
    : QFrame(parent)
{
    setAttribute(Qt::WA_StyledBackground, false);
    bindTheme(this, [this] { update(); });
}

void Card::setRadius(int radius)
{
    m_radius = radius;
    update();
}

void Card::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    paintPanel(painter, rect(), m_radius, colorSurface(), colorBorder());
}

// ============================================================================
// SettingsCard — WinUI3 设置行
// ============================================================================

SettingsCard::SettingsCard(const QString& title, const QString& description,
                           QWidget* parent)
    : ElaScrollPageArea(parent)
{
    // ElaScrollPageArea 默认锁死 75px 高度，这里放开以便适应不同内容。
    setMinimumHeight(0);
    setMaximumHeight(QWIDGETSIZE_MAX);
    setMinimumHeight(Dim::RowMinHeight);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    setBorderRadius(Dim::RowRadius);

    m_row = new QHBoxLayout(this);
    m_row->setSizeConstraint(QLayout::SetNoConstraint);
    m_row->setContentsMargins(Dim::RowPadH, Dim::RowPadV, Dim::RowPadH, Dim::RowPadV);
    m_row->setSpacing(Dim::ContentGap);

    // 行首图标槽（WinUI3 SettingsCard 的 leading glyph）：固定 20px 宽，
    // 没有图标时整体隐藏，避免右侧文字错位。
    m_iconHost = new QWidget(this);
    m_iconHost->setAttribute(Qt::WA_TranslucentBackground);
    m_iconHost->setFixedWidth(Dim::RowIconSize);
    auto* iconColumn = new QVBoxLayout(m_iconHost);
    iconColumn->setContentsMargins(0, 0, 0, 0);
    iconColumn->setSpacing(0);
    m_icon = iconGlyph(ElaIconType::None, 15, m_iconHost);
    m_icon->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    iconColumn->addWidget(m_icon);
    iconColumn->addStretch();
    m_iconHost->setVisible(false);

    m_labelHost = new QWidget(this);
    m_labelHost->setAttribute(Qt::WA_TranslucentBackground);
    // 只给下限、不设上限：说明文字开了 WrapAnywhere，最小宽度很小，
    // 因此可以自由收缩，不会再把行撑出卡片边界。
    m_labelHost->setMinimumWidth(220);
    auto* labelColumn = new QVBoxLayout(m_labelHost);
    labelColumn->setContentsMargins(0, 0, 0, 0);
    labelColumn->setSpacing(2);
    m_titleText = cardTitle(title, m_labelHost);
    labelColumn->addWidget(m_titleText);
    if (!description.isEmpty()) {
        m_descText = detailText(description, m_labelHost);
        labelColumn->addWidget(m_descText);
    }
    labelColumn->addStretch();

    m_controlHost = new QWidget(this);
    m_controlHost->setAttribute(Qt::WA_TranslucentBackground);
    m_controlLayout = new QHBoxLayout(m_controlHost);
    m_controlLayout->setContentsMargins(0, 0, 0, 0);
    m_controlLayout->setSpacing(8);

    m_spacer = new QSpacerItem(0, 0, QSizePolicy::Expanding, QSizePolicy::Minimum);

    m_headerHost = new QWidget(this);
    auto* header = new QHBoxLayout(m_headerHost);
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(Dim::ContentGap);
    header->addWidget(m_iconHost);
    header->addWidget(m_labelHost, 1);
    m_row->addWidget(m_headerHost, 1);
    m_row->addItem(m_spacer);
    m_row->addWidget(m_controlHost);

    makeSecondaryText(m_icon);
    bindTheme(this, [this] { update(); });
}

void SettingsCard::setIcon(ElaIconType::IconName icon)
{
    if (!m_icon || !m_iconHost) return;
    m_icon->setElaIcon(icon);
    m_iconHost->setVisible(icon != ElaIconType::None);
}

void SettingsCard::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    paintPanel(painter, rect(), Dim::RowRadius, colorSurface(), colorBorder());
}

void SettingsCard::addControl(QWidget* control)
{
    if (!control) return;
    control->setParent(m_controlHost);
    m_controlLayout->addWidget(control, 0, Qt::AlignVCenter);
}

void SettingsCard::addControls(const QList<QWidget*>& controls)
{
    for (QWidget* control : controls)
        addControl(control);
}

void SettingsCard::addControlLayout(QLayout* layout)
{
    if (!layout) return;
    m_controlLayout->addLayout(layout);
}

void SettingsCard::setControlStretch(int stretch)
{
    m_controlStretch = stretch;
    m_row->setStretchFactor(m_controlHost, m_stacked ? 0 : qMax(0, stretch));
    m_row->setStretchFactor(m_headerHost, !m_stacked && stretch <= 0 ? 1 : 0);
}

QSize SettingsCard::minimumSizeHint() const
{
    // Scroll pages may shrink a row below its horizontal layout minimum.
    // resizeEvent then moves the controls beneath the title.
    return QSize(qMax(280, m_controlHost->minimumSizeHint().width() + 2 * Dim::RowPadH),
                 Dim::RowMinHeight);
}

void SettingsCard::resizeEvent(QResizeEvent* event)
{
    ElaScrollPageArea::resizeEvent(event);
    const bool stacked = width() < 620;
    if (stacked != m_stacked) {
        m_stacked = stacked;
        m_row->setDirection(stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        m_spacer->changeSize(0, 0, QSizePolicy::Minimum, QSizePolicy::Minimum);
        setControlStretch(m_controlStretch);
        m_row->invalidate();
        updateGeometry();
    }
}

void SettingsCard::setTall(bool tall)
{
    if (m_descText)
        m_descText->setWordWrap(true);
    setMinimumHeight(tall ? 0 : Dim::RowMinHeight);
}

// ============================================================================
// PanelCard — 带标题的内容卡片
// ============================================================================

PanelCard::PanelCard(const QString& title, const QString& description, QWidget* parent)
    : Card(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(Dim::CardPad, Dim::CardPad - 2, Dim::CardPad, Dim::CardPad - 2);
    outer->setSpacing(10);

    m_headerRow = new QHBoxLayout();
    m_headerRow->setContentsMargins(0, 0, 0, 0);
    m_headerRow->setSpacing(8);
    m_headerRow->addWidget(cardTitle(title, this));
    m_headerRow->addStretch();
    outer->addLayout(m_headerRow);

    if (!description.isEmpty())
        outer->addWidget(detailText(description, this));

    m_body = new QVBoxLayout();
    m_body->setContentsMargins(0, 0, 0, 0);
    m_body->setSpacing(6);
    outer->addLayout(m_body, 1);
}

void PanelCard::setContent(QWidget* content, int stretch)
{
    if (!content) return;
    content->setParent(this);
    m_body->addWidget(content, stretch);
}

void PanelCard::addContentWidget(QWidget* widget, int stretch)
{
    if (!widget) return;
    widget->setParent(this);
    m_body->addWidget(widget, stretch);
}

void PanelCard::addHeaderWidget(QWidget* widget)
{
    if (!widget) return;
    widget->setParent(this);
    m_headerRow->addWidget(widget, 0, Qt::AlignVCenter);
}

} // namespace SnapUi
