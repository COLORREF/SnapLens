#pragma once

#include "annotation_tools.h"
#include <QPointer>
#include <QWidget>
#include <array>
#include <optional>

class QHBoxLayout;
class QToolButton;

namespace Capture {
class Editor;
class StylePopup;
class WatermarkPopup;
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
    bool dismissStyle();
    bool cancelCustom();
    bool handleStyleKey(QKeyEvent* event);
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
    void anglePreview(int angle);
    void brushWidthPreview(int width);
    void filterModeChanged();
    void styleChanged(Style style);
    void watermarkPreviewed(Watermark value);
    void watermarkAccepted(Watermark value);
    void watermarkRemoved();
    void watermarkCancelled();
    void command(Command command);

private:
    class Button;
    void syncEffect(Tool tool);
    void apply(Style style);
    void openWatermark();
    Tool m_tool = Tool::Select;
    Tool m_properties = Tool::Select;
    Style m_current;
    std::array<Style, std::size(annotationTools)> m_styles;
    QList<Button*> m_tools;
    Button* m_effectButton = nullptr;
    QToolButton* m_effectArrow;
    QPointer<StylePopup> m_popup;
    QPointer<WatermarkPopup> m_watermarkPopup;
    std::optional<Watermark> m_watermark;
    QRect m_selection;
    Button* m_toggle;
    QToolButton* m_undo;
    QToolButton* m_redo;
    QToolButton* m_delete;
    QToolButton* m_clear;
};
} // namespace Capture
