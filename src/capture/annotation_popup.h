#pragma once

#include <QWidget>

namespace Capture {

// 面板与工具栏同属截图覆盖层，避免独立弹窗抢占截图焦点。
class AnnotationPopup : public QWidget
{
protected:
    explicit AnnotationPopup(QWidget* toolbar);
    void anchorTo(QWidget* button, const QRect& selection);
    void place(QSize desired, int requiredHeight);
    void keyPressEvent(QKeyEvent* event) override;
    void paintBackground(QPainter& painter) const;

private:
    QWidget* const m_toolbar;
    QWidget* m_anchor = nullptr;
    bool m_preferAbove = false;
};

} // namespace Capture
