#include "settings_view.h"
#include "ai_provider_page.h"
#include "application_settings_pages.h"
#include "capture_settings_pages.h"
#include "translation_settings_page.h"
#include "notify/notify_manager.h"
#include <QStackedWidget>
#include <utility>

using namespace SnapUi;

SettingsView::SettingsView(Settings* settings, NotifyManager* notifyManager, QWidget* parent)
    : QWidget(parent)
    , m_settings(settings)
    , m_notifyManager(notifyManager)
{
    buildUi();
}

void SettingsView::buildUi()
{
    // 版式（对齐 WinUI3 设置页）：页面不套外层卡片，设置行直接落在页面底色上，
    // 避免「卡片套卡片再套卡片」的割裂感。
    //   ┌ 页头（大标题 + 说明）
    //   ├ 分类栏（扁平） │ 内容区（可滚动）
    //   └ 全宽分隔线 + 操作栏
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* head = new QWidget(this);
    auto* headLayout = new QVBoxLayout(head);
    headLayout->setContentsMargins(Dim::PageHMargin, 20, Dim::PageHMargin, 12);
    headLayout->setSpacing(2);
    headLayout->addWidget(pageTitle("设置", head));
    headLayout->addWidget(pageSubtitle(
        "管理应用偏好、共享服务与各工具的专属设置；修改在点击「保存设置」后生效。", head));
    root->addWidget(head);

    root->addWidget(buildBody(), 1);

    root->addWidget(separator(Qt::Horizontal, this));

    // ── 底部操作栏 ──
    auto* footer = new QWidget(this);
    footer->setFixedHeight(60);
    auto* actions = new QHBoxLayout(footer);
    actions->setContentsMargins(Dim::PageHMargin, 0, Dim::PageHMargin, 0);
    actions->setSpacing(8);
    auto* resetAllBtn = secondaryButton("恢复全部默认", footer);
    resetAllBtn->setToolTip("把全部设置项恢复为出厂默认值");
    connect(resetAllBtn, &QPushButton::clicked, this, &SettingsView::onResetAll);
    actions->addWidget(resetAllBtn);
    actions->addStretch();
    actions->addWidget(caption("修改后需点击「保存设置」才会生效", footer));
    actions->addSpacing(8);
    auto* revertBtn = secondaryButton("放弃修改", footer);
    revertBtn->setToolTip("丢弃尚未保存的修改，恢复为当前已保存的配置");
    connect(revertBtn, &QPushButton::clicked, this, &SettingsView::onRevert);
    auto* saveBtn = primaryButton("保存设置", footer);
    connect(saveBtn, &QPushButton::clicked, this, &SettingsView::onSave);
    actions->addWidget(revertBtn);
    actions->addWidget(saveBtn);
    root->addWidget(footer);
}

QWidget* SettingsView::buildBody()
{
    auto* body = new QWidget(this);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(Dim::PageHMargin, 0, Dim::PageHMargin, 0);
    bodyLayout->setSpacing(0);

    auto* sidebar = new QWidget(body);
    sidebar->setFixedWidth(226);
    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    auto* search = new ElaLineEdit(sidebar);
    m_navSearch = search;
    search->setPlaceholderText("搜索设置分类");
    sidebarLayout->addWidget(search);
    m_nav = new ElaNavigationBar(sidebar);
    m_nav->setNavigationBarWidth(226);
    m_nav->setUserInfoCardVisible(false);
    m_nav->setIsAllowPageOpenInNewWindow(false);
    sidebarLayout->addWidget(m_nav);
    m_stack = new QStackedWidget(body);

    const auto& s = *m_settings;
    m_general = new GeneralSettingsPage(s);
    m_storage = new StorageSettingsPage(s);
    m_aiProviders = new AiProviderPage(s.ai, m_notifyManager);
    m_aiProviders->loadCatalog(s.ai);
    m_aiProviders->setStreaming(s.ai_stream_thinking);
    m_ocr = new OcrSettingsPage(s, m_notifyManager);
    m_capture = new CaptureSettingsPage(s);
    m_magnifier = new MagnifierSettingsPage(s);
    m_colors = new ColorSettingsPage(s);
    m_translation = new TranslationSettingsPage(s);

    // 单页重置复用各页的回填逻辑，只改变草稿，保存时统一提交。
    QMap<QString, QString> groups;
    const auto add = [this, &groups](SettingsPage* page, const QString& id, const QString& group,
                                    const QString& label, const QString& scope,
                                    std::function<void(const Settings&)> reset) {
        auto groupKey = groups.value(group);
        if (groupKey.isEmpty()) {
            m_nav->addExpanderNode(group, groupKey);
            groups.insert(group, groupKey);
        }
        appendPageReset(page, scope, std::move(reset));
        m_categories.insert(id, m_stack->addWidget(page));
        m_nav->addPageNode(label, page, groupKey);
        m_navPages.append(page->property("ElaPageKey").toString());
        m_navGroups.append(groupKey);
    };
    add(m_general, "general", "应用", "常规", "常规页面",
        [this](const Settings& d) { m_general->load(d, true); });
    add(m_storage, "storage", "应用", "存储", "存储页面",
        [this](const Settings& d) { m_storage->load(d); });
    add(m_aiProviders, "ai", "共享服务", "AI 服务", "AI 服务（含所有供应商和密钥）",
        [this](const Settings& d) {
            m_aiProviders->loadCatalog(d.ai, true);
            m_translation->clearDefaultModels();
        });
    add(m_ocr, "ocr", "共享服务", "OCR 识别", "OCR 识别页面",
        [this](const Settings& d) { m_ocr->load(d); });
    add(m_capture, "screenshot", "截图", "操作", "截图页面",
        [this](const Settings& d) { m_capture->load(d); });
    add(m_magnifier, "magnifier", "截图", "放大镜", "放大镜页面",
        [this](const Settings& d) { m_magnifier->load(d); });
    add(m_colors, "labels", "截图", "坐标与颜色", "坐标与颜色页面",
        [this](const Settings& d) { m_colors->load(d); });
    add(m_translation, "translate", "翻译", "翻译偏好", "翻译页面",
        [this](const Settings& d) { m_translation->load(d, m_aiProviders->collect()); });

    connect(m_translation, &TranslationSettingsPage::streamingChanged, m_aiProviders, &AiProviderPage::setStreaming);
    connect(m_stack, &QStackedWidget::currentChanged, this, [this](int index) {
        if (index == m_categories.value("translate"))
            m_translation->refreshDefaultModels(m_aiProviders->collect());
    });
    for (const auto& key : groups) m_nav->expandNode(key);
    connect(m_nav, &ElaNavigationBar::navigationNodeClicked, this,
            [this](ElaNavigationType::NavigationNodeType, const QString& key, bool) {
                const int index = m_navPages.indexOf(key);
                if (index >= 0) m_stack->setCurrentIndex(index);
            });
    connect(search, &QLineEdit::textChanged, this, [this](const QString& query) {
        // 当前 SDK 没有节点过滤接口，仅借用内部视图隐藏行；绘制、选择和动画仍由 Ela 管理。
        auto* view = m_nav->findChild<ElaNavigationView*>();
        if (!view) return;
        auto* model = view->model();
        for (int i = 0; i < model->rowCount(); ++i) {
            const auto group = model->index(i, 0);
            const auto* groupNode = static_cast<ElaNavigationNode*>(group.internalPointer());
            bool any = false;
            for (int j = 0; j < model->rowCount(group); ++j) {
                const auto child = model->index(j, 0, group);
                const auto* node = static_cast<ElaNavigationNode*>(child.internalPointer());
                const bool match = (groupNode->getNodeTitle() + node->getNodeTitle())
                                       .contains(query.trimmed(), Qt::CaseInsensitive);
                view->setRowHidden(j, group, !match);
                any |= match;
            }
            view->setRowHidden(i, {}, !any);
            if (any) m_nav->expandNode(groupNode->getNodeKey());
        }
    });
    selectPage(0);

    bodyLayout->addWidget(sidebar);
    // 分类栏与内容区之间只留间距（不加分隔线）：WinUI3 设置页靠间距与层级区分
    bodyLayout->addSpacing(28);
    bodyLayout->addWidget(m_stack, 1);

    return body;
}

void SettingsView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_general->syncWindowPreferences(*m_settings);
    m_aiProviders->syncTranslationChoices();
    if (m_stack->currentIndex() == m_categories.value("translate"))
        m_translation->refreshDefaultModels(m_aiProviders->collect());
}

void SettingsView::selectPage(int index)
{
    if (index < 0 || index >= m_navPages.size()) return;
    // 外部入口跳转清除过滤，并恢复当前页被折叠的父分类。
    m_navSearch->clear();
    m_nav->expandNode(m_navGroups.at(index));
    m_nav->navigation(m_navPages.at(index), false);
    m_stack->setCurrentIndex(index);
}
void SettingsView::selectCategory(const QString& id)
{
    if (m_categories.contains(id)) selectPage(m_categories.value(id));
}
int SettingsView::pageCount() const { return m_stack->count(); }

void SettingsView::appendPageReset(SettingsPage* page, const QString& scope,
                                   std::function<void(const Settings&)> reset)
{
    page->addSection("重置");
    auto* host = new QWidget(page);
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* note = new TextLabel("把本页的全部选项恢复为默认值（其他页面不受影响）。", host);
    note->setTextPixelSize(12);
    note->setWordWrap(true);
    makeSecondaryText(note);
    layout->addWidget(note);
    layout->addStretch();
    auto* button = secondaryButton("恢复本页默认", host);
    layout->addWidget(button);
    connect(button, &QPushButton::clicked, this, [this, scope, reset = std::move(reset)] {
        if (confirmReset(scope)) reset(Settings(Settings::defaultsDict()));
    });
    page->addBlock(host);
}

std::optional<SettingsChanges> SettingsView::saveToSettings()
{
    for (const auto& error : {m_colors->validationError(), m_capture->validationError(), m_storage->validationError()}) {
        if (error.isEmpty()) continue;
        if (m_notifyManager) m_notifyManager->warn("设置", error, this);
        return std::nullopt;
    }

    // 从即时配置复制，确保各页只覆盖自己负责的字段。
    Settings draft = *m_settings;
    draft.ai = m_aiProviders->collect();
    if (!m_aiProviders->validateCatalog()) {
        selectCategory("ai");
        return std::nullopt;
    }
    m_capture->collect(draft);
    m_magnifier->collect(draft);
    m_colors->collect(draft);
    m_storage->collect(draft);
    m_ocr->collect(draft);
    m_translation->collect(draft);
    m_general->collect(draft);
    return persist(draft);
}

std::optional<SettingsChanges> SettingsView::persist(Settings& draft)
{
    if (!draft.save()) {
        if (m_notifyManager) m_notifyManager->warn("保存失败", "无法写入配置文件或配置目录指向，请检查目录权限。", this);
        return std::nullopt;
    }
    const auto changes = draft.changesSince(*m_settings);
    *m_settings = std::move(draft);
    return changes;
}

void SettingsView::loadFromSettings()
{
    const auto& s = *m_settings;
    m_capture->load(s);
    m_magnifier->load(s);
    m_colors->load(s);
    m_storage->load(s);
    m_ocr->load(s);
    m_aiProviders->loadCatalog(s.ai);
    m_translation->load(s, s.ai);
    m_general->load(s);
}

void SettingsView::onSave()
{
    const auto changes = saveToSettings();
    if (!changes) return;
    m_general->markSaved(*m_settings);
    m_aiProviders->markSaved();
    emit settingsSaved(*changes);
    ElaMessageBar::success(ElaMessageBarType::TopRight,
                           "设置已保存", "新的设置已立即生效。", 2200, this);
}

void SettingsView::onRevert()
{
    loadFromSettings(); // 从已保存的配置回填
    ElaMessageBar::information(ElaMessageBarType::TopRight,
                               "已放弃修改", "表单已恢复为当前已保存的配置。", 2200, this);
}

void SettingsView::onResetAll()
{
    if (!confirmReset("全部")) return;
    Settings draft = *m_settings;
    Settings defaults(Settings::defaultsDict());
    defaults.config_dir = draft.config_dir;
    draft.updateFromDict(defaults.toDict());
    const auto changes = persist(draft);
    if (!changes) return;
    loadFromSettings();
    emit settingsSaved(*changes);
    ElaMessageBar::success(ElaMessageBarType::TopRight,
                           "已恢复默认", "全部设置已恢复为出厂默认值。", 2600, this);
}

bool SettingsView::confirmReset(const QString& scope) {
    NotifyManager fallback;
    NotifyManager* notify = m_notifyManager ? m_notifyManager : &fallback;
    return notify->confirm("恢复默认设置",
        QString("确定要将%1设置恢复为默认值吗？\n\n此操作不可撤销。").arg(scope), this);
}
