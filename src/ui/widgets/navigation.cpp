#include "navigation.h"
#include "ui/theme/theme.h"
#include <QPainter>
#include <QMouseEvent>
#include <QEnterEvent>

namespace SnapUi {

NavItem::NavItem(ElaIconType::IconName icon, const QString& text, QWidget* parent)
    : QWidget(parent)
    , m_text(text)
{
    setFixedHeight(38);
    setMinimumWidth(0);
    setCursor(Qt::PointingHandCursor);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 0, 10, 0);
    layout->setSpacing(10);

    m_glyph = new TextLabel(QString(), this);
    m_glyph->setElaIcon(icon);
    m_glyph->setTextPixelSize(15);
    m_glyph->setFixedWidth(20);
    m_glyph->setAlignment(Qt::AlignCenter);

    m_label = new TextLabel(text, this);
    m_label->setTextPixelSize(14);

    m_badgeText = new TextLabel(QString(), this);
    m_badgeText->setTextPixelSize(12);
    m_badgeText->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    layout->addWidget(m_glyph);
    layout->addWidget(m_label, 1);
    layout->addWidget(m_badgeText);

    bindTheme(this, [this] {
        restyle();
        update();
    });
}

void NavItem::setSelected(bool selected)
{
    if (m_selected == selected) return;
    m_selected = selected;
    restyle();
    update();
}

void NavItem::setBadge(const QString& badge)
{
    m_badge = badge;
    m_badgeText->setText(badge);
}

void NavItem::restyle()
{
    m_label->setTone(m_selected ? TextTone::Primary : TextTone::Secondary);
    m_glyph->setTone(m_selected ? TextTone::Accent : TextTone::Secondary);
    makeSecondaryText(m_badgeText);
    QFont f = m_label->font();
    f.setWeight(m_selected ? QFont::DemiBold : QFont::Normal);
    m_label->setFont(f);
}

void NavItem::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);

    if (m_selected) {
        QColor bg = colorPrimary();
        bg.setAlphaF(0.13f);
        painter.setBrush(bg);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);

        // 左侧强调条：NavigationView 的选中指示器
        QColor bar = colorPrimary();
        painter.setBrush(bar);
        painter.drawRoundedRect(QRectF(0, height() * 0.28, 3, height() * 0.44), 1.5, 1.5);
    } else if (m_hover) {
        QColor bg = colorText();
        bg.setAlphaF(0.06f);
        painter.setBrush(bg);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
    }
}

void NavItem::enterEvent(QEnterEvent* event)
{
    m_hover = true;
    update();
    QWidget::enterEvent(event);
}

void NavItem::leaveEvent(QEvent* event)
{
    m_hover = false;
    update();
    QWidget::leaveEvent(event);
}

void NavItem::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->pos()))
        emit activated();
    QWidget::mouseReleaseEvent(event);
}

// ============================================================================
// NavList
// ============================================================================

NavList::NavList(QWidget* parent)
    : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(2);
    m_layout->addStretch();
}

NavItem* NavList::addItem(ElaIconType::IconName icon, const QString& text)
{
    auto* item = new NavItem(icon, text, this);
    m_layout->insertWidget(m_layout->count() - 1, item);
    const int index = m_items.size();
    m_items.append(item);
    connect(item, &NavItem::activated, this, [this, index] { setCurrentIndex(index); });
    if (m_current < 0) applySelection(index);
    return item;
}

void NavList::applySelection(int index)
{
    for (int i = 0; i < m_items.size(); ++i)
        m_items.at(i)->setSelected(i == index);
    m_current = index;
}

void NavList::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_items.size()) return;
    if (index == m_current) return;
    applySelection(index);
    emit currentChanged(index);
}

} // namespace SnapUi
