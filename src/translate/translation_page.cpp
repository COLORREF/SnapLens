#include "translation_page.h"
#include "ai_model_selector.h"
#include "model_capabilities.h"
#include "translation_composer.h"
#include "translation_document.h"
#include "translation_task.h"
#include "notify/notify_manager.h"
#include "settings.h"
#include "ui/image_input.h"
#include "ui/snapkit.h"

#include <ElaScrollBar.h>
#include <QClipboard>
#include <QGuiApplication>
#include <QScrollBar>
#include <QShortcut>
#include <QTimer>
#include <QSplitter>
#include <QTextEdit>
#include <QUrl>

using namespace SnapUi;

namespace {
// 使用独立光标追加片段，保留用户正在查看的位置和选区。
template<class Editor>
void appendStream(Editor* editor, const QString& chunk)
{
    auto* bar = editor->verticalScrollBar();
    const int position = bar->value();
    const bool follow = position == bar->maximum() && !bar->isSliderDown()
                        && !editor->textCursor().hasSelection();
    QTextCursor tail(editor->document());
    tail.movePosition(QTextCursor::End);
    tail.insertText(chunk);
    bar->setValue(follow ? bar->maximum() : position);
}

QString recipient(const AiRequestOptions& ai)
{
    return ai.providerId + '\n' + ai.apiBase + '\n' + ai.model;
}
}

TranslationPage::TranslationPage(Settings* settings, NotifyManager* notify,
                                 CaptureOptions* options, QWidget* parent)
    : QWidget(parent), m_settings(settings), m_notify(notify),
      m_defaultLanguage(settings->ai_target_lang), m_standalone(!options)
{
    setWindowTitle("AI 翻译");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 14);
    root->setSpacing(12);
    buildHeader(root);
    m_splitter = new QSplitter(this);
    m_splitter->setObjectName("translationSplitter");
    m_splitter->setChildrenCollapsible(false);
    m_composer = new TranslationComposer(settings, options, m_splitter);
    setFocusProxy(m_composer);
    m_selector = new AiModelSelector(settings, m_composer);
    m_composer->footer()->addWidget(m_selector, 5);
    m_send = primaryButton("翻译", m_composer);
    m_send->setObjectName("startTranslation");
    m_send->setMinimumWidth(84);
    m_composer->footer()->addWidget(m_send);
    buildResult();
    root->addWidget(m_splitter, 1);
    m_status = caption("就绪", this);
    m_status->setObjectName("translationStatus");
    m_status->setWordWrap(true);
    root->addWidget(m_status);
    applyLayout(settings->layout_orientation, settings->main_split_ratio);
    connect(m_splitter, &QSplitter::splitterMoved, this, &TranslationPage::saveLayout);
    connect(m_selector, &AiModelSelector::settingsRequested, this, [this] {
        m_autoPending = false;
        emit settingsRequested("ai");
    });
    connect(m_composer, &TranslationComposer::ocrSettingsRequested, this, [this] {
        emit settingsRequested("ocr");
    });
    connect(m_selector, &AiModelSelector::modelChanged, this, &TranslationPage::updateModel);
    connect(m_composer, &TranslationComposer::clearRequested, this, &TranslationPage::clearWorkspace);
    connect(m_composer, &TranslationComposer::editPromptRequested, this, &TranslationPage::editPrompt);
    connect(m_composer, &TranslationComposer::draftChanged, this, [this] {
        m_autoPending = false;
        m_waitingForAi = false;
        m_selector->setMode(mode());
        clearResults();
        updateControls();
        m_status->setText(m_composer->recognizing() ? "正在本地识别…" :
                          m_composer->hasImage() && !m_composer->canTranslate() ?
                              (m_standalone ? "请补全截图的 OCR 原文" : "请补全每张图片的 OCR 原文，或移除空白图片") :
                          m_composer->hasImage() ? "图片已就绪，尚未发送" : "就绪");
    });
    connect(m_composer, &TranslationComposer::recognitionFinished, this, [this](bool success) {
        const bool automatic = m_autoPending && success && mode() == Mode::Ocr;
        m_autoPending = false;
        updateControls();
        m_status->setText(success ? "识别完成，可核对或修改原文" : "请核对 OCR 原文，补全空白内容后再翻译");
        if (automatic) {
            // 本地识别期间，另一个窗口可能已经切换了服务或模型。
            if (recipient(AiRequestOptions::forModel(*m_settings, m_selector->currentRef())) == m_recipient) onTranslate();
            else {
                m_selector->refresh();
                m_status->setText("接收方已更改，请核对后点击翻译");
            }
        }
    });
    for (auto* combo : {m_language, m_scenario}) {
        connect(combo, &QComboBox::currentTextChanged, this, [this] {
            m_autoPending = false;
            updateControls();
        });
    }
    connect(m_send, &QPushButton::clicked, this, &TranslationPage::onTranslate);
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto* shortcut = new QShortcut(QKeySequence(Qt::CTRL | key), this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, [this] {
            if (!m_service && m_composer->sendsImage()) {
                m_status->setText("请核对接收方，点击「发送原图」确认上传");
                m_send->setFocus();
            } else if (m_send->isEnabled()) onTranslate();
        });
    }
    updateModel(m_selector->currentRef());
}

void TranslationPage::buildHeader(QVBoxLayout* layout)
{
    auto* header = new QHBoxLayout();
    header->setSpacing(10);
    header->addWidget(pageTitle("AI 翻译", this), 1);
    m_scenario = new ElaComboBox(this);
    m_scenario->setObjectName("translationScenario");
    m_scenario->setAccessibleName("翻译场景");
    m_scenario->addItems({"通用场景", "计算机 / IT", "医学", "金融经济", "法律", "学术论文", "文学"});
    m_scenario->setMinimumWidth(138);
    header->addWidget(m_scenario);
    header->addWidget(detailText("译为", this));
    m_language = new ElaComboBox(this);
    m_language->setObjectName("translationLanguage");
    m_language->setAccessibleName("目标语言");
    m_language->setEditable(true);
    m_language->addItems({"简体中文", "繁体中文", "繁体中文（台湾）", "繁体中文（香港）",
                          "英语", "日语", "韩语", "法语", "德语", "西班牙语", "葡萄牙语",
                          "俄语", "阿拉伯语", "泰语", "越南语", "意大利语", "荷兰语",
                          "波兰语", "土耳其语", "印地语"});
    m_language->setCurrentText(m_defaultLanguage);
    m_language->setMinimumWidth(152);
    header->addWidget(m_language);
    m_layout = secondaryButton({}, this);
    m_layout->setObjectName("translationLayout");
    connect(m_layout, &QPushButton::clicked, this, [this] {
        applyLayout(m_splitter->orientation() != Qt::Horizontal, 0.5);
        saveLayout();
    });
    header->addWidget(m_layout);
    auto* reset = iconButton(ElaIconType::ArrowRotateRight, "还原左右布局与分栏比例", this);
    reset->setFocusPolicy(Qt::StrongFocus);
    reset->setAccessibleName(reset->toolTip());
    connect(reset, &QToolButton::clicked, this, [this] {
        applyLayout(true, 0.5);
        saveLayout();
    });
    header->addWidget(reset);
    layout->addLayout(header);
}

void TranslationPage::buildResult()
{
    m_result = new Card(m_splitter);
    auto* body = new QVBoxLayout(m_result);
    body->setContentsMargins(14, 10, 14, 12);
    auto* row = new QHBoxLayout();
    row->addWidget(cardTitle("译文", m_result), 1);
    m_markdown = new ElaCheckBox("Markdown", m_result);
    m_markdown->setObjectName("translationMarkdown");
    m_markdown->setToolTip("翻译完成后将代码、列表和表格渲染为富文本");
    row->addWidget(m_markdown);
    m_copy = subtleButton("复制译文", m_result);
    m_copy->setEnabled(false);
    row->addWidget(m_copy);
    body->addLayout(row);
    m_target = new QTextEdit(m_result);
    m_target->setObjectName("translationResult");
    m_target->setAccessibleName("译文");
    m_target->setDocument(new TranslationDocument(m_target));
    m_target->setReadOnly(true);
    m_target->setUndoRedoEnabled(false);
    m_target->setFrameShape(QFrame::NoFrame);
    m_target->viewport()->setAutoFillBackground(false);
    m_target->setMinimumSize(80, 44);
    auto font = m_target->font();
    font.setPixelSize(16);
    m_target->document()->setDefaultFont(font);
    m_target->setPlaceholderText("译文将在这里显示…");
    body->addWidget(m_target, 3);
    m_fold = subtleButton("展开 AI 思考", m_result);
    m_fold->setObjectName("translationThinkingToggle");
    m_fold->setCheckable(true);
    m_fold->hide();
    body->addWidget(m_fold, 0, Qt::AlignLeft);
    m_think = new ElaPlainTextEdit(m_result);
    m_think->setObjectName("translationThinkingText");
    m_think->setAccessibleName("AI 思考");
    m_think->setReadOnly(true);
    m_think->setUndoRedoEnabled(false);
    // Ela 在滚动范围改变时会停止缓动。流式换行期间让滚轮立即生效。
    if (auto* bar = qobject_cast<ElaScrollBar*>(m_think->verticalScrollBar()))
        bar->setIsSmoothScroll(false);
    m_think->setMinimumHeight(45);
    m_think->hide();
    body->addWidget(m_think, 2);
    connect(m_fold, &QPushButton::toggled, this, [this](bool expanded) {
        m_think->setVisible(expanded);
        if (expanded) {
            // 展开后等布局确定视口高度，再定位到最近的片段。
            QTimer::singleShot(0, m_think, [this] {
                auto* bar = m_think->verticalScrollBar();
                if (!bar->isSliderDown() && !m_think->textCursor().hasSelection())
                    bar->setValue(bar->maximum());
            });
        }
        m_fold->setText(expanded ? "收起 AI 思考" : "展开 AI 思考");
    });
    connect(m_markdown, &QCheckBox::toggled, this, &TranslationPage::renderResult);
    connect(m_copy, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_target->toPlainText());
        m_status->setText("译文已复制到剪贴板");
    });
}

void TranslationPage::applyLayout(bool horizontal, double ratio)
{
    m_splitter->setOrientation(horizontal ? Qt::Horizontal : Qt::Vertical);
    m_splitter->insertWidget(0, horizontal ? static_cast<QWidget*>(m_composer) : m_result);
    m_composer->setBottomLayout(!horizontal);
    m_layout->setText(horizontal ? "底部输入" : "左右对照");
    const int first = qRound(1000 * qBound(0.2, ratio, 0.8));
    m_splitter->setSizes({first, 1000 - first});
}

void TranslationPage::saveLayout()
{
    if (m_standalone) return;
    const auto sizes = m_splitter->sizes();
    const int total = sizes.value(0) + sizes.value(1);
    m_settings->layout_orientation = m_splitter->orientation() == Qt::Horizontal;
    m_settings->main_split_ratio = total ? double(sizes.value(0)) / total : 0.5;
    m_settings->save();
}

TranslationPage::~TranslationPage()
{
    prepareForQuit();
}

ImageInput* TranslationPage::input() const { return m_composer->input(); }
bool TranslationPage::isBusy() const { return m_service || m_composer->recognizing(); }

void TranslationPage::prepareForQuit()
{
    m_autoPending = false;
    releaseTranslationTask(m_service, this);
}

void TranslationPage::setCapture(const QPixmap& image, bool autoTranslate)
{
    input()->setImage(image);
    m_autoPending = autoTranslate && !m_settings->ai_prefer_image && m_standalone
        && m_composer->recognizing() && m_composer->imageCount() == 1 && m_composer->parts().size() == 1;
}

TranslationPage::Mode TranslationPage::mode() const
{
    if (!m_composer->hasImage()) return Mode::Text;
    return m_composer->sendsImage() ? Mode::Image : Mode::Ocr;
}

void TranslationPage::onSettingsSaved(const SettingsChanges& changes)
{
    if (changes.translation || changes.ocr || m_waitingForAi) {
        refreshSettings();
        return;
    }
    // 文件可以直接补到原目录。只恢复缺包且仍为空的原文，保留正在识别的截图及其翻译意图。
    m_composer->retryMissingLanguagePacks();
}

void TranslationPage::refreshSettings()
{
    m_autoPending = false;
    if (m_service) {
        m_refreshPending = true;
        return;
    }
    m_refreshPending = false;
    if (m_defaultLanguage != m_settings->ai_target_lang) {
        m_defaultLanguage = m_settings->ai_target_lang;
        m_language->setCurrentText(m_defaultLanguage);
    }
    const bool resume = m_waitingForAi;
    // 刷新服务配置时仍在编辑同一份草稿。切换输入方式和清空工作区才重置临时选择。
    m_selector->refresh();
    m_composer->refreshSettings();
    if (resume && AiRequestOptions::forModel(*m_settings, m_selector->currentRef()).isConfigured()) {
        m_waitingForAi = false;
        m_status->setText("AI 服务已配置，请核对内容后点击翻译");
        emit configurationReady();
    }
}

void TranslationPage::updateModel(const AiModelRef& ref)
{
    if (m_service) {
        m_refreshPending = true;
        return;
    }
    const auto ai = AiRequestOptions::forModel(*m_settings, ref);
    if (m_recipient != recipient(ai)) m_autoPending = false;
    m_recipient = recipient(ai);
    const auto caps = ModelCapabilities::suggestions(ai.modelMetadata, ai.apiBase, ai.model);
    m_unknown = !caps.imageInput.has_value();
    m_destination = ai.isConfigured() ? ai.providerName + " · " + QUrl(ai.apiBase).toString(QUrl::RemoveUserInfo | QUrl::RemovePath
        | QUrl::RemoveQuery | QUrl::RemoveFragment) : QString();
    // 文字或 OCR 模型不支持图片时，仍允许切换到单独配置的视觉模型。
    bool imageAllowed = caps.imageInput != false;
    if (mode() != Mode::Image) {
        const auto imageRef = m_settings->ai.forMode(Mode::Image);
        if (!(imageRef == ref)) {
            const auto target = AiRequestOptions::forModel(*m_settings, imageRef);
            imageAllowed = !imageRef.providerId.isEmpty() &&
                ModelCapabilities::suggestions(target.modelMetadata, target.apiBase, target.model).imageInput != false;
        }
    }
    m_composer->setImageAllowed(imageAllowed);
    updateControls();
}

void TranslationPage::updateControls()
{
    const bool sending = !m_service.isNull();
    m_composer->setRecipient(m_destination, m_unknown);
    m_composer->setPromptEdited(!m_instructions.isEmpty() || !m_templates[size_t(mode())].isEmpty());
    m_send->setEnabled(sending || (m_composer->canTranslate() && !m_language->currentText().trimmed().isEmpty()));
    m_send->setText(sending ? "停止翻译" : mode() == Mode::Image ? "发送原图" :
                    m_translation.isEmpty() ? "翻译" : "重新翻译");
    m_send->setToolTip(!sending && mode() == Mode::Image ? "确认将完整原图发送给所选模型并翻译" : "Ctrl+Enter");
}

void TranslationPage::clearResults()
{
    m_translation.clear();
    m_target->clear();
    m_think->clear();
    m_fold->setChecked(false);
    m_fold->hide();
    m_copy->setEnabled(false);
}

void TranslationPage::renderResult()
{
    if (m_service || m_translation.isEmpty()) return;
    if (m_markdown->isChecked())
        m_target->document()->setMarkdown(m_translation, TranslationDocument::features());
    else m_target->setPlainText(m_translation);
}

void TranslationPage::setBusy(bool busy)
{
    m_composer->setBusy(busy);
    m_selector->setEnabled(!busy);
    m_language->setEnabled(!busy);
    m_scenario->setEnabled(!busy);
    m_markdown->setEnabled(!busy);
    if (!busy && m_refreshPending) refreshSettings();
    updateControls();
}

void TranslationPage::stop()
{
    m_autoPending = false;
    releaseTranslationTask(m_service, this);
    setBusy(false);
    m_status->setText("已停止翻译");
}

void TranslationPage::clearWorkspace()
{
    stop();
    m_templates = {};
    m_instructions.clear();
    m_composer->clear();
    m_selector->setMode(Mode::Text, true);
    m_status->setText("工作区已清空");
}

void TranslationPage::onTranslate()
{
    if (m_service) {
        stop();
        return;
    }
    if (!m_composer->canTranslate() || m_language->currentText().trimmed().isEmpty()) return;
    const bool image = m_composer->sendsImage();
    const auto previousRecipient = m_recipient;
    const auto ai = m_selector->snapshot();
    if (image && (!m_composer->sendsImage() || previousRecipient != recipient(ai))) {
        m_status->setText("接口、模型或输入方式已更改，请核对后重新点击翻译");
        return;
    }
    if (!ai.isConfigured()) {
        m_waitingForAi = true;
        m_status->setText("请配置 AI 服务，保存后继续翻译");
        emit settingsRequested("ai");
        return;
    }
    start(ai);
}

void TranslationPage::start(const AiRequestOptions& ai)
{
    m_waitingForAi = false;
    TranslationRequest request;
    request.mode = mode();
    request.language = m_language->currentText().trimmed();
    request.scenario = m_scenario->currentText();
    request.parts = m_composer->parts();
    request.instructions = m_instructions;
    request.promptTemplate = m_templates[size_t(request.mode)];
    if (request.promptTemplate.isEmpty())
        request.promptTemplate = TranslationRequest::defaultPrompt(*m_settings, request.mode);

    clearResults();
    m_status->setText(request.mode == Mode::Image ? "正在发送图片…" : "正在连接 AI 服务…");
    m_service = new TranslationService(request, ai);
    setBusy(true);
    // 已排队的信号不会因 disconnect 撤销，只接收当前任务的结果。
    connect(m_service, &TranslationService::translationDelta, this, [this](const QString& text) {
        if (!m_service || sender() != m_service.data()) return;
        appendStream(m_target, text);
        m_status->setText("正在翻译…");
    });
    connect(m_service, &TranslationService::thinkingDelta, this, [this](const QString& text) {
        if (!m_service || sender() != m_service.data()) return;
        appendStream(m_think, text);
        m_fold->show();
        m_status->setText("AI 正在思考…");
    });
    connect(m_service, &TranslationService::translated, this, [this, language = request.language](const QString& text) {
        if (!m_service || sender() != m_service.data()) return;
        m_service.clear();
        m_translation = text;
        if (m_markdown->isChecked() || m_target->toPlainText() != text)
            renderResult();
        m_copy->setEnabled(!text.isEmpty());
        setBusy(false);
        m_status->setText("翻译完成 · " + language);
        if (m_notify) m_notify->notify("translate_success", "AI 翻译", "翻译完成 · " + language);
    });
    connect(m_service, &TranslationService::error, this, [this](const QString& message) {
        if (!m_service || sender() != m_service.data()) return;
        m_service.clear();
        setBusy(false);
        m_target->setPlainText("[翻译失败]\n" + message);
        m_status->setText("翻译失败，可调整设置后重试");
        if (m_notify) m_notify->notify("translate_fail", "翻译失败", message);
    });
    connect(m_service, &QThread::finished, m_service, &QObject::deleteLater);
    m_service->start();
}

void TranslationPage::editPrompt()
{
    m_autoPending = false;
    const auto current = mode();
    const auto original = TranslationRequest::defaultPrompt(*m_settings, current);
    auto& custom = m_templates[size_t(current)];
    ElaDialog dialog(this);
    dialog.setWindowTitle("本次翻译");
    dialog.setIsDefaultClosed(false);
    dialog.setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    connect(&dialog, &ElaDialog::closeButtonClicked, &dialog, &QDialog::reject);
    auto* body = new QVBoxLayout(&dialog);
    body->setSpacing(10);
    body->addWidget(cardTitle("补充要求", &dialog));
    auto* extra = new ElaPlainTextEdit(&dialog);
    extra->setObjectName("translationInstructions");
    extra->setPlaceholderText("例如，保留产品名，使用简短的界面文案。");
    extra->setPlainText(m_instructions);
    body->addWidget(extra, 1);
    body->addWidget(cardTitle(current == Mode::Text ? "文字提示词" :
                              current == Mode::Ocr ? "OCR 提示词" : "原图提示词", &dialog));
    body->addWidget(caption(current == Mode::Text
        ? "可用占位符  {target_lang}  {scenario}  {source_text}"
        : "可用占位符  {target_lang}  {scenario}，原文会单独发送", &dialog));
    auto* prompt = new ElaPlainTextEdit(&dialog);
    prompt->setObjectName("translationTemplate");
    prompt->setPlainText(custom.isEmpty() ? original : custom);
    body->addWidget(prompt, 3);
    auto* row = new QHBoxLayout();
    auto* reset = secondaryButton("还原模板", &dialog);
    auto* cancel = secondaryButton("取消", &dialog);
    auto* apply = primaryButton("应用", &dialog);
    row->addWidget(reset);
    row->addStretch();
    row->addWidget(cancel);
    row->addWidget(apply);
    body->addLayout(row);
    connect(reset, &QPushButton::clicked, prompt, [prompt, original] { prompt->setPlainText(original); });
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(apply, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.resize(570, 480);
    if (dialog.exec() != QDialog::Accepted) return;
    const auto value = prompt->toPlainText();
    custom = value.trimmed().isEmpty() || value == original ? QString() : value;
    m_instructions = extra->toPlainText().trimmed();
    updateControls();
}
