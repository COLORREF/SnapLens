#include "ocr_window.h"
#include "ocr_engine.h"
#include "../settings.h"
#include "../notify/notify_manager.h"
#include "../ui/image_input.h"
#include "../ui/snapkit.h"
#include "language_packs.h"

#include <QClipboard>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QThread>
#include <QVBoxLayout>
#include <QDir>

using namespace SnapUi;

// ============================================================================
// OcrWorker
// ============================================================================

OcrWorker::OcrWorker(const QImage& image, const QString& ocrLangs,
                     const QString& tessdataDir,
                     QObject* parent)
    : QObject(parent)
    , m_image(image)
    , m_ocrLangs(ocrLangs)
    , m_tessdataDir(tessdataDir)
{
}

void OcrWorker::process()
{
    const auto result = recognizeImage(m_image, m_ocrLangs, m_tessdataDir);
    if (result.error.isEmpty()) emit finished(result.text);
    else emit error(result.error);
}

// ============================================================================
// OcrWindow
// ============================================================================

OcrWindow::OcrWindow(const QPixmap& pixmap, Settings* settings,
                     NotifyManager* notifyManager, QWidget* parent)
    : ElaWindow(parent)
{
    setWindowTitle("SnapLens · OCR 识别");
    resize(1120, 700);
    setMinimumSize(820, 520);
    setIsNavigationBarEnable(false);
    setIsStayTop(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setIsDefaultClosed(false);
    connect(this, &ElaWindow::closeButtonClicked, this, [this] { close(); });

    m_page = new OcrPage(settings, notifyManager, nullptr, this);
    addCentralWidget(m_page);
    setCurrentStackIndex(1);
    m_page->input()->setImage(pixmap);
    polishPopup(this);
}

void OcrWindow::closeEvent(QCloseEvent* event)
{
    emit closed();
    ElaWindow::closeEvent(event);
}

OcrPage::OcrPage(Settings* settings, NotifyManager* notifyManager, CaptureOptions* options, QWidget* parent)
    : QWidget(parent), m_settings(settings), m_notifyManager(notifyManager)
{
    this->setWindowTitle("OCR 识别");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(Dim::PageHMargin, 16, Dim::PageHMargin, 16);
    root->setSpacing(14);

    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(16);
    headerRow->addWidget(pageHeader(
        "OCR 文字识别",
        "在本机提取图片中的文字，无需配置 AI。",
        this), 1);
    if (options) {
        auto* configure = secondaryButton("OCR 设置", this);
        connect(configure, &QPushButton::clicked, this, [this] { emit settingsRequested("ocr"); });
        headerRow->addWidget(configure, 0, Qt::AlignBottom);
    }
    m_retry = secondaryButton("重新识别", this);
    m_retry->setEnabled(false);
    connect(m_retry, &QPushButton::clicked, this, &OcrPage::startOcr);
    headerRow->addWidget(m_retry, 0, Qt::AlignBottom);

    m_copyBtn = primaryButton("复制识别结果", this);
    m_copyBtn->setEnabled(false);
    connect(m_copyBtn, &QPushButton::clicked, this, &OcrPage::copyResult);
    headerRow->addWidget(m_copyBtn, 0, Qt::AlignBottom);
    root->addLayout(headerRow);

    auto* workspace = new Card(this);
    auto* workspaceLayout = new QVBoxLayout(workspace);
    workspaceLayout->setContentsMargins(10, 10, 10, 10);
    workspaceLayout->setSpacing(0);

    auto* splitter = new QSplitter(Qt::Horizontal, workspace);
    splitter->setChildrenCollapsible(false);

    m_input = new ImageInput(options, workspace);
    splitter->addWidget(m_input);
    connect(m_input, &ImageInput::imageChanged, this, &OcrPage::startOcr);

    auto* textPanel = new PanelCard("识别结果", {}, workspace);
    m_textEdit = new ElaPlainTextEdit();
    m_textEdit->setReadOnly(true);
    m_textEdit->setPlaceholderText("选图后自动识别，结果将显示在这里");
    textPanel->setContent(m_textEdit);
    splitter->addWidget(textPanel);

    splitter->setSizes({460, 560});
    workspaceLayout->addWidget(splitter);
    root->addWidget(workspace, 1);

    auto* statusRow = new QHBoxLayout();
    statusRow->setSpacing(8);
    m_progressRing = new ElaProgressRing(this);
    m_progressRing->setFixedSize(18, 18);
    m_progressRing->setBusyingWidth(3);
    m_progressRing->hide();
    statusRow->addWidget(m_progressRing);
    m_statusLabel = caption("等待选择图片", this);
    statusRow->addWidget(m_statusLabel);
    statusRow->addStretch();
    root->addLayout(statusRow);
}

void OcrPage::setBusy(bool busy)
{
    m_busy = busy;
    m_input->setBusy(busy);
    m_retry->setEnabled(!busy);
    m_progressRing->setIsBusying(busy);
    m_progressRing->setVisible(busy);
}

void OcrPage::startOcr()
{
    m_copyBtn->setEnabled(false);
    m_textEdit->clear();
    const auto langs = m_settings->ai_ocr_langs;
    const auto dir = m_settings->ocr_tessdata_dir;
    if (!LanguagePacks::ready(LanguagePacks::directory(dir), langs)) {
        setBusy(false);
        m_textEdit->setPlaceholderText("在 OCR 设置中启用语言包，保存后点击重新识别");
        m_statusLabel->setText("缺少 OCR 语言包");
        return;
    }
    setBusy(true);
    m_textEdit->setPlaceholderText("正在识别中，请稍候…");
    m_statusLabel->setText("正在本地识别 · " + langs);
    auto* thread = new QThread();
    auto* worker = new OcrWorker(m_input->image().toImage(), langs, dir);
    worker->moveToThread(thread);

    connect(thread, &QThread::started, worker, &OcrWorker::process);
    connect(worker, &OcrWorker::finished, this, &OcrPage::onResult);
    connect(worker, &OcrWorker::error, this, &OcrPage::onError);
    // quit() 线程安全，直接调用使收尾不依赖主线程事件循环仍在运行。
    connect(worker, &OcrWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(worker, &OcrWorker::error, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);

    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(qApp, &QCoreApplication::aboutToQuit, thread,
            [thread] { thread->wait(); });
    thread->start();
}

void OcrPage::onResult(const QString& text)
{
    m_textEdit->setPlainText(text);
    m_copyBtn->setEnabled(!text.isEmpty());
    m_statusLabel->setText("识别完成 · 可复制全文或选中部分文字");
    setBusy(false);
}

void OcrPage::onError(const QString& msg)
{
    m_textEdit->setPlainText(QString("[识别失败]\n%1").arg(msg));
    m_statusLabel->setText("识别失败");
    setBusy(false);
    ElaMessageBar::error(ElaMessageBarType::TopRight,
                         "OCR 识别失败", msg, 4200, this);
    if (m_notifyManager) {
        m_notifyManager->notify("ocr_fail", "OCR 识别失败", msg);
    }
}

void OcrPage::copyResult()
{
    QString text = m_textEdit->toPlainText();
    if (!text.isEmpty() && !text.startsWith("[识别失败]")) {
        QGuiApplication::clipboard()->setText(text);
        m_statusLabel->setText("识别结果已复制到剪贴板");
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               "已复制", "识别结果已放入剪贴板。", 1800, this);
    }
}
