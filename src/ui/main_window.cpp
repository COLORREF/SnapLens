#include "main_window.h"
#include "../translate/translation_page.h"
#include "../translate/translate_window.h"
#include "../ocr/ocr_window.h"
#include "image_input.h"
#include "capture_options.h"
#include "../settings.h"
#include "../notify/notify_manager.h"
#include "../log/log_manager.h"
#include "snapkit.h"
#include "settings_view.h"
#include "home_tool_card.h"

#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QDialog>
#include <QSplitter>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QCloseEvent>
#include <QResizeEvent>
#include <QApplication>
#include <QShortcut>
#include <QTimer>
#include <QSystemTrayIcon>

using namespace SnapUi;

// ============================================================================
// CloseDialog
// ============================================================================

CloseDialog::CloseDialog(QWidget* parent)
    : ElaDialog(parent)
{
    setWindowTitle("关闭 SnapLens");
    setIsDefaultClosed(false);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);

    auto* layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->setSpacing(8);
    layout->addWidget(pageSubtitle("后台运行可保留截图快捷键和托盘入口。\n"
                                   "退出程序将停止所有任务。", this));
    m_remember = new ElaCheckBox("记住我的选择，下次不再询问", this);
    layout->addWidget(m_remember);

    auto* actions = new QHBoxLayout();
    actions->setSpacing(8);
    auto* cancel = secondaryButton("取消", this);
    auto* exitButton = secondaryButton("退出程序", this);
    auto* tray = primaryButton("后台运行", this);
    tray->setEnabled(QSystemTrayIcon::isSystemTrayAvailable());
    actions->addWidget(cancel);
    actions->addWidget(exitButton);
    actions->addWidget(tray);
    layout->addLayout(actions);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(exitButton, &QPushButton::clicked, this, [this] { done(false); });
    connect(tray, &QPushButton::clicked, this, [this] { done(true); });
    connect(this, &ElaDialog::closeButtonClicked, this, &QDialog::reject);
}

void CloseDialog::done(bool toTray)
{
    m_decided = true;
    m_result = toTray;
    accept();
}

std::pair<QVariant, bool> CloseDialog::ask(QWidget* parent)
{
    CloseDialog dlg(parent);
    dlg.exec();
    if (!dlg.m_decided)
        return {QVariant(), false};
    return {QVariant(dlg.m_result), dlg.m_remember->isChecked()};
}

// ============================================================================
// MainWindow
// ============================================================================

MainWindow::MainWindow(Settings* settings, NotifyManager* notifyManager,
                       CaptureOptions* options, QWidget* parent)
    : ElaWindow(parent)
    , m_captureOptions(options ? options : new CaptureOptions(settings, this))
    , m_settings(settings)
    , m_notifyManager(notifyManager)
{
    setWindowTitle("SnapLens");
    resize(1220, 800);
    setMinimumSize(900, 600);
    setNavigationBarWidth(226);
    const QPixmap appIcon = makeAppIcon();
    setWindowIcon(QIcon(appIcon));
    setUserInfoCardPixmap(appIcon);
    setUserInfoCardTitle("SnapLens");
    setUserInfoCardSubTitle("你的日常工具箱");
    setIsDefaultClosed(false);
    connect(this, &ElaWindow::closeButtonClicked, this, [this] { close(); });
    setIsAllowPageOpenInNewWindow(false);
    buildUi();
    polishPopup(this);
}

void MainWindow::buildUi()
{
    // 设置是窗口内的一个普通页面（挂在页脚节点上），不再是独立弹窗。
    m_settingsView = new SettingsView(m_settings, m_notifyManager, this);
    connect(m_settingsView, &SettingsView::settingsSaved, m_captureOptions, &CaptureOptions::refresh);
    connect(m_settingsView, &SettingsView::settingsSaved, this, &MainWindow::settingsSaved);

    m_tools = {
        {"translate", "文本翻译", "按领域与目标语言翻译文本",
            "支持自定义 AI 服务、流式输出和专业场景。", ElaIconType::Language,
            [this] {
                m_translationPage = new TranslationPage(m_settings, m_notifyManager, this);
                connect(m_translationPage, &TranslationPage::settingsRequested, this, &MainWindow::showSettings);
                connect(this, &MainWindow::settingsSaved, m_translationPage, &TranslationPage::refreshSettings);
                return m_translationPage;
            }},
        {"ocr", "OCR 文字识别", "从图片或截图中提取文字",
            "在本机识别，无需 AI 服务。", ElaIconType::Text,
            [this] {
                m_ocrPage = new OcrPage(m_settings, m_notifyManager, m_captureOptions, this);
                connect(m_ocrPage->input(), &ImageInput::captureRequested, this, &MainWindow::imageCaptureRequested);
                connect(m_ocrPage, &OcrPage::settingsRequested, this, &MainWindow::showSettings);
                return m_ocrPage;
            }},
        {"imageTranslate", "截图翻译", "用 AI 翻译截图或本地图片",
            "选择发送原图或 OCR 文字，可切换模型和深度思考。", ElaIconType::CameraViewfinder,
            [this] {
                m_imageTranslationPage = new ImageTranslationPage(m_settings, m_notifyManager, m_captureOptions, this);
                connect(m_imageTranslationPage->input(), &ImageInput::captureRequested, this, &MainWindow::imageCaptureRequested);
                connect(m_imageTranslationPage, &ImageTranslationPage::settingsRequested, this, &MainWindow::showSettings);
                connect(m_imageTranslationPage, &ImageTranslationPage::configurationReady, this, [this] {
                    if (m_settingsView->isVisible()) navigation(property("tool.imageTranslate").toString());
                });
                connect(this, &MainWindow::settingsSaved, m_imageTranslationPage, &ImageTranslationPage::refreshSettings);
                return m_imageTranslationPage;
            }},
    };
    QWidget* homePage = buildHomePage();
    addPageNode("首页", homePage, ElaIconType::House);
    for (const auto& tool : m_tools) {
        QWidget* page = tool.createPage();
        addPageNode(tool.title, page, tool.icon);
        setProperty(qPrintable("tool." + tool.id), page->property("ElaPageKey"));
    }
    addFooterNode("设置", m_settingsView, m_settingsKey, 0, ElaIconType::GearComplex);

    connect(this, &ElaWindow::userInfoCardClicked, this, [this, homePage] {
        navigation(homePage->property("ElaPageKey").toString());
    });
}

void MainWindow::showSettings(const QString& category)
{
    if (m_settingsKey.isEmpty()) return;
    if (!category.isEmpty()) m_settingsView->selectCategory(category);
    navigation(m_settingsKey);
}

QWidget* MainWindow::buildHomePage()
{
    auto* page = new SettingsPage("首页", "选择一个工具开始工作。需要的服务将在首次使用时提示配置。", this);
    page->bodyLayout()->setContentsMargins(Dim::PageHMargin, 24, Dim::PageHMargin, 24);
    page->addSection("所有工具", "点击卡片打开；悬浮或键盘聚焦可查看详细说明。");
    auto* gridHost = new QWidget(page);
    m_homeGrid = new QGridLayout(gridHost);
    m_homeGrid->setContentsMargins(0, 0, 0, 0);
    m_homeGrid->setHorizontalSpacing(14);
    m_homeGrid->setVerticalSpacing(14);
    for (const auto& tool : m_tools) {
        auto* card = new HomeToolCard(tool, gridHost);
        connect(card, &QPushButton::clicked, this, [this, id = tool.id] {
            navigation(property(qPrintable("tool." + id)).toString());
        });
        m_homeCards.append(card);
    }
    layoutHomeCards();
    page->addBlock(gridHost, 20);

    page->addSection("快捷操作");
    auto* quick = new Card(page);
    auto* quickLayout = new QVBoxLayout(quick);
    quickLayout->setContentsMargins(18, 16, 18, 16);
    quickLayout->setSpacing(12);
    auto* shortcutHint = detailText({}, quick);
    auto refreshShortcut = [this, shortcutHint] {
        shortcutHint->setText(QString("截图快捷键 %1   ·   框选后可复制、保存、钉图、识别或翻译")
            .arg(hotkeyText(m_settings->hotkey)));
    };
    refreshShortcut();
    connect(this, &MainWindow::settingsSaved, shortcutHint, refreshShortcut);
    quickLayout->addWidget(shortcutHint);
    auto* actions = new QHBoxLayout();
    actions->setSpacing(10);
    auto* capture = new CaptureButton(m_captureOptions, "开始截图", quick);
    capture->setFixedWidth(140);
    connect(capture, &CaptureButton::captureRequested, this, &MainWindow::snipRequested);
    actions->addWidget(capture);
    auto* settings = secondaryButton("应用设置", quick);
    settings->setFixedWidth(120);
    connect(settings, &QPushButton::clicked, this, [this] { showSettings("general"); });
    actions->addWidget(settings);
    actions->addStretch();
    quickLayout->addLayout(actions);
    page->addBlock(quick);
    page->bodyLayout()->addStretch();
    return page;
}

void MainWindow::layoutHomeCards()
{
    if (!m_homeGrid) return;
    const int columns = width() >= 1140 ? 3 : 2;
    while (auto* item = m_homeGrid->takeAt(0)) delete item;
    for (int i = 0; i < m_homeCards.size(); ++i)
        m_homeGrid->addWidget(m_homeCards[i], i / columns, i % columns);
    for (int col = 0; col < 3; ++col)
        m_homeGrid->setColumnStretch(col, col < columns ? 1 : 0);
}

ImageInput* MainWindow::activeCaptureTarget() const
{
    if (!isActiveWindow()) return nullptr;
    if (m_ocrPage->isVisible() && !m_ocrPage->isBusy()) return m_ocrPage->input();
    if (m_imageTranslationPage->isVisible() && !m_imageTranslationPage->isBusy())
        return m_imageTranslationPage->input();
    return nullptr;
}

bool MainWindow::confirmExit()
{
    NotifyManager fallback;
    auto* notify = m_notifyManager ? m_notifyManager : &fallback;
    return notify->confirm("退出 SnapLens？", "退出后将停止所有任务并停用截图快捷键。",
                           this, "退出程序");
}

void MainWindow::prepareForQuit()
{
    if (m_translationPage) m_translationPage->prepareForQuit();
    if (m_imageTranslationPage) m_imageTranslationPage->prepareForQuit();
    hide();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    event->ignore();
    if (m_closePending) return;
    m_closePending = true;
    // Leave the native close event before entering a modal event loop.
    QTimer::singleShot(0, this, [this] {
        QVariant toTray = m_settings ? m_settings->close_to_tray : QVariant();
        if (toTray.isNull()) {
            const auto [result, remember] = CloseDialog::ask(this);
            if (!result.isValid()) { m_closePending = false; return; }
            toTray = result;
            if (remember && m_settings) {
                m_settings->close_to_tray = toTray;
                m_settings->save();
            }
        }
        m_closePending = false;
        if (toTray.toBool()) {
            if (QSystemTrayIcon::isSystemTrayAvailable()) hide();
            else ElaMessageBar::warning(ElaMessageBarType::TopRight, "无法后台运行",
                 "系统托盘不可用，请保留窗口或选择退出。", 3000, this);
        } else {
            emit quitRequested();
        }
    });
}

bool MainWindow::isBusy() const
{
    return (m_translationPage && m_translationPage->isBusy())
        || (m_ocrPage && m_ocrPage->isBusy())
        || (m_imageTranslationPage && m_imageTranslationPage->isBusy());
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    ElaWindow::resizeEvent(event);
    setNavigationBarDisplayMode(width() < 1100 ? ElaNavigationType::Compact : ElaNavigationType::Maximal);
    layoutHomeCards();
}
