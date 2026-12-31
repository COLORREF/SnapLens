#pragma once

#include <QToolButton>

class QGradient;
class QLineEdit;

namespace Capture {
class ColorPlane;
void addHueStops(QGradient& gradient);

class ColorSwatches final : public QWidget
{
    Q_OBJECT
public:
    ColorSwatches(QWidget* parent, const QString& prefix, bool includeGray = false);
    void setColor(QColor color);

signals:
    void picked(QColor color);
    void customRequested();

private:
    class Chip;
    QList<Chip*> m_chips;
};

class PanelAction final : public QToolButton
{
public:
    PanelAction(QString label, bool primary, QWidget* parent);
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    bool m_primary;
};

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
