#include "ui/widgets/capture_button.h"
#include "image_input.h"
#include "capture_options.h"
#include "zoomable_view.h"

#include <QDragEnterEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMimeData>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace SnapUi;

ImageInput::ImageInput(CaptureOptions* options, QWidget* parent)
    : PanelCard("图片预览", {}, parent)
{
    if (options) {
        m_actions = new QWidget(this);
        auto* row = new QHBoxLayout(m_actions);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto* choose = secondaryButton("选择图片", m_actions);
        choose->setObjectName("chooseImage");
        auto* capture = new CaptureButton(options, "截取屏幕", m_actions);
        row->addWidget(choose);
        row->addWidget(capture);
        addHeaderWidget(m_actions);
        connect(choose, &QPushButton::clicked, this, [this] {
            const auto path = QFileDialog::getOpenFileName(this, "选择图片", {},
                "图片 (*.png *.jpg *.jpeg *.bmp);;所有文件 (*)");
            if (!path.isEmpty()) loadFile(path);
        });
        connect(capture, &CaptureButton::captureRequested, this, [this] { emit captureRequested(this); });
        setAcceptDrops(true);
    }

    m_stack = new QStackedWidget(this);
    auto* empty = new QWidget(m_stack);
    auto* layout = new QVBoxLayout(empty);
    layout->setSpacing(9);
    layout->addStretch();
    layout->addWidget(iconGlyph(ElaIconType::CameraViewfinder, 38, empty), 0, Qt::AlignCenter);
    layout->addWidget(cardTitle("拖入图片或截取屏幕", empty), 0, Qt::AlignCenter);
    layout->addWidget(caption("PNG、JPG、BMP", empty), 0, Qt::AlignCenter);
    layout->addStretch();
    m_stack->addWidget(empty);
    m_preview = new ZoomableView(m_stack);
    m_preview->setToolTip("滚轮缩放，按住拖动平移");
    m_stack->addWidget(m_preview);
    setContent(m_stack);
}

bool ImageInput::loadFile(const QString& path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto image = reader.read();
    if (image.isNull()) {
        ElaMessageBar::error(ElaMessageBarType::TopRight, "无法打开图片", reader.errorString(), 3200, this);
        return false;
    }
    setImage(QPixmap::fromImage(image));
    return true;
}

void ImageInput::setImage(const QPixmap& image)
{
    m_image = image;
    m_stack->setCurrentWidget(m_preview);
    m_preview->setPixmap(image);
    emit imageChanged();
}

void ImageInput::setBusy(bool busy)
{
    if (!m_actions) return;
    m_actions->setEnabled(!busy);
    setAcceptDrops(!busy);
}

void ImageInput::dragEnterEvent(QDragEnterEvent* event)
{
    const auto urls = event->mimeData()->urls();
    if (urls.size() == 1 && urls.first().isLocalFile()) event->acceptProposedAction();
}

void ImageInput::dropEvent(QDropEvent* event)
{
    if (loadFile(event->mimeData()->urls().first().toLocalFile())) event->acceptProposedAction();
}
