#pragma once

#include "annotation_popup.h"
#include "mark.h"

class QLineEdit;
class QSpinBox;
class QToolButton;

namespace Capture {
class ColorSwatches;
class StyleColorEditor;

// 水印在整个选区实时预览，关闭面板时一次性提交。
class WatermarkPopup final : public AnnotationPopup
{
    Q_OBJECT
public:
    explicit WatermarkPopup(QWidget* toolbar);
    void open(QWidget* anchor, const Watermark& value, bool existing, const QRect& selection);
    void reposition();
    bool dismiss();
    bool cancelCustom();
    bool handleKey(QKeyEvent* event);

signals:
    void previewed(Watermark value);
    void accepted(Watermark value);
    void removed();
    void cancelled();

protected:
    void hideEvent(QHideEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void preview();
    void editColor(bool on);

    QWidget* m_options;
    QLineEdit* m_text;
    ColorSwatches* m_colors;
    StyleColorEditor* m_custom;
    QList<QSpinBox*> m_inputs;
    QToolButton* m_accept;
    QToolButton* m_remove;
    Watermark m_value;
    bool m_restoreGrab = false;
};
} // namespace Capture
