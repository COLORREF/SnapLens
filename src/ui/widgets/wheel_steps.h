#pragma once

#include <QWheelEvent>

namespace SnapUi {

// 每格只调一个刻度。高精度滚轮可能分多次送达一格，反向时丢弃上一方向的余量。
class WheelSteps
{
public:
    int consume(const QWheelEvent& event)
    {
        const auto angle = event.angleDelta();
        const int delta = angle.y() ? angle.y() : angle.x();
        if (event.phase() == Qt::ScrollBegin || (delta && (delta < 0) != (m_remainder < 0)))
            reset();
        m_remainder += delta;
        const int steps = m_remainder / QWheelEvent::DefaultDeltasPerStep;
        m_remainder %= QWheelEvent::DefaultDeltasPerStep;
        if (event.phase() == Qt::ScrollEnd) reset();
        return steps;
    }

    void reset() { m_remainder = 0; }

private:
    int m_remainder = 0;
};

} // namespace SnapUi
