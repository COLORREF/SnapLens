#include "zoomable_view.h"

#include <QGraphicsScene>
#include <QGraphicsPixmapItem>
#include <QWheelEvent>
#include <QScrollBar>

static constexpr double ZOOM_MIN = 0.1;
static constexpr double ZOOM_MAX = 10.0;
static constexpr double ZOOM_STEP = 1.08;  // Match Python's finer granularity

ZoomableView::ZoomableView(QWidget* parent)
    : QGraphicsView(parent)
{
    m_scene = new QGraphicsScene(this);
    setScene(m_scene);

    setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setResizeAnchor(QGraphicsView::AnchorUnderMouse);
}

void ZoomableView::setPixmap(const QPixmap& pixmap)
{
    m_scene->clear();
    m_pixmapItem = m_scene->addPixmap(pixmap);
    m_scene->setSceneRect(m_pixmapItem->boundingRect());
    fitToWindow();
}

void ZoomableView::resizeEvent(QResizeEvent* event)
{
    QGraphicsView::resizeEvent(event);
    if (m_zoomLevel == 1.0) fitToWindow();
}

void ZoomableView::wheelEvent(QWheelEvent* event)
{
    if (!m_pixmapItem) {
        QGraphicsView::wheelEvent(event);
        return;
    }

    const auto delta = event->angleDelta().y();
    if (!delta) return;
    const double next = qBound(ZOOM_MIN, m_zoomLevel * (delta > 0 ? ZOOM_STEP : 1 / ZOOM_STEP), ZOOM_MAX);
    const double factor = next / m_zoomLevel;
    m_zoomLevel = next;
    scale(factor, factor);
}

void ZoomableView::fitToWindow()
{
    if (!m_pixmapItem) return;
    m_zoomLevel = 1.0;
    resetTransform();
    fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
}