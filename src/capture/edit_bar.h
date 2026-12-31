#pragma once

#include "editor.h"
#include <QWidget>
#include <array>

class QHBoxLayout;
class QToolButton;
class QLabel;

namespace Capture {
enum class Command { Undo, Redo, Delete, Clear };

class EditBar final : public QWidget
{
    Q_OBJECT
public:
    explicit EditBar(QWidget* parent);
    void addControls(QHBoxLayout* row);
    void sync(const Editor& editor);
    Tool tool() const { return m_tool; }
    Style style() const { return m_styles.at(int(m_tool)); }
    void select(Tool tool);
    void toggle();
    bool collapse();
    bool expanded() const;

signals:
    void toolChanged();
    void styleChanged(Style style);
    void command(Command command);
    void layoutChanged();

private:
    void refresh();
    void apply(Style style);
    Tool m_tool = Tool::Select;
    Tool m_properties = Tool::Select;
    Style m_current;
    std::array<Style, int(Tool::Cover) + 1> m_styles;
    QList<QToolButton*> m_tools, m_colors, m_sizes;
    QToolButton* m_toggle;
    QToolButton* m_undo;
    QToolButton* m_redo;
    QToolButton* m_delete;
    QToolButton* m_clear;
    QWidget* m_rows;
    QLabel* m_hint;
    QLabel* m_note;
};
} // namespace Capture
