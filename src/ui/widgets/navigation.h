#pragma once

#include "text_label.h"
#include <QBoxLayout>

namespace SnapUi {

/// 导航中的单项：图标 + 文字，支持选中态（左侧强调条 + 主题色）。
class NavItem : public QWidget
{
    Q_OBJECT
public:
    NavItem(ElaIconType::IconName icon, const QString& text, QWidget* parent = nullptr);

    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }
    void setBadge(const QString& badge);

signals:
    void activated();

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void restyle();

    QString m_text;
    QString m_badge;
    bool    m_selected = false;
    bool    m_hover = false;
    TextLabel* m_glyph = nullptr;
    TextLabel* m_label = nullptr;
    TextLabel* m_badgeText = nullptr;
};

/// 垂直分类导航（单选）。
class NavList : public QWidget
{
    Q_OBJECT
public:
    explicit NavList(QWidget* parent = nullptr);

    NavItem* addItem(ElaIconType::IconName icon, const QString& text);
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);
    int pageCount() const { return m_items.size(); }

signals:
    void currentChanged(int index);

private:
    void applySelection(int index);

    QList<NavItem*> m_items;
    QVBoxLayout*    m_layout = nullptr;
    int             m_current = -1;
};

} // namespace SnapUi
