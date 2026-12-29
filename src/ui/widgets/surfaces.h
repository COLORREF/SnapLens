#pragma once

#include <QFrame>

namespace SnapUi {

// 统一将描边收进控件边界，避免高 DPI 下切掉半个像素。
void paintPanel(QPainter& painter, QRectF bounds, qreal radius,
                QColor fill, QColor border, qreal stroke = 1);

class Separator final : public QFrame
{
public:
    Separator(Qt::Orientation orientation, QWidget* parent, QColor color = {});
protected:
    void paintEvent(QPaintEvent*) override;
private:
    QColor m_color;
};

QFrame* separator(Qt::Orientation orientation, QWidget* parent = nullptr);

class RailPanel final : public QWidget
{
public:
    explicit RailPanel(QWidget* parent);
protected:
    void paintEvent(QPaintEvent*) override;
};

} // namespace SnapUi
