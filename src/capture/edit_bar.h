#pragma once

#include "style_popup.h"
#include <QPointer>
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
    void positionStyle(const QRect& selection);
    Tool tool() const { return m_tool; }
    Style style() const { return m_styles.at(int(m_tool)); }
    StylePopup* stylePopup() const { return m_popup; }
    QToolButton* effectArrow() const { return m_effectArrow; }
    Tool effect() const;
    void select(Tool tool);
    void activate(Tool tool);
    void toggle();
    bool expanded() const;

signals:
    void toolChanged();
    void styleOpening();
    void sizePreview(int size);
    void styleChanged(Style style);
    void command(Command command);
    void layoutChanged();

private:
    class Button;
    void apply(Style style);
    Tool m_tool = Tool::Select;
    Tool m_properties = Tool::Select;
    Style m_current;
    std::array<Style, int(Tool::Highlight) + 1> m_styles;
    QList<Button*> m_tools;
    Button* m_effectButton;
    QToolButton* m_effectArrow;
    QPointer<StylePopup> m_popup;
    QRect m_selection;
    QToolButton* m_toggle;
    QToolButton* m_undo;
    QToolButton* m_redo;
    QToolButton* m_delete;
    QToolButton* m_clear;
};
} // namespace Capture
