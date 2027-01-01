#include "annotation_popup.h"
#include "ui/widgets/surfaces.h"

#include <QKeyEvent>
#include <QPainter>

namespace Capture {

AnnotationPopup::AnnotationPopup(QWidget* toolbar)
    : QWidget(toolbar->parentWidget()), m_toolbar(toolbar)
{
    connect(toolbar, &QObject::destroyed, this, &QObject::deleteLater);
    setAttribute(Qt::WA_NoMousePropagation);
    setCursor(Qt::ArrowCursor);
    QFont font;
    font.setFamilies({"Segoe UI", "Microsoft YaHei UI"});
    font.setPixelSize(13);
    setFont(font);
    hide();
}

void AnnotationPopup::anchorTo(QWidget* button, const QRect& selection)
{
    m_anchor = button;
    m_preferAbove = m_toolbar->geometry().bottom() < selection.top();
}

void AnnotationPopup::place(QSize desired, int requiredHeight)
{
    const auto bounds = parentWidget()->rect().adjusted(4, 4, -4, -4);
    const int below = m_toolbar->geometry().bottom() + 6;
    const int above = m_toolbar->y() - 5;
    const int spaceBelow = bounds.bottom() + 1 - below;
    const int spaceAbove = above - bounds.top();
    // 优先背向选区。预留切换到色盘所需的空间，只有样例区域可以缩短。
    const bool useAbove = (m_preferAbove ? spaceAbove : spaceBelow) >= requiredHeight
        ? m_preferAbove : spaceAbove > spaceBelow;
    const int available = useAbove ? spaceAbove : spaceBelow;
    desired.setHeight(qMin(desired.height(), qMax(requiredHeight, available)));
    setFixedSize(desired);
    const auto center = m_anchor->mapTo(parentWidget(), m_anchor->rect().center());
    const int x = qBound(bounds.left(), center.x() - width() / 2, qMax(bounds.left(), bounds.right() + 1 - width()));
    const int y = qBound(bounds.top(), useAbove ? above - height() : below, qMax(bounds.top(), bounds.bottom() + 1 - height()));
    move(x, y);
    raise();
}

void AnnotationPopup::keyPressEvent(QKeyEvent* event)
{
    // 输入框自行处理回车和编辑操作，只让 Esc 传回截图窗口。
    event->setAccepted(event->key() != Qt::Key_Escape);
}

void AnnotationPopup::paintBackground(QPainter& painter) const
{
    painter.setRenderHint(QPainter::Antialiasing);
    SnapUi::paintPanel(painter, rect(), 9, QColor(39, 39, 40), QColor(82, 82, 84));
}

} // namespace Capture
