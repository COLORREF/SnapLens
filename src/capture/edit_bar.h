#pragma once

#include "style_button.h"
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
    StyleButton* styleButton() const { return m_style; }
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
    void apply(Style style);
    Tool m_tool = Tool::Select;
    Tool m_properties = Tool::Select;
    std::array<Style, int(Tool::Cover) + 1> m_styles;
    QList<QToolButton*> m_tools;
    StyleButton* m_style;
    QToolButton* m_toggle;
    QToolButton* m_undo;
    QToolButton* m_redo;
    QToolButton* m_delete;
    QToolButton* m_clear;
    QWidget* m_rows;
    QLabel* m_note;
};
} // namespace Capture
