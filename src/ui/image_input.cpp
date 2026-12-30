#include "ui/widgets/capture_button.h"
#include "image_input.h"
#include "capture_options.h"
#include "zoomable_view.h"

#include <algorithm>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMimeData>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace SnapUi;

ImageInput::ImageInput(QWidget* host, bool multiple)
    : QObject(host), m_host(host), m_multiple(multiple) {}

void ImageInput::chooseFile()
{
    if (m_busy) return;
    const QString filter = "图片 (*.png *.jpg *.jpeg *.bmp);;所有文件 (*)";
    if (m_multiple) {
        const auto files = QFileDialog::getOpenFileNames(m_host, "插入图片", {}, filter);
        for (const auto& file : files) loadFile(file);
    } else {
        const auto path = QFileDialog::getOpenFileName(m_host, "选择图片", {}, filter);
        if (!path.isEmpty()) loadFile(path);
    }
}

bool ImageInput::loadFile(const QString& path)
{
    if (m_busy) return false;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto image = reader.read();
    if (image.isNull()) {
        ElaMessageBar::error(ElaMessageBarType::TopRight, "无法打开图片", reader.errorString(), 3200, m_host);
        return false;
    }
    setImage(QPixmap::fromImage(image));
    return true;
}

bool ImageInput::accepts(const QMimeData* data) const
{
    if (!data) return false;
    if (data->hasImage()) return true;
    const auto urls = data->urls();
    return !urls.isEmpty() && (m_multiple || urls.size() == 1)
        && std::all_of(urls.cbegin(), urls.cend(), [](const QUrl& url) { return url.isLocalFile(); });
}

bool ImageInput::importImage(const QMimeData* data)
{
    if (m_busy || !accepts(data)) return false;
    if (!data->hasImage()) {
        bool loaded = false;
        const auto urls = data->urls();
        for (const auto& url : urls)
            if (loadFile(url.toLocalFile())) loaded = true;
        return loaded;
    }
    const auto pixmap = qvariant_cast<QPixmap>(data->imageData());
    if (pixmap.isNull()) return false;
    setImage(pixmap);
    return true;
}

void ImageInput::setImage(const QPixmap& image)
{
    if (m_busy) return;
    m_image = image;
    emit imageChanged();
}

void ImageInput::setBusy(bool busy)
{
    m_busy = busy;
    emit busyChanged(busy);
}

void ImageInput::requestCapture()
{
    if (!m_busy) emit captureRequested(this);
}

ImagePanel::ImagePanel(CaptureOptions* options, QWidget* parent)
    : PanelCard("图片预览", {}, parent), m_input(new ImageInput(this))
{
    if (options) {
        auto* actions = new QWidget(this);
        auto* row = new QHBoxLayout(actions);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto* choose = secondaryButton("选择图片", actions);
        choose->setObjectName("chooseImage");
        auto* capture = new CaptureButton(options, "截取屏幕", actions);
        row->addWidget(choose);
        row->addWidget(capture);
        addHeaderWidget(actions);
        connect(choose, &QPushButton::clicked, m_input, &ImageInput::chooseFile);
        connect(capture, &CaptureButton::captureRequested, m_input, &ImageInput::requestCapture);
        connect(m_input, &ImageInput::busyChanged, this, [this, actions](bool busy) {
            actions->setEnabled(!busy);
            setAcceptDrops(!busy);
        });
        setAcceptDrops(true);
    }

    auto* stack = new QStackedWidget(this);
    auto* empty = new QWidget(stack);
    auto* layout = new QVBoxLayout(empty);
    layout->setSpacing(9);
    layout->addStretch();
    layout->addWidget(iconGlyph(ElaIconType::CameraViewfinder, 38, empty), 0, Qt::AlignCenter);
    layout->addWidget(cardTitle("拖入图片或截取屏幕", empty), 0, Qt::AlignCenter);
    layout->addWidget(caption("PNG、JPG、BMP", empty), 0, Qt::AlignCenter);
    layout->addStretch();
    stack->addWidget(empty);
    auto* preview = new ZoomableView(stack);
    preview->setToolTip("滚轮缩放，按住拖动平移");
    stack->addWidget(preview);
    setContent(stack);
    connect(m_input, &ImageInput::imageChanged, this, [this, stack, preview] {
        stack->setCurrentWidget(preview);
        preview->setPixmap(m_input->image());
    });
}

void ImagePanel::dragEnterEvent(QDragEnterEvent* event)
{
    if (m_input->accepts(event->mimeData())) event->acceptProposedAction();
}

void ImagePanel::dropEvent(QDropEvent* event)
{
    if (m_input->importImage(event->mimeData())) event->acceptProposedAction();
}
