#pragma once

#include "mark.h"
#include <QPointer>
#include <QWidget>

class QSlider;

namespace Capture {
class ColorSwatches;
class StyleColorEditor;

// 样式面板挂在截图覆盖层上，每次以触发它的标注工具为定位基准。
class StylePopup final : public QWidget
{
    Q_OBJECT
public:
    explicit StylePopup(QWidget* toolbar);
    void open(QWidget* anchor, Tool tool, Style style, const QRect& selection);
    bool dismiss();
    bool cancelCustom();
    bool handleKey(QKeyEvent* event);
    void reposition();

signals:
    void sizePreview(int size);
    void anglePreview(int angle);
    void changed(Style style);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    class StyleChoice;
    bool custom() const;
    void editColor(bool on);
    void adjustSlider(QSlider* slider, int value);
    void apply();
    void refreshChoices();
    int choiceOffset() const;
    bool solidShape() const;
    int optionsHeight(bool fill, int available) const;
    void arrange();

    QWidget* m_toolbar;
    QWidget* m_anchor = nullptr;
    bool m_preferAbove = false;
    QList<StyleChoice*> m_choices;
    ColorSwatches* m_colors;
    QSlider* m_slider;
    QSlider* m_angle;
    QSlider* m_dragging = nullptr;
    StyleColorEditor* m_custom;
    QPointer<QWidget> m_previousFocus;
    bool m_restoreGrab = false;
    Style m_style;
    Tool m_tool = Tool::Select;
};
} // namespace Capture
