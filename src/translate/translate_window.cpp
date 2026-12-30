#include "translate_window.h"
#include "translator.h"
#include "model_capabilities.h"
#include "ocr/language_packs.h"
#include <QStandardItemModel>
#include <QUrl>
#include "ai_model_selector.h"
#include "translation_task.h"
#include "../settings.h"
#include "../notify/notify_manager.h"
#include "../ui/image_input.h"
#include "../ui/snapkit.h"
#include <QSignalBlocker>

#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QStackedWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QClipboard>

using namespace SnapUi;

static const QStringList TARGET_LANGUAGES = {
    "简体中文", "繁體中文", "English", "日本語", "한국어",
    "Français", "Deutsch", "Español", "Português", "Русский",
    "Italiano", "العربية", "हिन्दी", "ไทย", "Tiếng Việt"
};

TranslateWindow::TranslateWindow(const QPixmap& pixmap, Settings* settings,
                                 bool autoTranslate, NotifyManager* notifyManager,
                                 QWidget* parent)
    : ElaWindow(parent)
{
    setWindowTitle("SnapLens · 截图翻译");
    resize(1200, 760);
    setMinimumSize(900, 560);
    setIsNavigationBarEnable(false);
    setIsStayTop(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setIsDefaultClosed(false);
    connect(this, &ElaWindow::closeButtonClicked, this, [this] { close(); });

    m_page = new ImageTranslationPage(settings, notifyManager, nullptr, this);
    addCentralWidget(m_page);
    setCurrentStackIndex(1);
    connect(m_page, &ImageTranslationPage::settingsRequested, this, &TranslateWindow::settingsRequested);
    m_page->input()->setImage(pixmap);
    const bool ready = LanguagePacks::ready(LanguagePacks::directory(settings->ocr_tessdata_dir),
                                            settings->ai_ocr_langs);
    if (autoTranslate && !settings->ai_prefer_image && ready) {
        m_page->startTranslation();
    }
}

void TranslateWindow::closeEvent(QCloseEvent* event)
{
    m_page->prepareForQuit();
    emit closed();
    ElaWindow::closeEvent(event);
}

ImageTranslationPage::~ImageTranslationPage()
{
    prepareForQuit();
}

void ImageTranslationPage::prepareForQuit()
{
    releaseTranslationTask(m_service, this);
}

ImageTranslationPage::ImageTranslationPage(Settings* settings, NotifyManager* notifyManager,
                                           CaptureOptions* options, QWidget* parent)
    : QWidget(parent), m_settings(settings), m_preferImage(settings->ai_prefer_image),
      m_defaultLanguage(settings->ai_target_lang), m_notifyManager(notifyManager)
{
    this->setWindowTitle("截图翻译");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(Dim::PageHMargin, 16, Dim::PageHMargin, 16);
    root->setSpacing(14);

    // ── 页头 ──
    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(16);
    headerRow->addWidget(pageHeader(
        "截图翻译",
        "选择模型和输入方式，确认后发送给 AI 翻译。",
        this), 1);
    auto* configure = secondaryButton("AI 设置", this);
    connect(configure, &QPushButton::clicked, this, [this] { emit settingsRequested("ai"); });
    headerRow->addWidget(configure, 0, Qt::AlignBottom);

    // 复制动作放在页头右侧，与"查看结果"这一主线动作区分开
    m_copyOcrBtn = secondaryButton("复制原文", this);
    m_copyOcrBtn->setEnabled(false);
    connect(m_copyOcrBtn, &QPushButton::clicked, this, &ImageTranslationPage::copyOcrText);
    headerRow->addWidget(m_copyOcrBtn, 0, Qt::AlignBottom);

    m_copyTransBtn = primaryButton("复制译文", this);
    m_copyTransBtn->setEnabled(false);
    connect(m_copyTransBtn, &QPushButton::clicked, this, &ImageTranslationPage::copyTranslated);
    headerRow->addWidget(m_copyTransBtn, 0, Qt::AlignBottom);
    root->addLayout(headerRow);

    // ── 命令区 ──
    auto* commandCard = new Card(this);
    auto* commandRoot = new QVBoxLayout(commandCard);
    commandRoot->setContentsMargins(16, 12, 16, 12);
    auto* toolbar = new QHBoxLayout;
    commandRoot->addLayout(toolbar);
    toolbar->setSpacing(10);
    toolbar->addWidget(detailText("目标语言", commandCard));

    m_langCombo = new ElaComboBox(commandCard);
    m_langCombo->setEditable(true);
    m_langCombo->addItems(TARGET_LANGUAGES);
    m_langCombo->setCurrentText(m_defaultLanguage);
    m_langCombo->setMinimumWidth(132);
    toolbar->addWidget(m_langCombo);
    toolbar->addWidget(detailText("输入方式", commandCard));
    m_input = new ElaComboBox(commandCard);
    m_input->setObjectName("screenshotInput");
    m_input->addItems({"发送 OCR 文字", "直接发送图片"});
    m_input->setMinimumWidth(152);
    m_input->setCurrentIndex(m_preferImage ? 1 : 0);
    toolbar->addWidget(m_input);
    toolbar->addStretch();

    m_translateBtn = primaryButton("重新翻译", commandCard);
    m_translateBtn->setEnabled(false);
    connect(m_translateBtn, &QPushButton::clicked, this, &ImageTranslationPage::startTranslation);
    toolbar->addWidget(m_translateBtn);
    m_aiSelector = new AiModelSelector(m_settings, commandCard);
    connect(m_aiSelector, &AiModelSelector::settingsRequested, this, [this] { emit settingsRequested("ai"); });
    m_translateBtn->setObjectName("screenshotTranslate");
    m_inputHint = detailText({}, commandCard);
    commandRoot->addWidget(m_inputHint);
    commandRoot->addWidget(m_aiSelector);
    connect(m_aiSelector, &AiModelSelector::modelChanged, this, &ImageTranslationPage::updateInput);
    connect(m_input, &QComboBox::currentIndexChanged, m_aiSelector, &AiModelSelector::refresh);
    updateInput(TranslationChoices::load(*m_settings).model);
    root->addWidget(commandCard);

    // ── 工作区：左图右文 ──
    auto* workspace = new Card(this);
    auto* workspaceLayout = new QVBoxLayout(workspace);
    workspaceLayout->setContentsMargins(10, 10, 10, 10);
    workspaceLayout->setSpacing(0);

    auto* splitter = new QSplitter(Qt::Horizontal, workspace);
    splitter->setChildrenCollapsible(false);

    auto* imagePanel = new ImagePanel(options, workspace);
    splitter->addWidget(imagePanel);
    m_imageInput = imagePanel->input();
    connect(m_imageInput, &ImageInput::imageChanged, this, [this] {
        m_waitingForAi = false;
        clearResults();
        m_transEdit->setPlaceholderText("核对输入方式和目标语言后点击翻译");
        m_statusLabel->setText("图片已就绪，尚未发送");
        setBusy(false);
    });

    auto* textPanel = new PanelCard("翻译结果", {}, workspace);
    m_pivot = new ElaPivot(textPanel);
    m_pivot->setTextPixelSize(15);
    m_pivot->setPivotSpacing(18);
    m_pivot->setMarkWidth(52);
    m_pivot->appendPivot("译文");
    m_pivot->appendPivot("OCR 原文");
    m_pivot->appendPivot("AI 思考");
    m_pivot->setCurrentIndex(0);

    m_stack = new QStackedWidget(textPanel);

    m_transEdit = new ElaPlainTextEdit();
    m_transEdit->setReadOnly(true);
    m_transEdit->setPlaceholderText("截图或选择图片后，在这里查看译文");
    m_stack->addWidget(m_transEdit);

    m_ocrEdit = new ElaPlainTextEdit();
    m_ocrEdit->setReadOnly(true);
    m_ocrEdit->setPlaceholderText("识别到的原文将显示在此处…");
    m_stack->addWidget(m_ocrEdit);

    m_thinkEdit = new ElaPlainTextEdit();
    m_thinkEdit->setReadOnly(true);
    m_thinkEdit->setPlaceholderText("AI 思考过程将在此处显示…");
    m_stack->addWidget(m_thinkEdit);

    connect(m_pivot, &ElaPivot::pivotClicked, m_stack, &QStackedWidget::setCurrentIndex);

    textPanel->addContentWidget(m_pivot);
    textPanel->setContent(m_stack);
    splitter->addWidget(textPanel);

    splitter->setSizes({520, 660});
    workspaceLayout->addWidget(splitter);
    root->addWidget(workspace, 1);

    // ── 状态栏 ──
    auto* statusRow = new QHBoxLayout();
    statusRow->setSpacing(8);
    m_progressRing = new ElaProgressRing(this);
    m_progressRing->setFixedSize(18, 18);
    m_progressRing->setBusyingWidth(3);
    m_progressRing->setIsBusying(true);
    statusRow->addWidget(m_progressRing);
    m_statusLabel = caption("等待选择图片", this);
    statusRow->addWidget(m_statusLabel);
    statusRow->addStretch();
    root->addLayout(statusRow);
    setBusy(false);
}

void ImageTranslationPage::refreshSettings()
{
    if (m_translating) {
        m_refreshPending = true;
        return;
    }
    m_refreshPending = false;
    if (m_defaultLanguage != m_settings->ai_target_lang) {
        m_defaultLanguage = m_settings->ai_target_lang;
        m_langCombo->setCurrentText(m_defaultLanguage);
    }
    if (m_preferImage != m_settings->ai_prefer_image) {
        m_preferImage = m_settings->ai_prefer_image;
        const QSignalBlocker blocked(m_input);
        m_input->setCurrentIndex(m_preferImage ? 1 : 0);
    }
    m_aiSelector->refresh();
    if (m_waitingForAi && m_aiSelector->snapshot().isConfigured()) {
        m_waitingForAi = false;
        m_statusLabel->setText("AI 服务已配置，请核对模型和输入方式后点击翻译");
        emit configurationReady();
    }
}

void ImageTranslationPage::clearResults()
{
    m_copyTransBtn->setEnabled(false);
    m_copyOcrBtn->setEnabled(false);
    m_ocrText.clear();
    m_transEdit->clear();
    m_ocrEdit->clear();
    m_ocrEdit->setPlaceholderText("使用本地 OCR 时在这里查看原文");
    m_thinkEdit->clear();
    m_pivot->setCurrentIndex(0);
    m_stack->setCurrentIndex(0);
}

void ImageTranslationPage::updateInput(const QString& model)
{
    const auto ai = AiRequestOptions::fromSettings(*m_settings, model);
    const auto caps = ModelCapabilities::suggestions(ai.modelMetadata, ai.apiBase, model);
    auto* choices = qobject_cast<QStandardItemModel*>(m_input->model());
    if (choices) choices->item(1)->setEnabled(caps.imageInput != false);
    if (m_input->currentIndex() == 1 && caps.imageInput == false) {
        const QSignalBlocker blocked(m_input);
        m_input->setCurrentIndex(0);
    }
    const bool image = m_input->currentIndex() == 1;
    const QString support = caps.imageInput == false ? "模型声明不支持图片"
        : !caps.imageInput ? "图片能力未知，请确认模型支持视觉输入"
        : caps.imageSource == ModelCapabilities::Source::Upstream ? "接口声明支持图片" : "模型文档支持图片";
    m_imageRecipient = ai.apiBase + '\n' + model;
    const auto destination = QUrl(ai.apiBase).toString(QUrl::RemoveUserInfo | QUrl::RemovePath
                                                      | QUrl::RemoveQuery | QUrl::RemoveFragment);
    m_inputHint->setText(!ai.isConfigured() ? QStringLiteral("请先在 AI 设置中配置服务和模型")
                         : image ? QString("完整图片将发送到 %1，跳过 OCR · %2").arg(destination, support)
                               : QString("只向 %1 发送本地识别出的文字 · %2").arg(destination, support));
    if (!m_translating) m_translateBtn->setText(image ? "发送图片并翻译" : "识别并翻译");
}

void ImageTranslationPage::setBusy(bool busy)
{
    m_translating = busy;
    m_progressRing->setVisible(busy);
    m_progressRing->setIsBusying(busy);
    m_langCombo->setEnabled(!busy);
    m_input->setEnabled(!busy);
    m_aiSelector->setEnabled(!busy);
    m_imageInput->setBusy(busy);
    m_translateBtn->setEnabled(!m_imageInput->image().isNull());
    if (!busy && m_refreshPending) refreshSettings();
    m_translateBtn->setText(busy ? "停止翻译" : m_input->currentIndex() == 1 ? "发送图片并翻译" : "识别并翻译");
}

void ImageTranslationPage::launchService()
{
    const bool image = m_input->currentIndex() == 1;
    const auto previousRecipient = m_imageRecipient;
    const auto ai = m_aiSelector->snapshot();
    if (image && (previousRecipient != m_imageRecipient || m_input->currentIndex() != 1)) {
        m_statusLabel->setText("模型或接口已更改，请核对接收方和输入方式后重新点击翻译");
        return;
    }
    m_waitingForAi = !ai.isConfigured();
    if (m_waitingForAi) {
        m_statusLabel->setText("请配置 AI 接口和模型，保存后回到本页继续翻译");
        emit settingsRequested("ai");
        return;
    }
    if (!image && !LanguagePacks::ready(LanguagePacks::directory(m_settings->ocr_tessdata_dir),
                                        m_settings->ai_ocr_langs)) {
        m_statusLabel->setText("请在设置中启用 OCR 语言包，保存后可重新翻译");
        emit settingsRequested("ocr");
        return;
    }
    const auto lang = m_langCombo->currentText().trimmed();
    if (lang.isEmpty()) {
        m_statusLabel->setText("请填写目标语言");
        return;
    }
    clearResults();
    m_transEdit->setPlaceholderText("正在翻译中，请稍候…");
    setBusy(true);
    m_statusLabel->setText(image ? "正在发送图片…" : "正在本地识别…");
    m_ocrEdit->setPlaceholderText(image ? "本次直接发送图片，未运行 OCR" : "识别到的原文将显示在此处…");
    m_service = new TranslateService(m_imageInput->image().toImage(), lang, *m_settings, ai,
                                    image ? ScreenshotInput::Image : ScreenshotInput::OcrText);
    connect(m_service, &TranslateService::progress, this, [this](const QString& text) {
        if (!m_service || sender() != m_service.data()) return;
        m_transEdit->setPlainText(text);
        m_statusLabel->setText("正在翻译…");
    });
    connect(m_service, &TranslateService::translated, this, &ImageTranslationPage::onTranslated);
    connect(m_service, &TranslateService::ocrText, this, &ImageTranslationPage::onOcrText);
    connect(m_service, &TranslateService::thinking, this, &ImageTranslationPage::onThinking);
    connect(m_service, &TranslateService::error, this, &ImageTranslationPage::onError);
    connect(m_service, &QThread::finished, m_service, &QObject::deleteLater);
    m_service->start();
}

void ImageTranslationPage::startTranslation()
{
    if (m_imageInput->image().isNull()) return;
    if (m_translating) {
        releaseTranslationTask(m_service, this);
        setBusy(false);
        m_transEdit->setPlaceholderText("已停止翻译");
        m_statusLabel->setText("已停止翻译");
        return;
    }
    releaseTranslationTask(m_service, this);

    launchService();
}

void ImageTranslationPage::onTranslated(const QString& text)
{
    // disconnect 不能撤销已排队的信号，丢弃旧任务的回写。
    if (!m_service || sender() != m_service.data()) return;
    const auto language = m_langCombo->currentText().trimmed();
    setBusy(false);
    m_transEdit->setPlainText(text);
    m_copyTransBtn->setEnabled(!text.isEmpty());
    m_statusLabel->setText(
        QString("翻译完成 · 目标语言：%1").arg(language));
    if (m_notifyManager) {
        m_notifyManager->notify("translate_success", "AI 翻译",
            QString("翻译完成（%1）").arg(language));
    }
}

void ImageTranslationPage::onOcrText(const QString& text)
{
    // disconnect 不能撤销已排队的信号，丢弃旧任务的回写。
    if (!m_service || sender() != m_service.data()) return;
    m_ocrText = text;
    m_ocrEdit->setPlainText(text);
    m_copyOcrBtn->setEnabled(!text.isEmpty());
}

void ImageTranslationPage::onThinking(const QString& text)
{
    // disconnect 不能撤销已排队的信号，丢弃旧任务的回写。
    if (!m_service || sender() != m_service.data()) return;
    m_thinkEdit->setPlainText(text);
    if (!text.isEmpty()) m_statusLabel->setText("AI 正在思考…");
}

void ImageTranslationPage::onError(const QString& msg)
{
    // disconnect 不能撤销已排队的信号，丢弃旧任务的回写。
    if (!m_service || sender() != m_service.data()) return;
    setBusy(false);
    m_transEdit->setPlainText(QString("[翻译失败]\n%1").arg(msg));
    m_statusLabel->setText("翻译失败");
    ElaMessageBar::error(ElaMessageBarType::TopRight,
                         "截图翻译失败", msg, 4200, this);
    if (m_notifyManager) {
        m_notifyManager->notify("translate_fail", "AI 翻译失败", msg);
    }
}

void ImageTranslationPage::copyTranslated()
{
    QString text = m_transEdit->toPlainText();
    if (!text.isEmpty() && !text.startsWith("[翻译失败]")) {
        QGuiApplication::clipboard()->setText(text);
        m_statusLabel->setText("译文已复制到剪贴板");
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               "已复制", "译文已放入剪贴板。", 1800, this);
    }
}

void ImageTranslationPage::copyOcrText()
{
    if (!m_ocrText.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_ocrText);
        m_statusLabel->setText("OCR 原文已复制到剪贴板");
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               "已复制", "OCR 原文已放入剪贴板。", 1800, this);
    }
}
