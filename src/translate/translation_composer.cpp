#include "translation_composer.h"
#include "translation_document.h"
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
#include <QPointer>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTextBrowser>
#include <QTimer>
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

class TranslationComposer::Picture final : public Card
{
public:
    Picture(const QPixmap& source, TranslationComposer* host)
        : Card(host->m_body->parentWidget()), image(source)
    {
        layout = new QBoxLayout(QBoxLayout::TopToBottom, this);
        layout->setContentsMargins(8, 7, 8, 7);
        layout->setSpacing(6);
        auto* row = new QHBoxLayout();
        row->setSpacing(4);
        auto* thumbnail = new ThumbnailButton(this);
        thumbnail->setObjectName("translationThumbnail");
        thumbnail->setFixedSize(84, 54);
        thumbnail->setFocusPolicy(Qt::StrongFocus);
        thumbnail->setAccessibleName("预览原图");
        thumbnail->setToolTip("点击查看完整图片");
        thumbnail->setCursor(Qt::PointingHandCursor);
        thumbnail->setIcon(QIcon(image));
        connect(thumbnail, &QToolButton::clicked, this, [this] { showImageViewer(image, this); });
        row->addWidget(thumbnail);
        auto* meta = new QVBoxLayout();
        meta->setSpacing(2);
        number = detailText({}, this);
        meta->addWidget(number);
        auto* size = caption(QString("%1 × %2").arg(image.width()).arg(image.height()), this);
        meta->addWidget(size);
        row->addLayout(meta, 1);
        if (!host->m_images->isScreenshot()) {
            up = actionIcon(ElaIconType::ArrowUp, "前移图片", this);
            down = actionIcon(ElaIconType::ArrowDown, "后移图片", this);
            remove = actionIcon(ElaIconType::Xmark, "移除图片", this);
            up->setObjectName("moveImageUp");
            down->setObjectName("moveImageDown");
            remove->setObjectName("removeTranslationImage");
            row->addWidget(up);
            row->addWidget(down);
            row->addWidget(remove);
            connect(up, &QToolButton::clicked, this, [this, host] { host->moveImage(this, -1); });
            connect(down, &QToolButton::clicked, this, [this, host] { host->moveImage(this, 1); });
            connect(remove, &QToolButton::clicked, this, [this, host] { host->removeImage(this); });
        }
        layout->addLayout(row);

        panel = new QWidget(this);
        auto* group = new QVBoxLayout(panel);
        group->setContentsMargins(0, 0, 0, 0);
        group->setSpacing(1);
        auto* tools = new QHBoxLayout();
        tools->setSpacing(3);
        tools->addWidget(caption("OCR 原文 · 可编辑", panel), 1);
        retry = actionIcon(ElaIconType::ArrowRotateRight, "重新识别", panel);
        auto* copy = actionIcon(ElaIconType::Copy, "复制 OCR 原文", panel);
        copy->setEnabled(false);
        tools->addWidget(retry);
        tools->addWidget(copy);
        group->addLayout(tools);
        ocr = new TranslationEdit(host->m_images, panel);
        ocr->setObjectName("translationOcrText");
        ocr->setSection(true, false);
        group->addWidget(ocr);
        layout->addWidget(panel, 1);
        connect(ocr, &TranslationEdit::activated, this, [this, host] {
            const int i = host->m_pictures.indexOf(this);
            if (i >= 0) host->m_active = host->m_texts[i + 1];
        });
        connect(ocr, &QTextEdit::textChanged, this, [this, host, copy] {
            copy->setEnabled(!ocr->document()->isEmpty());
            if (!pending) emit host->draftChanged();
        });
        connect(copy, &QToolButton::clicked, this, [this] {
            QGuiApplication::clipboard()->setText(ocr->toPlainText());
            ElaMessageBar::success(ElaMessageBarType::TopRight, "已复制", "OCR 原文已复制", 1600, this);
        });
        connect(retry, &QToolButton::clicked, this, [this, host] {
            if (missingPacks) emit host->ocrSettingsRequested();
            else {
                host->queueRecognition(this);
                emit host->draftChanged();
                host->runNext();
            }
        });
    }

    void updateControls(bool busy)
    {
        if (remove) remove->setEnabled(!busy);
        retry->setEnabled(!busy && !pending);
        ocr->setReadOnly(busy || pending);
    }

    const QPixmap image;
    QBoxLayout* layout;
    QLabel* number;
    QToolButton* up = nullptr;
    QToolButton* down = nullptr;
    QToolButton* remove = nullptr;
    QToolButton* retry;
    QWidget* panel;
    TranslationEdit* ocr;
    bool pending = false;
    bool attempted = false;
    bool missingPacks = false;
    quint64 revision = 0;
};

TranslationComposer::TranslationComposer(Settings* settings, CaptureOptions* options, QWidget* parent)
    : Card(parent), m_settings(settings),
      m_images(new ImageInput(this, options ? ImageInput::Mode::Multiple : ImageInput::Mode::Screenshot)),
      m_preferImage(settings->ai_prefer_image)
{
    setAcceptDrops(!m_images->isScreenshot());
    auto* body = new QVBoxLayout(this);
    body->setContentsMargins(14, 10, 14, 12);
    body->setSpacing(7);
    m_titleRow = new QHBoxLayout();
    m_titleRow->addWidget(cardTitle("原文", this), 1);
    m_markdown = new ElaCheckBox("Markdown", this);
    m_markdown->setAccessibleName("预览原文 Markdown");
    m_markdown->setToolTip("预览将要发送的原文，取消勾选可继续编辑源码");
    m_markdown->setObjectName("translationSourceMarkdown");
    m_markdown->setEnabled(false);
    m_titleRow->addWidget(m_markdown);
    m_prompt = subtleButton("补充要求", this);
    m_prompt->setObjectName("translationPrompt");
    m_prompt->setToolTip("编辑本次翻译的补充要求和提示词模板");
    connect(m_prompt, &QPushButton::clicked, this, &TranslationComposer::editPromptRequested);
    m_titleRow->addWidget(m_prompt);
    if (!m_images->isScreenshot()) {
        auto* clear = actionIcon(ElaIconType::TrashCan, "清空工作区", this);
        clear->setObjectName("clearTranslation");
        connect(clear, &QToolButton::clicked, this, &TranslationComposer::clearRequested);
        m_titleRow->addWidget(clear);
    }
    body->addLayout(m_titleRow);

    m_imageBar = new QWidget(this);
    auto* bar = new QHBoxLayout(m_imageBar);
    bar->setContentsMargins(0, 0, 0, 0);
    if (m_images->isScreenshot()) {
        bar->addWidget(m_images->createCopyButton(m_imageBar));
        bar->addStretch();
    } else {
        m_order = caption({}, m_imageBar);
        bar->addWidget(m_order, 1);
    }
    m_route = new ElaComboBox(m_imageBar);
    m_route->setObjectName("screenshotInput");
    m_route->setAccessibleName(m_images->isScreenshot() ? "截图发送方式" : "全部图片的发送方式");
    m_route->addItems({"本地 OCR", "发送原图"});
    m_route->setCurrentIndex(m_preferImage ? 1 : 0);
    m_route->setFixedWidth(130);
    bar->addWidget(m_route);
    m_imageBar->hide();
    body->addWidget(m_imageBar);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setMinimumSize(60, 60);
    m_scroll->viewport()->setAutoFillBackground(false);
    auto* content = new QWidget();
    m_body = new QVBoxLayout(content);
    m_body->setSizeConstraint(QLayout::SetMinimumSize);
    m_body->setContentsMargins(0, 0, 4, 0);
    m_body->setSpacing(5);
    m_scroll->setWidget(content);
    content->setAutoFillBackground(false);
    body->addWidget(m_scroll, 1);
    m_preview = new QTextBrowser(this);
    m_preview->setObjectName("translationSourcePreview");
    m_preview->setAccessibleName("原文 Markdown 预览");
    m_preview->setDocument(new TranslationDocument(m_preview));
    m_preview->setOpenLinks(false);
    m_preview->setOpenExternalLinks(false);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setMinimumSize(60, 60);
    m_preview->viewport()->setAutoFillBackground(false);
    auto font = m_preview->font();
    font.setPixelSize(16);
    m_preview->document()->setDefaultFont(font);
    m_preview->hide();
    body->addWidget(m_preview, 1);
    connect(m_preview, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (url.scheme() != "snaplens-image" || !sendsImage()) return;
        bool ok = false;
        const int i = url.path().toInt(&ok);
        if (ok && i >= 0 && i < imageCount()) showImageViewer(m_pictures[i]->image, this);
    });
    connect(m_markdown, &QCheckBox::toggled, this, &TranslationComposer::setPreview);
    connect(this, &TranslationComposer::draftChanged, this, [this] {
        m_markdown->setChecked(false);
        m_markdown->setEnabled(canTranslate());
    });
    connect(this, &TranslationComposer::recognitionFinished, this, [this] {
        m_markdown->setEnabled(canTranslate());
    });
    m_active = createEditor();
    m_texts << m_active;
    setFocusProxy(m_active);
    arrange();
    m_hint = caption({}, this);
    m_hint->setWordWrap(true);
    m_hint->setObjectName("translationRecipient");
    body->addWidget(m_hint);
    body->addWidget(separator(Qt::Horizontal, this));
    m_footer = new QHBoxLayout();
    m_footer->setSpacing(6);
    if (options) {
        m_add = new QWidget(this);
        auto* add = new QHBoxLayout(m_add);
        add->setContentsMargins(0, 0, 0, 0);
        add->setSpacing(3);
        auto* file = actionIcon(ElaIconType::Plus, "在光标处插入图片，可多选", m_add);
        file->setObjectName("chooseImage");
        connect(file, &QToolButton::clicked, m_images, &ImageInput::chooseFile);
        add->addWidget(file);
        auto* capture = new CaptureButton(options, "截取屏幕", m_add);
        capture->setToolButtonStyle(Qt::ToolButtonIconOnly);
        capture->setAccessibleName("截取屏幕");
        capture->setFixedSize(62, 32);
        connect(capture, &CaptureButton::captureRequested, m_images, &ImageInput::requestCapture);
        add->addWidget(capture);
        m_footer->addWidget(m_add);
    }
    m_footer->addStretch();
    body->addLayout(m_footer);

    connect(m_images, &ImageInput::imageChanged, this, &TranslationComposer::insertImage);
    connect(m_route, &QComboBox::currentIndexChanged, this, &TranslationComposer::updateRoute);
}

TranslationEdit* TranslationComposer::createEditor()
{
    auto* edit = new TranslationEdit(m_images, m_scroll->widget());
    edit->setObjectName("translationSource");
    connect(edit, &TranslationEdit::activated, this, [this, edit] { m_active = edit; });
    connect(edit, &QTextEdit::textChanged, this, [this] {
        updateOrder();
        emit draftChanged();
    });
    connect(edit, &QTextEdit::cursorPositionChanged, this, [this, edit] {
        if (!edit->hasFocus() || !hasImage()) return;
        const auto point = edit->viewport()->mapTo(m_scroll->widget(), edit->cursorRect().center());
        m_scroll->ensureVisible(point.x(), point.y(), 4, 24);
    });
    return edit;
}

void TranslationComposer::setPreview(bool enabled)
{
    m_scroll->setVisible(!enabled);
    m_preview->setVisible(enabled);
    if (!enabled) {
        m_preview->clear();
        focusEditor(m_active);
        return;
    }

    TranslationRequest draft;
    draft.parts = parts();
    auto* doc = m_preview->document();
    if (!sendsImage()) {
        doc->setMarkdown(draft.plainSource(), TranslationDocument::features());
    } else {
        doc->clear();
        QTextCursor cursor(doc);
        int index = 0;
        for (const auto& part : draft.parts) {
            if (cursor.position()) cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
            if (part.image.isNull()) {
                cursor.insertMarkdown(part.text, TranslationDocument::features());
                cursor.movePosition(QTextCursor::End);
                continue;
            }
            QTextBlockFormat spacing;
            spacing.setTopMargin(10);
            spacing.setBottomMargin(10);
            cursor.setBlockFormat(spacing);
            const QUrl link(QString("snaplens-image:%1").arg(index++));
            const auto bounds = QSize(270, 160);
            auto size = part.image.size();
            if (size.width() > bounds.width() || size.height() > bounds.height())
                size.scale(bounds, Qt::KeepAspectRatio);
            const auto thumbnail = part.image.scaled(size * devicePixelRatioF(),
                                                      Qt::KeepAspectRatio, Qt::SmoothTransformation);
            doc->addResource(QTextDocument::ImageResource, link, thumbnail);
            QTextImageFormat format;
            format.setName(link.toString());
            format.setWidth(size.width());
            format.setHeight(size.height());
            format.setAnchor(true);
            format.setAnchorHref(link.toString());
            format.setToolTip("点击预览原图");
            cursor.insertImage(format);
        }
    }
    m_preview->moveCursor(QTextCursor::Start);
    m_preview->setFocus();
}

void TranslationComposer::focusEditor(TranslationEdit* edit)
{
    m_active = edit;
    edit->setFocus();
    QTimer::singleShot(0, edit, [this, edit] {
        if (edit != m_active || !edit->isVisible()) return;
        const auto point = edit->viewport()->mapTo(m_scroll->widget(), edit->cursorRect().center());
        m_scroll->ensureVisible(point.x(), point.y(), 4, 24);
    });
}

QList<TranslationRequest::Part> TranslationComposer::parts() const
{
    QList<TranslationRequest::Part> result;
    for (int i = 0; i < m_texts.size(); ++i) {
        const auto text = m_texts[i]->toPlainText();
        if (!text.isEmpty()) result.append(TranslationRequest::Part{text, {}});
        if (i == m_pictures.size()) break;
        const auto* picture = m_pictures[i];
        if (sendsImage()) result.append(TranslationRequest::Part{{}, picture->image.toImage()});
        else result.append(TranslationRequest::Part{picture->ocr->toPlainText(), {}});
    }
    return result;
}

bool TranslationComposer::sendsImage() const { return hasImage() && m_route->currentIndex() == 1; }

bool TranslationComposer::recognizing() const
{
    for (auto* picture : m_pictures)
        if (picture->pending) return true;
    return false;
}

bool TranslationComposer::canTranslate() const
{
    if (!hasImage()) return !m_texts.first()->toPlainText().trimmed().isEmpty();
    if (sendsImage()) return true;
    for (auto* picture : m_pictures)
        if (picture->pending || picture->ocr->toPlainText().trimmed().isEmpty()) return false;
    return true;
}

void TranslationComposer::setBusy(bool busy)
{
    m_busy = busy;
    m_images->setBusy(busy);
    setAcceptDrops(!busy && !m_images->isScreenshot());
    for (auto* text : m_texts) text->setReadOnly(busy);
    for (auto* picture : m_pictures) picture->updateControls(busy);
    updateOrder();
    m_route->setEnabled(!busy);
    if (m_add) m_add->setEnabled(!busy);
    m_prompt->setEnabled(!busy);
}

void TranslationComposer::setBottomLayout(bool bottom)
{
    if (m_bottom != bottom) {
        // 宽布局将图片方式并入标题行，为上下分栏保留编辑高度。
        auto* body = static_cast<QVBoxLayout*>(layout());
        if (bottom) {
            body->removeWidget(m_imageBar);
            m_titleRow->insertWidget(1, m_imageBar);
        } else {
            m_titleRow->removeWidget(m_imageBar);
            body->insertWidget(1, m_imageBar);
        }
    }
    m_bottom = bottom;
    const int minimum = bottom && hasImage() ? 162 : 60;
    m_scroll->setMinimumHeight(minimum);
    m_preview->setMinimumHeight(minimum);
    for (auto* picture : m_pictures)
        picture->layout->setDirection(bottom ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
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
        hint = QString("将发送 %1 张完整原图至 ").arg(imageCount()) + destination;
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
    retryMissingLanguagePacks();
}

void TranslationComposer::retryMissingLanguagePacks()
{
    if (m_busy || sendsImage()) return;
    bool queued = false;
    for (auto* picture : m_pictures) {
        if (!picture->missingPacks || !picture->ocr->document()->isEmpty()) continue;
        queueRecognition(picture);
        queued |= picture->pending;
    }
    if (queued) {
        emit draftChanged();
        runNext();
    }
}

void TranslationComposer::clear()
{
    if (m_images->isScreenshot()) return;
    m_markdown->setChecked(false);
    m_images->setImage({});
    for (auto* picture : m_pictures) {
        picture->hide();
        picture->deleteLater();
    }
    m_pictures.clear();
    while (m_texts.size() > 1) {
        auto* text = m_texts.takeLast();
        text->hide();
        text->deleteLater();
    }
    focusEditor(m_texts.first());
    m_active->clear();
    arrange();
    updateRoute();
}

void TranslationComposer::insertImage()
{
    if (m_images->image().isNull()) return;
    // 光标后的内容移到新图之后。连续粘贴或多选文件时，从新位置继续插入。
    const int i = m_texts.indexOf(m_active);
    if (i < 0) return;
    const auto source = m_active->toPlainText();
    const auto offset = m_active->textCursor().position();
    auto* after = createEditor();
    {
        QSignalBlocker left(m_active), right(after);
        if (offset < source.size()) {
            m_active->setPlainText(source.left(offset));
            after->setPlainText(source.mid(offset));
        }
    }
    m_pictures.insert(i, new Picture(m_images->image(), this));
    m_texts.insert(i + 1, after);
    arrange();
    focusEditor(after);
    updateRoute();
}

void TranslationComposer::removeImage(Picture* picture)
{
    const int i = m_pictures.indexOf(picture);
    if (m_busy || i < 0) return;
    m_pictures.removeAt(i);
    auto* before = m_texts[i];
    auto* after = m_texts.takeAt(i + 1);
    const auto prefix = before->toPlainText();
    {
        QSignalBlocker block(before);
        before->setPlainText(prefix + after->toPlainText());
        auto cursor = before->textCursor();
        cursor.setPosition(prefix.size());
        before->setTextCursor(cursor);
    }
    picture->hide();
    picture->deleteLater();
    after->hide();
    after->deleteLater();
    if (picture->image.cacheKey() == m_images->image().cacheKey()) m_images->setImage({});
    arrange();
    focusEditor(before);
    updateRoute();
}

void TranslationComposer::moveImage(Picture* picture, int direction)
{
    const int i = m_pictures.indexOf(picture);
    if (m_busy || i < 0) return;
    auto* crossed = m_texts[direction < 0 ? i : i + 1];
    auto* other = m_texts[direction < 0 ? i + 1 : i];
    if (!crossed->document()->isEmpty()) {
        // 每次跨过一个以空行分隔的段落，这样图片前移再后移可回到两段之间。
        const auto text = crossed->toPlainText();
        const auto adjacent = other->toPlainText();
        const auto boundary = direction < 0 ? text.lastIndexOf("\n\n") : text.indexOf("\n\n");
        const auto paragraph = boundary < 0 ? text :
            direction < 0 ? text.mid(boundary + 2) : text.left(boundary);
        const auto rest = boundary < 0 ? QString() :
            direction < 0 ? text.left(boundary) : text.mid(boundary + 2);
        QSignalBlocker a(crossed), b(other);
        other->setPlainText(adjacent.isEmpty() ? paragraph :
            direction < 0 ? paragraph + "\n\n" + adjacent : adjacent + "\n\n" + paragraph);
        crossed->setPlainText(rest);
    } else if (i + direction >= 0 && i + direction < m_pictures.size()) {
        m_pictures.swapItemsAt(i, i + direction);
    } else return;
    arrange();
    m_active = m_texts[m_pictures.indexOf(picture) + 1];
    m_scroll->ensureWidgetVisible(picture, 0, 4);
    emit draftChanged();
}

void TranslationComposer::arrange()
{
    while (m_body->count()) delete m_body->takeAt(0);
    QWidget* previous = nullptr;
    for (int i = 0; i < m_texts.size(); ++i) {
        auto* text = m_texts[i];
        const bool last = i == m_pictures.size();
        text->setSection(hasImage(), last);
        const QString hint = m_images->isScreenshot() ?
                             (!hasImage() ? "输入或粘贴文字…" : i == 0 ? "在截图前输入文字…" : "在截图后输入文字…") :
                             !hasImage() ? "输入或粘贴文字、截图，也可以拖入图片…" :
                             i == 0 ? "在图片前输入文字…" :
                             last ? "继续输入文字或粘贴截图…" : "在两张图之间输入文字…";
        text->setAccessibleName(QString("原文 %1").arg(i + 1));
        text->setPlaceholderText(hint);
        m_body->addWidget(text, last ? 1 : 0);
        text->show();
        if (previous) setTabOrder(previous, text);
        if (last) break;
        auto* picture = m_pictures[i];
        m_body->addWidget(picture);
        picture->show();
        const auto label = m_images->isScreenshot() ? QStringLiteral("原始截图") : QString("图片 %1").arg(i + 1);
        picture->number->setText(label);
        picture->ocr->setAccessibleName(label + "的 OCR 原文");
        setTabOrder(text, picture->ocr);
        previous = picture->ocr;
    }
    setBottomLayout(m_bottom);
    m_imageBar->setVisible(hasImage());
    if (m_order) m_order->setText(QString("%1 张图片 · 从上到下翻译").arg(imageCount()));
    updateOrder();
}

void TranslationComposer::updateOrder()
{
    if (m_images->isScreenshot()) return;
    for (int i = 0; i < m_pictures.size(); ++i) {
        auto* picture = m_pictures[i];
        picture->up->setEnabled(!m_busy && (i > 0 || !m_texts[i]->document()->isEmpty()));
        picture->down->setEnabled(!m_busy && (i + 1 < m_pictures.size() || !m_texts[i + 1]->document()->isEmpty()));
    }
}

void TranslationComposer::updateRoute()
{
    if (!hasImage()) {
        QSignalBlocker block(m_route);
        m_route->setCurrentIndex(m_allowed && m_preferImage ? 1 : 0);
    }
    for (auto* picture : m_pictures) {
        picture->panel->setVisible(!sendsImage());
        if (sendsImage()) {
            ++picture->revision;
            picture->pending = false;
        } else if (!picture->pending && !picture->attempted) {
            queueRecognition(picture);
        }
        picture->updateControls(m_busy);
    }
    emit draftChanged();
    runNext();
}

void TranslationComposer::queueRecognition(Picture* picture)
{
    picture->missingPacks = !LanguagePacks::ready(LanguagePacks::directory(m_settings->ocr_tessdata_dir),
                                                m_settings->ai_ocr_langs);
    picture->retry->setToolTip(picture->missingPacks ? "配置 OCR 语言包" : "重新识别");
    picture->retry->setAccessibleName(picture->retry->toolTip());
    picture->pending = !picture->missingPacks;
    picture->attempted = picture->missingPacks;
    picture->ocr->setPlaceholderText(picture->missingPacks
        ? "缺少 OCR 语言包，点击刷新按钮配置，或手动输入原文。" : "等待本地识别…");
    picture->updateControls(m_busy);
}

void TranslationComposer::runNext()
{
    if (m_workerRunning) return;
    for (auto* picture : m_pictures) {
        if (!picture->pending) continue;
        m_workerRunning = true;
        picture->ocr->setPlaceholderText("正在本地识别…");
        // 只运行一个引擎。移动不影响归属，删除或切换到直传后丢弃旧回调。
        recognizeImageAsync(this, picture->image.toImage(), m_settings->ai_ocr_langs, m_settings->ocr_tessdata_dir,
            [this, item = QPointer<Picture>(picture), revision = picture->revision](const OcrResult& result) {
                m_workerRunning = false;
                if (item && m_pictures.contains(item.data()) && item->revision == revision) {
                    if (result.error.isEmpty()) {
                        item->ocr->setPlainText(result.text);
                        item->ocr->setPlaceholderText("输入识别到的原文…");
                    } else {
                        item->ocr->setPlaceholderText(result.error + "，可手动输入或重新识别。");
                        if (!item->ocr->document()->isEmpty())
                            ElaMessageBar::warning(ElaMessageBarType::TopRight, "识别失败", result.error, 3000, this);
                    }
                    item->pending = false;
                    item->attempted = true;
                    item->updateControls(m_busy);
                    if (!recognizing()) emit recognitionFinished(result.error.isEmpty() && canTranslate());
                }
                runNext();
            });
        return;
    }
}

void TranslationComposer::dragEnterEvent(QDragEnterEvent* event)
{
    if (m_images->accepts(event->mimeData())) {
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
