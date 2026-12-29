#pragma once

#include "ui/widgets/text_label.h"
#include "ui/ela_widgets.h"
#include <QBoxLayout>

namespace SnapUi {

/// 高级设置折叠区：默认收起，把 temperature/top_p/惩罚项等细粒度参数
/// 收进一行标题之后，让普通用户不必面对这些选项。展开状态不持久化（每次进入
/// 页面都收起），符合「默认不打扰」的预期。
class AdvancedSection : public QWidget
{
    Q_OBJECT
public:
    explicit AdvancedSection(const QString& title, const QString& description = {},
                             QWidget* parent = nullptr);

    /// 向折叠区内部追加一行设置（收起时不显示）。
    void addRow(QWidget* row);
    bool isExpanded() const { return m_expanded; }
    /// 展开/收起；用于自动化测试或从别处联动。
    void setExpanded(bool expanded);

signals:
    void expandedChanged(bool expanded);

protected:
    /// 整行可点：QWidget 没有 clicked 信号，这里接管标题行的鼠标事件。
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuildBodyVisibility();

    QWidget*     m_header = nullptr;
    QWidget*     m_body = nullptr;
    QVBoxLayout* m_bodyLayout = nullptr;
    TextLabel*     m_chevron = nullptr;
    bool         m_expanded = false;
};

/// 可滚动的设置页：内部按「分区标题 + 设置行」组织，统一页边距与行距。
class SettingsPage : public QWidget
{
    Q_OBJECT
public:
    SettingsPage(const QString& title, const QString& subtitle,
                 QWidget* parent = nullptr);

    /// @brief 添加分区标题，返回容器以便与从属设置一起显隐。
    QWidget* addSection(const QString& title, const QString& description = {});
    /// 追加内容块；默认由布局提供行距，避免卡片隐藏后留下固定空隙。
    void addBlock(QWidget* widget, int bottomSpacing = 0);
    /// 追加一块说明文字。
    void addNote(const QString& text);

    QVBoxLayout* bodyLayout() const { return m_body; }
    ElaScrollArea* scrollArea() const { return m_scroll; }

private:
    QVBoxLayout* m_body = nullptr;
    ElaScrollArea* m_scroll = nullptr;
};

} // namespace SnapUi
