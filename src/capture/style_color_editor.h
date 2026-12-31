#pragma once

#include <QWidget>

class QGradient;
class QLineEdit;
class QToolButton;

namespace Capture {
class ColorPlane;
void addHueStops(QGradient& gradient);

// 在同一个浮层中编辑候选色，确认前不更改工具或选中的标注。
class StyleColorEditor final : public QWidget
{
    Q_OBJECT
public:
    explicit StyleColorEditor(QWidget* parent);
    void begin(QColor color);

signals:
    void accepted(QColor color);
    void cancelled();

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void setCandidate(QColor color);
    ColorPlane* m_plane;
    QLineEdit* m_hex;
    QToolButton* m_accept;
    QColor m_candidate;
};
} // namespace Capture
