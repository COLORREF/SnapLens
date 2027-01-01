#include "ui/widgets/capture_button.h"
#include "image_input.h"
#include "capture_options.h"
#include "zoomable_view.h"

#include <algorithm>
#include <QClipboard>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMimeData>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace SnapUi;

ImageInput::ImageInput(QWidget* host, Mode mode)
    : QObject(host), m_host(host), m_mode(mode) {}

QPushButton* ImageInput::createCopyButton(QWidget* parent)
{
    auto* copy = secondaryButton("复制图片", parent);
    copy->setObjectName("copyImage");
    copy->setToolTip("将原始截图复制到剪贴板");
    copy->setEnabled(!m_image.isNull());
    connect(this, &ImageInput::imageChanged, copy, [this, copy] {
        copy->setEnabled(!m_image.isNull());
    });
    connect(copy, &QPushButton::clicked, this, [this] {
        if (m_image.isNull()) return;
        QGuiApplication::clipboard()->setPixmap(m_image);
        ElaMessageBar::success(ElaMessageBarType::TopRight, "已复制", "原始截图已复制到剪贴板。", 1600, m_host);
    });
    return copy;
}

void ImageInput::chooseFile()
{
    if (m_busy || isScreenshot()) return;
    const QString filter = "图片 (*.png *.jpg *.jpeg *.bmp);;所有文件 (*)";
    if (m_mode == Mode::Multiple) {
        const auto files = QFileDialog::getOpenFileNames(m_host, "插入图片", {}, filter);
        for (const auto& file : files) loadFile(file);
    } else {
        const auto path = QFileDialog::getOpenFileName(m_host, "选择图片", {}, filter);
        if (!path.isEmpty()) loadFile(path);
    }
}

bool ImageInput::loadFile(const QString& path)
{
    if (m_busy || isScreenshot()) return false;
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

ImageInput::Payload ImageInput::classify(const QMimeData* data) const
{
    if (!data) return Payload::Other;
    const auto urls = data->urls();
    const bool files = std::any_of(urls.cbegin(), urls.cend(), [](const QUrl& url) { return url.isLocalFile(); });
    if (!files && !data->hasImage()) return Payload::Other;
    // 拒绝的图片负载不能回落到文本粘贴，否则会插入本地文件路径。
    if (isScreenshot() || m_busy || (m_mode == Mode::Single && urls.size() > 1))
        return Payload::Rejected;
    // 文件管理器可同时提供多条路径和一张缩略图，优先保留文件顺序与原始分辨率。
    if (files && urls.size() > 1) {
        const bool local = std::all_of(urls.cbegin(), urls.cend(), [](const QUrl& url) { return url.isLocalFile(); });
        return local ? Payload::LocalFiles : Payload::Rejected;
    }
    return data->hasImage() ? Payload::Bitmap : Payload::LocalFiles;
}

bool ImageInput::accepts(const QMimeData* data) const
{
    const auto kind = classify(data);
    return kind == Payload::Bitmap || kind == Payload::LocalFiles;
}

bool ImageInput::importImage(const QMimeData* data)
{
    const auto kind = classify(data);
    if (kind == Payload::LocalFiles) {
        bool loaded = false;
        const auto urls = data->urls();
        for (const auto& url : urls)
            if (loadFile(url.toLocalFile())) loaded = true;
        return loaded;
    }
    if (kind != Payload::Bitmap) return false;
    const auto pixmap = qvariant_cast<QPixmap>(data->imageData());
    if (pixmap.isNull()) return false;
    setImage(pixmap);
    return true;
}

void ImageInput::setImage(const QPixmap& image)
{
    // 截图弹窗只接收创建时的原图，后续的粘贴、拖放和回填都不能替换它。
    if (m_busy || (isScreenshot() && !m_image.isNull())) return;
    m_image = image;
    emit imageChanged();
}

void ImageInput::setBusy(bool busy)
{
    m_busy = busy;
    emit busyChanged(busy);
}

Capture::Destination ImageInput::captureDestination() const
{
    if (m_busy || isScreenshot()) return Capture::Destination::Standard;
    if (m_mode == Mode::Multiple) return Capture::Destination::TranslationPage;
    return m_image.isNull() ? Capture::Destination::OcrPage : Capture::Destination::ReplaceOcr;
}

void ImageInput::requestCapture()
{
    if (!m_busy && !isScreenshot()) emit captureRequested(this);
}

ImagePanel::ImagePanel(CaptureOptions* options, QWidget* parent)
    : PanelCard(options ? "图片预览" : "原始截图", {}, parent),
      m_input(new ImageInput(this, options ? ImageInput::Mode::Single : ImageInput::Mode::Screenshot))
{
    auto* preview = new ZoomableView(this);
    preview->setToolTip("滚轮缩放，按住拖动平移");
    if (m_input->isScreenshot()) {
        addHeaderWidget(m_input->createCopyButton(this));
        setContent(preview);
        connect(m_input, &ImageInput::imageChanged, this, [this, preview] {
            preview->setPixmap(m_input->image());
        });
        return;
    }

    auto* actions = new QWidget(this);
    auto* row = new QHBoxLayout(actions);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    auto* paste = secondaryButton("粘贴图片", actions);
    paste->setObjectName("pasteImage");
    paste->setToolTip("从剪贴板粘贴一张图片并识别（Ctrl+V）");
    row->addWidget(paste);
    connect(paste, &QPushButton::clicked, this, &ImagePanel::pasteImage);
    // 跟随按钮的可见和启用状态，预览区、只读结果区和页面导航获得焦点时均可粘贴。
    auto* shortcut = new QShortcut(QKeySequence::Paste, paste);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, paste, &QPushButton::click);

    auto* choose = secondaryButton("选择图片", actions);
    choose->setObjectName("chooseImage");
    auto* capture = new CaptureButton(options, "截取屏幕", actions);
    row->addWidget(choose);
    row->addWidget(capture);
    connect(choose, &QPushButton::clicked, m_input, &ImageInput::chooseFile);
    connect(capture, &CaptureButton::captureRequested, m_input, &ImageInput::requestCapture);
    addHeaderWidget(actions);
    connect(m_input, &ImageInput::busyChanged, this, [this, actions](bool busy) {
        actions->setEnabled(!busy);
        setAcceptDrops(!busy);
    });
    setAcceptDrops(true);

    auto* stack = new QStackedWidget(this);
    auto* empty = new QWidget(stack);
    auto* layout = new QVBoxLayout(empty);
    layout->setSpacing(9);
    layout->addStretch();
    layout->addWidget(iconGlyph(ElaIconType::CameraViewfinder, 38, empty), 0, Qt::AlignCenter);
    layout->addWidget(cardTitle("拖入图片或按 Ctrl+V 粘贴", empty), 0, Qt::AlignCenter);
    layout->addWidget(caption("PNG、JPG、BMP · 每次一张", empty), 0, Qt::AlignCenter);
    layout->addStretch();
    stack->addWidget(empty);
    stack->addWidget(preview);
    setContent(stack);
    connect(m_input, &ImageInput::imageChanged, this, [this, stack, preview] {
        stack->setCurrentWidget(preview);
        preview->setPixmap(m_input->image());
    });
}

void ImagePanel::pasteImage()
{
    if (m_input->isBusy()) return;
    const auto* mime = QGuiApplication::clipboard()->mimeData();
    if (!m_input->accepts(mime)) {
        const bool multiple = mime && mime->urls().size() > 1;
        ElaMessageBar::information(ElaMessageBarType::TopRight, "粘贴图片",
            multiple ? "每次只能识别一张图片，请只复制一个图片文件。"
                     : "请先复制一张图片或一个本地图片文件。", 2600, window());
        return;
    }
    const bool hasImage = m_input->classify(mime) == ImageInput::Payload::Bitmap;
    // 文件解码失败时 loadFile 已给出具体原因。
    if (!m_input->importImage(mime) && hasImage)
        ElaMessageBar::warning(ElaMessageBarType::TopRight, "无法粘贴图片",
                               "无法读取剪贴板中的图片，请重新复制后再试。", 2600, window());
}

void ImagePanel::dragEnterEvent(QDragEnterEvent* event)
{
    if (m_input->accepts(event->mimeData())) event->acceptProposedAction();
}

void ImagePanel::dropEvent(QDropEvent* event)
{
    if (m_input->importImage(event->mimeData())) event->acceptProposedAction();
}
