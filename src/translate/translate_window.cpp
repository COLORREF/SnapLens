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
#include "../ui/zoomable_view.h"
#include "../ui/snapkit.h"
#include "../log/log_manager.h"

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
    , m_pixmap(pixmap)
    , m_settings(settings)
    , m_autoTranslate(autoTranslate)
    , m_notifyManager(notifyManager)
{
    setWindowTitle("SnapLens · 截图翻译");
    resize(1200, 760);
    setMinimumSize(900, 560);
    setIsNavigationBarEnable(false);
    setIsStayTop(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setIsDefaultClosed(false);
    connect(this, &ElaWindow::closeButtonClicked, this, [this] { close(); });

    buildUi();

    const bool ready = LanguagePacks::ready(LanguagePacks::directory(m_settings->ocr_tessdata_dir),
                                             m_settings->ai_ocr_langs);
    if (m_autoTranslate && !m_settings->ai_prefer_image && ready) {
        launchService();
    } else {
        setBusy(false);
        m_transEdit->setPlaceholderText("请选择输入方式和目标语言，再点击翻译");
        m_statusLabel->setText(ready ? "就绪" : "本地 OCR 未配置，可直接发图或配置语言包");
    }
    polishPopup(this);
}

TranslateWindow::~TranslateWindow()
{
    releaseTranslationTask(m_service, this);
}

bool TranslateWindow::isBusy() const
{
    return m_service && m_service->isRunning();
}

void TranslateWindow::buildUi()
{
    auto* central = new QWidget(this);
    central->setWindowTitle("截图翻译");
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(Dim::PageHMargin, 16, Dim::PageHMargin, 16);
    root->setSpacing(14);

    // ── 页头 ──
    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(16);
    headerRow->addWidget(pageHeader(
        "截图翻译",
        "左侧核对截图（滚轮缩放、拖动平移），右侧查看译文、OCR 原文与 AI 思考过程。",
        central), 1);
    headerRow->addStretch();

    // 复制动作放在页头右侧，与"查看结果"这一主线动作区分开
    m_copyOcrBtn = secondaryButton("复制原文", central);
    m_copyOcrBtn->setEnabled(false);
    connect(m_copyOcrBtn, &QPushButton::clicked, this, &TranslateWindow::copyOcrText);
    headerRow->addWidget(m_copyOcrBtn, 0, Qt::AlignBottom);

    m_copyTransBtn = primaryButton("复制译文", central);
    m_copyTransBtn->setEnabled(false);
    connect(m_copyTransBtn, &QPushButton::clicked, this, &TranslateWindow::copyTranslated);
    headerRow->addWidget(m_copyTransBtn, 0, Qt::AlignBottom);
    root->addLayout(headerRow);

    // ── 命令区 ──
    auto* commandCard = new Card(central);
    auto* commandRoot = new QVBoxLayout(commandCard);
    commandRoot->setContentsMargins(16, 12, 16, 12);
    auto* toolbar = new QHBoxLayout;
    commandRoot->addLayout(toolbar);
    toolbar->setSpacing(10);
    toolbar->addWidget(detailText("目标语言", commandCard));

    m_langCombo = new ElaComboBox(commandCard);
    m_langCombo->setEditable(true);
    m_langCombo->addItems(TARGET_LANGUAGES);
    const QString targetLang = m_settings ? m_settings->ai_target_lang : QStringLiteral("简体中文");
    const int idx = m_langCombo->findText(targetLang);
    if (idx >= 0) m_langCombo->setCurrentIndex(idx);
    else m_langCombo->setCurrentText(targetLang);
    m_langCombo->setMinimumWidth(140);
    connect(m_langCombo, &QComboBox::activated, this, [this] {
        if (m_autoTranslate && !m_translating && m_input->currentIndex() == 0) startTranslation();
    });
    toolbar->addWidget(m_langCombo);
    toolbar->addWidget(detailText("输入方式", commandCard));
    m_input = new ElaComboBox(commandCard);
    m_input->setObjectName("screenshotInput");
    m_input->addItems({"本地 OCR 文字", "直接发送截图"});
    m_input->setMinimumWidth(156);
    m_input->setCurrentIndex(m_settings->ai_prefer_image ? 1 : 0);
    toolbar->addWidget(m_input);
    toolbar->addStretch();

    m_translateBtn = primaryButton("重新翻译", commandCard);
    m_translateBtn->setEnabled(false);
    connect(m_translateBtn, &QPushButton::clicked, this, &TranslateWindow::startTranslation);
    toolbar->addWidget(m_translateBtn);
    m_aiSelector = new AiModelSelector(m_settings, commandCard);
    m_translateBtn->setObjectName("screenshotTranslate");
    m_inputHint = caption({}, commandCard);
    m_inputHint->setWordWrap(true);
    commandRoot->addWidget(m_inputHint);
    commandRoot->addWidget(m_aiSelector);
    connect(m_aiSelector, &AiModelSelector::modelChanged, this, &TranslateWindow::updateInput);
    connect(m_input, &QComboBox::currentIndexChanged, m_aiSelector, &AiModelSelector::refresh);
    updateInput(m_settings->ai_model);
    root->addWidget(commandCard);

    // ── 工作区：左图右文 ──
    auto* workspace = new Card(central);
    auto* workspaceLayout = new QVBoxLayout(workspace);
    workspaceLayout->setContentsMargins(10, 10, 10, 10);
    workspaceLayout->setSpacing(0);

    auto* splitter = new QSplitter(Qt::Horizontal, workspace);
    splitter->setChildrenCollapsible(false);

    auto* imagePanel = new PanelCard("截图预览",
                                     "滚轮缩放 · 按住拖动平移", workspace);
    m_imageView = new ZoomableView();
    m_imageView->setPixmap(m_pixmap);
    imagePanel->setContent(m_imageView);
    splitter->addWidget(imagePanel);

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
    m_stack->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; }"));

    m_transEdit = new ElaPlainTextEdit();
    m_transEdit->setReadOnly(true);
    m_transEdit->setPlaceholderText("正在翻译中，请稍候…");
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
    m_progressRing = new ElaProgressRing(central);
    m_progressRing->setFixedSize(18, 18);
    m_progressRing->setBusyingWidth(3);
    m_progressRing->setIsBusying(true);
    statusRow->addWidget(m_progressRing);
    m_statusLabel = caption("正在识别截图内容…", central);
    statusRow->addWidget(m_statusLabel);
    statusRow->addStretch();
    root->addLayout(statusRow);
    addCentralWidget(central);
    // Ela reserves stack 0 for navigation; this popup owns the added page at 1.
    setCurrentStackIndex(1);
}

void TranslateWindow::updateInput(const QString& model)
{
    const auto ai = AiRequestOptions::fromSettings(*m_settings, model);
    const auto caps = ModelCapabilities::suggestions(ai.modelMetadata, ai.apiBase, model);
    auto* choices = qobject_cast<QStandardItemModel*>(m_input->model());
    if (choices) choices->item(1)->setEnabled(caps.imageInput != false);
    if (m_input->currentIndex() == 1 && caps.imageInput == false) m_input->setCurrentIndex(0);
    const bool image = m_input->currentIndex() == 1;
    const QString support = caps.imageInput == false ? "模型声明不支持图片"
        : !caps.imageInput ? "图片能力未知，请确认模型支持视觉输入"
        : caps.imageSource == ModelCapabilities::Source::Upstream ? "接口声明支持图片" : "模型文档支持图片";
    m_imageRecipient = ai.apiBase + '\n' + model;
    const auto destination = QUrl(ai.apiBase).toString(QUrl::RemoveUserInfo | QUrl::RemovePath
                                                      | QUrl::RemoveQuery | QUrl::RemoveFragment);
    m_inputHint->setText(image ? QString("将把完整选区发送到 %1，跳过 OCR · %2").arg(destination, support)
                               : QString("只发送本地识别出的文字 · %1").arg(support));
    if (!m_translating) m_translateBtn->setText(image ? "发送截图并翻译" : "开始翻译");
}

void TranslateWindow::setBusy(bool busy)
{
    m_translating = busy;
    m_progressRing->setVisible(busy);
    m_progressRing->setIsBusying(busy);
    m_langCombo->setEnabled(!busy);
    m_input->setEnabled(!busy);
    m_aiSelector->setEnabled(!busy);
    m_translateBtn->setEnabled(true);
    m_translateBtn->setText(busy ? "停止翻译" : m_input->currentIndex() == 1 ? "发送截图并翻译" : "开始翻译");
}

void TranslateWindow::launchService()
{
    const bool image = m_input->currentIndex() == 1;
    const auto previousRecipient = m_imageRecipient;
    const auto ai = m_aiSelector->snapshot();
    if (image && (previousRecipient != m_imageRecipient || m_input->currentIndex() != 1)) {
        m_statusLabel->setText("模型或接口已更改，请核对接收方和输入方式后重新点击翻译");
        return;
    }
    if (!image && !LanguagePacks::ready(LanguagePacks::directory(m_settings->ocr_tessdata_dir),
                                        m_settings->ai_ocr_langs)) {
        m_statusLabel->setText("请在设置中启用 OCR 语言包，保存后可重新翻译");
        emit ocrSettingsRequested();
        return;
    }
    const auto lang = m_langCombo->currentText().trimmed();
    if (lang.isEmpty()) {
        m_statusLabel->setText("请填写目标语言");
        return;
    }
    m_copyTransBtn->setEnabled(false);
    m_copyOcrBtn->setEnabled(false);
    m_ocrText.clear();
    m_transEdit->clear();
    m_ocrEdit->clear();
    m_thinkEdit->clear();
    m_transEdit->setPlaceholderText("正在翻译中，请稍候…");
    setBusy(true);
    m_statusLabel->setText(image ? "正在发送截图…" : "正在识别截图…");
    m_ocrEdit->setPlaceholderText(image ? "本次直接发送截图，未运行 OCR" : "识别到的原文将显示在此处…");
    m_service = new TranslateService(m_pixmap.toImage(), lang, *m_settings, ai,
                                    image ? ScreenshotInput::Image : ScreenshotInput::OcrText);
    connect(m_service, &TranslateService::progress, this, [this](const QString& text) {
        if (!m_service || sender() != m_service.data()) return;
        m_transEdit->setPlainText(text);
        m_statusLabel->setText("正在翻译…");
    });
    connect(m_service, &TranslateService::translated, this, &TranslateWindow::onTranslated);
    connect(m_service, &TranslateService::ocrText, this, &TranslateWindow::onOcrText);
    connect(m_service, &TranslateService::thinking, this, &TranslateWindow::onThinking);
    connect(m_service, &TranslateService::error, this, &TranslateWindow::onError);
    connect(m_service, &QThread::finished, m_service, &QObject::deleteLater);
    m_service->start();
}

void TranslateWindow::startTranslation()
{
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

void TranslateWindow::onTranslated(const QString& text)
{
    // disconnect 不能撤销已排队的信号，丢弃旧任务的回写。
    if (!m_service || sender() != m_service.data()) return;
    setBusy(false);
    m_transEdit->setPlainText(text);
    m_copyTransBtn->setEnabled(!text.isEmpty());
    m_statusLabel->setText(
        QString("翻译完成 · 目标语言：%1").arg(m_langCombo->currentText().trimmed()));
    if (m_notifyManager) {
        m_notifyManager->notify("translate_success", "AI 翻译",
            QString("翻译完成（%1）").arg(m_langCombo->currentText().trimmed()));
    }
}

void TranslateWindow::onOcrText(const QString& text)
{
    // disconnect 不能撤销已排队的信号，丢弃旧任务的回写。
    if (!m_service || sender() != m_service.data()) return;
    m_ocrText = text;
    m_ocrEdit->setPlainText(text);
    m_copyOcrBtn->setEnabled(!text.isEmpty());
}

void TranslateWindow::onThinking(const QString& text)
{
    // disconnect 不能撤销已排队的信号，丢弃旧任务的回写。
    if (!m_service || sender() != m_service.data()) return;
    m_thinkEdit->setPlainText(text);
    if (!text.isEmpty()) m_statusLabel->setText("AI 正在思考…");
}

void TranslateWindow::onError(const QString& msg)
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

void TranslateWindow::copyTranslated()
{
    QString text = m_transEdit->toPlainText();
    if (!text.isEmpty() && !text.startsWith("[翻译失败]")) {
        QGuiApplication::clipboard()->setText(text);
        m_statusLabel->setText("译文已复制到剪贴板");
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               "已复制", "译文已放入剪贴板。", 1800, this);
    }
}

void TranslateWindow::copyOcrText()
{
    if (!m_ocrText.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_ocrText);
        m_statusLabel->setText("OCR 原文已复制到剪贴板");
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               "已复制", "OCR 原文已放入剪贴板。", 1800, this);
    }
}

void TranslateWindow::closeEvent(QCloseEvent* event)
{
    releaseTranslationTask(m_service, this);
    emit closed();
    ElaWindow::closeEvent(event);
}
