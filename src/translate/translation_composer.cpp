#include "translation_composer.h"
#include "ocr/language_packs.h"
#include "ocr/ocr_engine.h"
#include "settings.h"
#include "ui/image_input.h"
#include "ui/snapkit.h"
#include "ui/widgets/capture_button.h"
#include "ui/widgets/translation_edit.h"
#include "ui/zoomable_view.h"
#include <QClipboard>
#include <QDragEnterEvent>
#include <QGuiApplication>
#include <QPainter>
#include <QSignalBlocker>
#include <QStandardItemModel>

using namespace SnapUi;

namespace {
// 即使截图是纯白或透明的，也保留完整的预览命中区域和焦点边框。
class ThumbnailButton final : public QToolButton
{
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const bool active = underMouse() || hasFocus();
        paintPanel(painter, rect(), Dim::CardRadius, colorRail(),
                   active ? colorPrimary() : colorBorder(), active ? 2 : 1);
        icon().paint(&painter, rect().adjusted(4, 4, -4, -4), Qt::AlignCenter);
    }
};

QToolButton* actionIcon(ElaIconType::IconName glyph, const QString& name, QWidget* parent)
{
    auto* button = iconButton(glyph, name, parent);
    button->setIsTransparent(true);
    button->setFocusPolicy(Qt::StrongFocus);
    button->setAccessibleName(name);
    return button;
}
}

TranslationComposer::TranslationComposer(Settings* settings, CaptureOptions* options, QWidget* parent)
    : Card(parent), m_settings(settings), m_images(new ImageInput(this)),
      m_preferImage(settings->ai_prefer_image)
{
    setAcceptDrops(true);
    auto* body = new QVBoxLayout(this);
    body->setContentsMargins(14, 10, 14, 12);
    body->setSpacing(7);
    auto* top = new QHBoxLayout();
    top->addWidget(cardTitle("原文", this), 1);
    m_prompt = subtleButton("补充要求", this);
    m_prompt->setObjectName("translationPrompt");
    m_prompt->setToolTip("编辑本次翻译的补充要求和提示词模板");
    connect(m_prompt, &QPushButton::clicked, this, &TranslationComposer::editPromptRequested);
    top->addWidget(m_prompt);
    auto* clear = actionIcon(ElaIconType::TrashCan, "清空工作区", this);
    clear->setObjectName("clearTranslation");
    connect(clear, &QToolButton::clicked, this, &TranslationComposer::clearRequested);
    top->addWidget(clear);
    body->addLayout(top);

    m_attachment = new QWidget(this);
    m_attachmentLayout = new QBoxLayout(QBoxLayout::TopToBottom, m_attachment);
    m_attachmentLayout->setContentsMargins(0, 0, 0, 0);
    m_attachmentLayout->setSpacing(6);
    m_imageRow = new QWidget(m_attachment);
    auto* row = new QHBoxLayout(m_imageRow);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(10);
    m_thumbnail = new ThumbnailButton(m_imageRow);
    m_thumbnail->setObjectName("translationThumbnail");
    m_thumbnail->setFixedSize(112, 68);
    m_thumbnail->setFocusPolicy(Qt::StrongFocus);
    m_thumbnail->setAccessibleName("预览原图");
    m_thumbnail->setToolTip("点击查看完整图片");
    m_thumbnail->setCursor(Qt::PointingHandCursor);
    connect(m_thumbnail, &QToolButton::clicked, this, [this] {
        showImageViewer(m_images->image(), this);
    });
    row->addWidget(m_thumbnail);
    auto* meta = new QVBoxLayout();
    meta->setSpacing(4);
    m_dimensions = caption({}, m_imageRow);
    meta->addWidget(m_dimensions);
    m_route = new ElaComboBox(m_imageRow);
    m_route->setObjectName("screenshotInput");
    m_route->setAccessibleName("图片发送方式");
    m_route->addItems({"本地 OCR", "发送原图"});
    m_route->setCurrentIndex(m_preferImage ? 1 : 0);
    m_route->setFixedWidth(130);
    meta->addWidget(m_route);
    row->addLayout(meta);
    row->addStretch();
    m_remove = actionIcon(ElaIconType::Xmark, "移除图片", m_imageRow);
    m_remove->setObjectName("removeTranslationImage");
    connect(m_remove, &QToolButton::clicked, this, [this] {
        m_images->setImage({});
        m_text->setFocus();
    });
    row->addWidget(m_remove, 0, Qt::AlignTop);
    m_attachmentLayout->addWidget(m_imageRow, 0, Qt::AlignTop);

    m_ocrPanel = new QWidget(m_attachment);
    auto* group = new QHBoxLayout(m_ocrPanel);
    group->setContentsMargins(0, 0, 0, 0);
    group->setSpacing(10);
    auto* stripe = new Separator(Qt::Vertical, m_ocrPanel);
    stripe->setFixedWidth(2);
    group->addWidget(stripe);
    auto* recognized = new QVBoxLayout();
    group->addLayout(recognized, 1);
    recognized->setSpacing(2);
    auto* tools = new QHBoxLayout();
    tools->addWidget(detailText("OCR 原文 · 可编辑", m_ocrPanel), 1);
    m_retry = actionIcon(ElaIconType::ArrowRotateRight, "重新识别", m_ocrPanel);
    m_copy = actionIcon(ElaIconType::Copy, "复制 OCR 原文", m_ocrPanel);
    tools->addWidget(m_retry);
    tools->addWidget(m_copy);
    recognized->addLayout(tools);
    m_ocr = new TranslationEdit(m_images, m_ocrPanel);
    m_ocr->setObjectName("translationOcrText");
    m_ocr->setAccessibleName("OCR 原文");
    recognized->addWidget(m_ocr, 1);
    m_attachmentLayout->addWidget(m_ocrPanel, 1);
    m_attachment->hide();
    body->addWidget(m_attachment, 3);

    m_text = new TranslationEdit(m_images, this);
    m_text->setObjectName("translationSource");
    m_text->setAccessibleName("待翻译的原文");
    setFocusProxy(m_text);
    m_text->setPlaceholderText("输入或粘贴文字、截图，也可以拖入图片…");
    body->addWidget(m_text, 2);
    m_hint = caption({}, this);
    m_hint->setWordWrap(true);
    m_hint->setObjectName("translationRecipient");
    body->addWidget(m_hint);
    body->addWidget(separator(Qt::Horizontal, this));
    m_footer = new QHBoxLayout();
    m_footer->setSpacing(6);
    m_add = new QWidget(this);
    auto* add = new QHBoxLayout(m_add);
    add->setContentsMargins(0, 0, 0, 0);
    add->setSpacing(3);
    auto* file = actionIcon(ElaIconType::Plus, "选择或替换图片", m_add);
    file->setObjectName("chooseImage");
    connect(file, &QToolButton::clicked, m_images, &ImageInput::chooseFile);
    add->addWidget(file);
    if (options) {
        auto* capture = new CaptureButton(options, "截取屏幕", m_add);
        capture->setToolButtonStyle(Qt::ToolButtonIconOnly);
        capture->setAccessibleName("截取屏幕");
        capture->setFixedSize(62, 32);
        connect(capture, &CaptureButton::captureRequested, m_images, &ImageInput::requestCapture);
        add->addWidget(capture);
    }
    m_footer->addWidget(m_add);
    m_footer->addStretch();
    body->addLayout(m_footer);

    connect(m_images, &ImageInput::imageChanged, this, &TranslationComposer::replaceImage);
    connect(m_route, &QComboBox::currentIndexChanged, this, &TranslationComposer::updateRoute);
    connect(m_text, &QTextEdit::textChanged, this, &TranslationComposer::draftChanged);
    connect(m_ocr, &QTextEdit::textChanged, this, [this] {
        m_copy->setEnabled(!ocrText().isEmpty());
        emit draftChanged();
    });
    connect(m_copy, &QToolButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_ocr->toPlainText());
        ElaMessageBar::success(ElaMessageBarType::TopRight, "已复制", "OCR 原文已复制", 1600, this);
    });
    connect(m_retry, &QToolButton::clicked, this, [this] {
        if (m_missingPacks) emit ocrSettingsRequested();
        else recognize();
    });
}

QString TranslationComposer::text() const { return m_text->toPlainText(); }
QString TranslationComposer::ocrText() const { return m_ocr->toPlainText().trimmed(); }
bool TranslationComposer::hasImage() const { return !m_images->image().isNull(); }
bool TranslationComposer::sendsImage() const { return hasImage() && m_route->currentIndex() == 1; }

bool TranslationComposer::canTranslate() const
{
    if (!hasImage()) return !text().trimmed().isEmpty();
    return sendsImage() || (!m_recognizing && !ocrText().isEmpty());
}

void TranslationComposer::setBusy(bool busy)
{
    m_images->setBusy(busy);
    setAcceptDrops(!busy);
    m_text->setReadOnly(busy);
    m_ocr->setReadOnly(busy || m_recognizing);
    m_route->setEnabled(!busy);
    m_add->setEnabled(!busy);
    m_remove->setEnabled(!busy);
    m_retry->setEnabled(!busy && !m_recognizing);
    m_prompt->setEnabled(!busy);
}

void TranslationComposer::setBottomLayout(bool bottom)
{
    m_attachmentLayout->setDirection(bottom ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
}

void TranslationComposer::setImageAllowed(bool allowed)
{
    if (allowed && !m_allowed && !hasImage() && m_preferImage) {
        const QSignalBlocker block(m_route);
        m_route->setCurrentIndex(1);
    }
    m_allowed = allowed;
    if (auto* choices = qobject_cast<QStandardItemModel*>(m_route->model()))
        choices->item(1)->setEnabled(allowed);
    if (!allowed) m_route->setCurrentIndex(0);
    m_route->setToolTip(allowed ? "本地 OCR 只发送文字，选择发送原图会上传完整图片" : "当前模型仅支持文字");
}

void TranslationComposer::setRecipient(const QString& destination, bool unknown)
{
    QString hint;
    if (destination.isEmpty()) hint = "尚未配置 AI 服务";
    else if (sendsImage()) {
        hint = "完整原图将发送至 " + destination;
        if (unknown) hint += " · 图片能力未知";
    } else if (hasImage()) {
        hint = "仅发送文字至 " + destination + " · 原图留在本机";
        if (!m_allowed) hint += " · 当前模型仅支持文字";
    } else hint = "仅发送文字至 " + destination;
    m_hint->setText(hint);
    m_hint->setToolTip(hint);
}

void TranslationComposer::setPromptEdited(bool edited)
{
    m_prompt->setText(edited ? "补充要求 •" : "补充要求");
}

void TranslationComposer::refreshSettings()
{
    if (m_preferImage != m_settings->ai_prefer_image) {
        m_preferImage = m_settings->ai_prefer_image;
        m_route->setCurrentIndex(m_allowed && m_preferImage ? 1 : 0);
    }
    if (hasImage() && !sendsImage() && m_missingPacks && ocrText().isEmpty()) recognize();
}

void TranslationComposer::clear()
{
    m_images->setImage({});
    m_text->clear();
    m_text->setFocus();
}

void TranslationComposer::replaceImage()
{
    cancelRecognition();
    m_missingPacks = false;
    {
        QSignalBlocker block(m_ocr);
        m_ocr->clear();
    }
    const auto& image = m_images->image();
    m_thumbnail->setIcon(hasImage() ? QIcon(image) : QIcon());
    m_dimensions->setText(QString("%1 × %2 像素").arg(image.width()).arg(image.height()));
    m_text->setPlaceholderText(hasImage() ? "输入其他需要翻译的原文…" : "输入或粘贴文字、截图，也可以拖入图片…");
    m_attachment->setVisible(hasImage());
    if (!hasImage()) {
        QSignalBlocker block(m_route);
        m_route->setCurrentIndex(m_allowed && m_preferImage ? 1 : 0);
    }
    updateRoute();
}

void TranslationComposer::updateRoute()
{
    const bool ocr = hasImage() && !sendsImage();
    m_ocrPanel->setVisible(ocr);
    // 只有缩略图时不预留 OCR 编辑区的空间。
    m_attachment->setSizePolicy(QSizePolicy::Expanding, ocr ? QSizePolicy::Expanding : QSizePolicy::Fixed);
    if (!ocr) cancelRecognition();
    else if (!m_recognizing && ocrText().isEmpty()) {
        recognize();
        return;
    }
    emit draftChanged();
}

void TranslationComposer::cancelRecognition()
{
    ++m_revision;
    m_recognizing = false;
    m_ocr->setReadOnly(false);
    m_retry->setEnabled(true);
}

void TranslationComposer::recognize()
{
    const auto languages = m_settings->ai_ocr_langs;
    const auto directory = m_settings->ocr_tessdata_dir;
    m_missingPacks = !LanguagePacks::ready(LanguagePacks::directory(directory), languages);
    m_retry->setToolTip(m_missingPacks ? "配置 OCR 语言包" : "重新识别");
    m_retry->setAccessibleName(m_retry->toolTip());
    m_copy->setEnabled(!ocrText().isEmpty());
    if (m_missingPacks) {
        cancelRecognition();
        m_ocr->setPlaceholderText("缺少 OCR 语言包，请点击右上方刷新按钮配置，或手动输入原文。");
        emit draftChanged();
        return;
    }
    const auto revision = ++m_revision;
    m_recognizing = true;
    m_retry->setEnabled(false);
    m_ocr->setReadOnly(true);
    m_ocr->setPlaceholderText("正在本地识别…");
    emit draftChanged();
    // 连续换图时最多运行一个引擎，旧任务结束后只识别最新一张。
    if (m_workerRunning) return;
    m_workerRunning = true;
    recognizeImageAsync(this, m_images->image().toImage(), languages, directory,
        [this, revision](const OcrResult& result) {
            m_workerRunning = false;
            if (revision != m_revision) {
                if (m_recognizing) recognize();
                return;
            }
            cancelRecognition();
            if (result.error.isEmpty()) {
                QSignalBlocker block(m_ocr);
                m_ocr->setPlainText(result.text);
                m_ocr->setPlaceholderText("输入识别到的原文…");
            } else {
                m_ocr->setPlaceholderText(result.error + "，可手动输入或重新识别。");
                if (!ocrText().isEmpty())
                    ElaMessageBar::warning(ElaMessageBarType::TopRight, "识别失败", result.error, 3000, this);
            }
            m_copy->setEnabled(!ocrText().isEmpty());
            emit recognitionFinished(result.error.isEmpty());
        });
}

void TranslationComposer::dragEnterEvent(QDragEnterEvent* event)
{
    if (ImageInput::accepts(event->mimeData())) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void TranslationComposer::dropEvent(QDropEvent* event)
{
    if (m_images->importImage(event->mimeData())) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}
