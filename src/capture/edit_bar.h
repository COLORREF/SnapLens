#pragma once

#include "style_button.h"
#include <QWidget>
#include <array>

class QHBoxLayout;
class QToolButton;

namespace Capture {
enum class Command { Undo, Redo, Delete, Clear };
void drawEffectIcon(QPainter& painter, Tool tool, QPointF center, QColor ink);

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
    QToolButton* effectArrow() const { return m_effectArrow; }
    Tool effect() const;
    void select(Tool tool);
    void toggle();
    bool expanded() const;

signals:
    void toolChanged();
    void styleChanged(Style style);
    void command(Command command);
    void layoutChanged();

private:
    class Button;
    void apply(Style style);
    Tool m_tool = Tool::Select;
    Tool m_properties = Tool::Select;
    std::array<Style, int(Tool::Highlight) + 1> m_styles;
    QList<Button*> m_tools;
    Button* m_effectButton;
    QToolButton* m_effectArrow;
    StyleButton* m_style;
    QToolButton* m_toggle;
    QToolButton* m_undo;
    QToolButton* m_redo;
    QToolButton* m_delete;
    QToolButton* m_clear;
};
} // namespace Capture
