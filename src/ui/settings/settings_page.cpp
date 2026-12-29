#include "settings_page.h"
#include "ui/snapkit.h"
#include <QMouseEvent>

namespace SnapUi {

SettingsPage::SettingsPage(const QString& title, const QString& subtitle, QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_scroll = new ElaScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setIsGrabGesture(true, 0);
    m_scroll->setIsOverShoot(Qt::Vertical, true);

    auto* content = new QWidget();
    content->setObjectName(QStringLiteral("SnapSettingsPageContent"));
    m_body = new QVBoxLayout(content);
    // 分类内容不再重复页面留白：外层已由设置页统一给边距
    m_body->setContentsMargins(0, 0, 0, 24);
    m_body->setSpacing(Dim::RowGap);
    m_body->setAlignment(Qt::AlignTop);

    // 分类标题比页面大标题低一级（20px 半粗），形成 页面 > 分类 > 分区 的层级
    auto* categoryTitle = pageTitle(title, content);
    categoryTitle->setTextPixelSize(Dim::CategoryTitle);
    QFont categoryFont = categoryTitle->font();
    categoryFont.setWeight(QFont::DemiBold);
    categoryTitle->setFont(categoryFont);
    m_body->addWidget(categoryTitle);
    if (!subtitle.isEmpty()) {
        m_body->addSpacing(2);
        m_body->addWidget(pageSubtitle(subtitle, content));
    }
    m_body->addSpacing(14);

    m_scroll->setWidget(content);
    content->setAutoFillBackground(false);
    outer->addWidget(m_scroll);
}

// ---------------------------------------------------------------------------
// AdvancedSection — 高级设置折叠区
// ---------------------------------------------------------------------------

AdvancedSection::AdvancedSection(const QString& title, const QString& description,
                                 QWidget* parent)
    : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 头部整行可点：箭头 + 标题 + 说明，保持与普通分区标题相近的视觉重量。
    m_header = new QWidget(this);
    m_header->setObjectName(QStringLiteral("advancedHeader"));
    m_header->setCursor(Qt::PointingHandCursor);
    m_header->setAttribute(Qt::WA_Hover, true);
    auto* headerLayout = new QVBoxLayout(m_header);
    headerLayout->setContentsMargins(0, Dim::SectionGap - Dim::RowGap, 0, 8);
    headerLayout->setSpacing(2);

    auto* titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(8);

    m_chevron = iconGlyph(ElaIconType::ChevronRight, 12, m_header);
    titleRow->addWidget(m_chevron);
    titleRow->addWidget(sectionHeader(title, m_header));
    titleRow->addStretch();
    headerLayout->addLayout(titleRow);

    if (!description.isEmpty()) {
        auto* desc = detailText(description, m_header);
        // 与标题文字左对齐（iconGlyph 固定宽 24）。
        auto* descRow = new QHBoxLayout();
        descRow->setContentsMargins(32, 0, 0, 0);
        descRow->addWidget(desc);
        headerLayout->addLayout(descRow);
    }
    root->addWidget(m_header);

    m_body = new QWidget(this);
    m_bodyLayout = new QVBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(8);
    m_body->setVisible(false);
    root->addWidget(m_body);

    // 用事件过滤器接管整行的点击（QWidget 本身没有 clicked 信号）。
    m_header->installEventFilter(this);
}

bool AdvancedSection::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_header) {
        if (event->type() == QEvent::MouseButtonRelease) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                setExpanded(!m_expanded);
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AdvancedSection::addRow(QWidget* row)
{
    if (!row) return;
    row->setParent(m_body);
    m_bodyLayout->addWidget(row);
}

void AdvancedSection::setExpanded(bool expanded)
{
    if (m_expanded == expanded) return;
    m_expanded = expanded;
    m_chevron->setElaIcon(expanded ? ElaIconType::ChevronDown
                                   : ElaIconType::ChevronRight);
    rebuildBodyVisibility();
    Q_EMIT expandedChanged(m_expanded);
}

void AdvancedSection::rebuildBodyVisibility()
{
    m_body->setVisible(m_expanded);
}

QWidget* SettingsPage::addSection(const QString& title, const QString& description)
{
    auto* section = new QWidget(m_scroll->widget());
    auto* layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, Dim::SectionGap - Dim::RowGap, 0, 8);
    layout->setSpacing(2);
    layout->addWidget(sectionHeader(title, section));
    if (!description.isEmpty()) {
        layout->addWidget(detailText(description, section));
    }
    m_body->addWidget(section);
    return section;
}

void SettingsPage::addBlock(QWidget* widget, int bottomSpacing)
{
    if (!widget) return;
    widget->setParent(m_scroll->widget());
    m_body->addWidget(widget);
    if (bottomSpacing > 0) m_body->addSpacing(bottomSpacing);
}

void SettingsPage::addNote(const QString& text)
{
    m_body->addWidget(detailText(text, m_scroll->widget()));
}

} // namespace SnapUi
