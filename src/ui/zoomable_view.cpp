#include "zoomable_view.h"
#include "ui/snapkit.h"

#include <QScreen>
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
    if (m_autoFit) fitToWindow();
}

void ZoomableView::wheelEvent(QWheelEvent* event)
{
    if (!m_pixmapItem) {
        QGraphicsView::wheelEvent(event);
        return;
    }

    const auto delta = event->angleDelta().y();
    if (!delta) return;
    m_autoFit = false;
    const double current = transform().m11();
    const double native = m_pixmapItem->pixmap().devicePixelRatio() / viewport()->devicePixelRatioF();
    const double next = current * (delta > 0 ? ZOOM_STEP : 1 / ZOOM_STEP);
    const double factor = qBound(qMin(current, ZOOM_MIN * native), next,
                                 qMax(current, ZOOM_MAX * native)) / current;
    scale(factor, factor);
}

void ZoomableView::fitToWindow()
{
    if (!m_pixmapItem) return;
    m_autoFit = true;
    resetTransform();
    fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
}

void ZoomableView::actualSize()
{
    if (!m_pixmapItem) return;
    m_autoFit = false;
    const auto factor = m_pixmapItem->pixmap().devicePixelRatio() / viewport()->devicePixelRatioF();
    setTransform(QTransform::fromScale(factor, factor));
}

void showImageViewer(const QPixmap& image, QWidget* parent)
{
    if (image.isNull()) return;
    auto* viewer = new ElaDialog(parent);
    viewer->setObjectName("imageViewer");
    viewer->setAttribute(Qt::WA_DeleteOnClose);
    viewer->setWindowTitle(QString("图片预览 · %1 × %2").arg(image.width()).arg(image.height()));
    viewer->setIsDefaultClosed(false);
    viewer->setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    QObject::connect(viewer, &ElaDialog::closeButtonClicked, viewer, &QDialog::reject);
    auto* layout = new QVBoxLayout(viewer);
    auto* view = new ZoomableView(viewer);
    view->setPixmap(image);
    layout->addWidget(view, 1);
    auto* actions = new QHBoxLayout();
    actions->addWidget(SnapUi::caption("滚轮缩放，拖动平移，Esc 关闭", viewer), 1);
    auto* fit = SnapUi::secondaryButton("适应窗口", viewer);
    auto* full = SnapUi::secondaryButton("原始大小", viewer);
    full->setObjectName("actualSize");
    actions->addWidget(fit);
    actions->addWidget(full);
    QObject::connect(fit, &QPushButton::clicked, view, &ZoomableView::fitToWindow);
    QObject::connect(full, &QPushButton::clicked, view, &ZoomableView::actualSize);
    layout->addLayout(actions);
    viewer->resize(QSize(1080, 740).boundedTo(parent->screen()->availableSize() * 0.9));
    viewer->open();
}
