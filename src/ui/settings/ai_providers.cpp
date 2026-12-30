#include "settings_view.h"
#include "settings.h"
#include "notify/notify_manager.h"
#include "ui/widgets/model_combo.h"
#include "translate/ai_request_options.h"
#include "translate/model_capabilities.h"
#include "translate/providers.h"
#include <QSet>
#include <utility>
#include <QHeaderView>
#include <QListWidget>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTreeWidget>

using namespace SnapUi;

namespace {
enum ModelColumn { ModelId, DisplayName, InputType, Favorite };

class ModelListDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override
    {
        if (index.column() != DisplayName) return nullptr;
        auto* edit = new ElaLineEdit(parent);
        edit->setAccessibleName("模型显示名称");
        edit->setClearButtonEnabled(true);
        edit->setPlaceholderText("留空使用模型 ID");
        return edit;
    }

    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        if (index.column() == DisplayName && option->text.isEmpty()) {
            option->text = "双击设置";
            option->palette.setColor(QPalette::Text, colorTextTertiary());
        }
    }
};

bool matchesModel(const QTreeWidgetItem* item, const QString& query)
{
    return item->text(ModelId).contains(query, Qt::CaseInsensitive)
        || item->text(DisplayName).contains(query, Qt::CaseInsensitive);
}
}

void SettingsView::buildProviderManager(SettingsPage* page)
{
    auto* card = new PanelCard("供应商", {}, page);
    auto* add = primaryButton("＋ 添加", card);
    add->setObjectName("aiAddProvider");
    auto* copy = secondaryButton("复制", card);
    copy->setObjectName("aiCopyProvider");
    copy->setToolTip("复制地址与参数，不复制密钥、模型别名、历史选择和能力缓存");
    auto* remove = subtleButton("删除", card);
    remove->setObjectName("aiDeleteProvider");
    for (auto* button : {add, copy, remove}) card->addHeaderWidget(button);
    auto* row = new QHBoxLayout;
    card->bodyLayout()->addLayout(row);
    row->setSpacing(16);
    m_providerList = new QListWidget(card);
    m_providerList->setObjectName("aiProviders");
    m_providerList->setAccessibleName("供应商列表");
    m_providerList->setFrameShape(QFrame::NoFrame);
    m_providerList->viewport()->setAutoFillBackground(false);
    m_providerList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_providerList->setTextElideMode(Qt::ElideMiddle);
    m_providerList->setMinimumHeight(138);
    m_providerList->setMaximumHeight(180);
    row->addWidget(m_providerList, 4);
    auto* editor = new QWidget(card);
    auto* form = new QVBoxLayout(editor);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);
    m_providerName = new ElaLineEdit(editor);
    m_providerName->setObjectName("aiProviderName");
    m_providerName->setPlaceholderText("例如 DeepSeek-公司");
    m_providerName->setAccessibleName("供应商名称");
    auto addField = [form, editor](const QString& label, QWidget* widget) {
        auto* field = new QHBoxLayout;
        field->addWidget(detailText(label, editor));
        field->addWidget(widget, 1);
        form->addLayout(field);
    };
    addField("名称", m_providerName);
    m_aiProviderCombo = new ElaComboBox(editor);
    m_aiProviderCombo->setObjectName("aiProviderCombo");
    m_aiProviderCombo->setAccessibleName("接口预设");
    m_aiProviderCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (const auto& pid : PROVIDER_CONFIGS.keys())
        m_aiProviderCombo->addItem(PROVIDER_CONFIGS[pid].label, pid);
    addField("预设", m_aiProviderCombo);
    auto* actions = new QHBoxLayout;
    m_providerEnabled = new ElaToggleSwitch(editor);
    m_providerEnabled->setAccessibleName("启用供应商");
    m_providerEnabled->setObjectName("aiProviderEnabled");
    actions->addWidget(m_providerEnabled);
    actions->addWidget(detailText("启用", editor));
    actions->addStretch();
    m_useProvider = secondaryButton("设为当前", editor);
    m_useProvider->setObjectName("aiUseProvider");
    actions->addWidget(m_useProvider);
    form->addLayout(actions);
    row->addWidget(editor, 5);
    m_providerControls = {editor, copy, remove};
    page->addBlock(card);

    connect(m_providerList, &QListWidget::currentRowChanged, this, [this](int index) {
        if (index < 0 || m_editing == index) return;
        captureProvider();
        showProvider(index);
    });
    connect(m_providerName, &QLineEdit::textChanged, this, [this] {
        if (!m_loadingAiProfile && m_editing >= 0) refreshProviderList();
    });
    connect(m_providerEnabled, &ElaToggleSwitch::toggled, this, [this] {
        if (!m_loadingAiProfile) refreshProviderList();
    });
    connect(m_aiProviderCombo, &QComboBox::currentIndexChanged, this, &SettingsView::onProviderChanged);
    connect(m_useProvider, &QPushButton::clicked, this, [this] {
        captureProvider();
        m_aiDraft.activeId = m_aiDraft.providers.at(m_editing).id;
        m_activeEdited = true;
        refreshProviderList();
    });
    auto append = [this](AiProvider p) {
        const auto name = p.name;
        int suffix = 2;
        auto used = [&] {
            for (const auto& other : std::as_const(m_aiDraft.providers))
                if (p.name == other.name) return true;
            return false;
        };
        while (used()) p.name = name + " " + QString::number(suffix++);
        // 首次配置时，未填写的出厂条目不应挡住刚添加的首个账号。
        const bool placeholder = m_aiDraft.providers.size() == 1
            && m_aiDraft.providers.first().model.isEmpty() && m_aiDraft.providers.first().key.isEmpty()
            && m_aiDraft.providers.first().manualModels.isEmpty() && m_aiDraft.providers.first().choices.isEmpty()
            && m_aiDraft.providers.first().metadata.isEmpty() && m_aiDraft.providers.first().type == "deepseek";
        if (m_aiDraft.providers.isEmpty() || placeholder) {
            m_aiDraft.activeId = p.id;
            m_activeEdited = true;
        }
        m_aiDraft.providers.append(p);
        showProvider(int(m_aiDraft.providers.size()) - 1);
        m_providerName->setFocus();
        m_providerName->selectAll();
    };
    connect(add, &QPushButton::clicked, this, [this, append] {
        captureProvider();
        append(AiProvider::create("custom"));
    });
    connect(copy, &QPushButton::clicked, this, [this, append] {
        captureProvider();
        append(m_aiDraft.providers.at(m_editing).duplicate());
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        NotifyManager fallback;
        auto* notify = m_notifyManager ? m_notifyManager : &fallback;
        if (!notify->confirm("删除供应商", "删除此供应商及其密钥、模型和参数？保存设置后生效。", this)) return;
        const auto id = m_aiDraft.providers.at(m_editing).id;
        m_presetDrafts.remove(id);
        m_aiDraft.providers.removeAt(m_editing);
        if (m_aiDraft.activeId == id) {
            m_aiDraft.activeId.clear();
            m_activeEdited = true;
        }
        showProvider(qMin(m_editing, int(m_aiDraft.providers.size()) - 1));
    });
}

// 主窗口与独立翻译窗共用即时选择。保留设置页尚未保存的连接、参数和显式指定的当前账号。
void SettingsView::syncTranslationChoices()
{
    const auto& live = std::as_const(m_settings->ai);
    if (!m_activeEdited) m_aiDraft.activeId = live.activeId;
    for (auto& p : m_aiDraft.providers) {
        if (const auto* current = live.find(p.id); current && current->type == p.type)
            p.choices = current->choices;
    }
    refreshProviderList();
    refreshModelCombo();
    refreshDefaultModels();
}

void SettingsView::refreshProviderList()
{
    const QSignalBlocker blocker(m_providerList);
    m_providerList->clear();
    const auto& catalog = std::as_const(m_aiDraft);
    for (int i = 0; i < catalog.providers.size(); ++i) {
        const auto& p = catalog.providers.at(i);
        const auto name = i == m_editing ? m_providerName->text().trimmed() : p.name;
        const bool enabled = i == m_editing ? m_providerEnabled->getIsToggled() : p.enabled;
        const bool current = p.id == catalog.activeId;
        const QString status = !enabled ? " · 已停用" : current ? " · 当前" : "";
        auto* item = new QListWidgetItem(name + status, m_providerList);
        item->setSizeHint(QSize(0, 34));
        item->setToolTip(name + status);
        if (i == m_editing) {
            m_useProvider->setEnabled(enabled && !current);
            m_useProvider->setText(current ? "当前供应商" : "设为当前");
        }
    }
    m_providerList->setCurrentRow(m_editing);
}

void SettingsView::loadCatalog(const AiCatalog& catalog)
{
    m_aiDraft = catalog;
    m_presetDrafts.clear();
    m_activeEdited = false;
    int index = catalog.providers.isEmpty() ? -1 : 0;
    for (int i = 0; i < catalog.providers.size(); ++i)
        if (catalog.providers.at(i).id == catalog.activeId) index = i;
    showProvider(index);
    refreshDefaultModels();
}

void SettingsView::showProvider(int index)
{
    invalidateModelFetch();
    m_editing = index;
    m_loadingAiProfile = true;
    for (auto* control : std::as_const(m_providerControls)) control->setEnabled(index >= 0);
    const auto p = m_aiDraft.providers.value(index);
    m_providerName->setText(p.name);
    m_providerEnabled->setIsToggled(p.enabled);
    m_aiProviderCombo->setCurrentIndex(m_aiProviderCombo->findData(p.type));
    m_aiApiKeyEdit->setText(p.key);
    m_aiApiBaseEdit->setText(p.base);
    m_aiCustomModelsEdit->setText(p.manualModels);
    m_aiTimeout->setValue(p.timeout);
    m_aiResponseIdleTimeout->setValue(p.idleTimeout);
    m_aiProfiles = p.profiles;
    m_aiMetadata = p.metadata;
    m_aiProfileKey.clear();
    m_aiErrorRow->hide();
    m_aiModelCombo->clear();
    m_aiModelCombo->setCurrentText(p.model);
    m_modelFilter->clear();
    if (index < 0) applyAiProfile({});
    m_loadingAiProfile = false;
    refreshProviderList();
    refreshModelCombo();
}

void SettingsView::captureProvider()
{
    if (m_editing < 0) return;
    switchAiProfile();
    auto& p = m_aiDraft.providers[m_editing];
    p.name = m_providerName->text().trimmed();
    p.enabled = m_providerEnabled->getIsToggled();
    p.key = m_aiApiKeyEdit->text().trimmed();
    p.base = m_aiApiBaseEdit->text().trimmed();
    p.model = m_aiModelCombo->currentText().trimmed();
    p.manualModels = m_aiCustomModelsEdit->text().trimmed();
    p.timeout = m_aiTimeout->value();
    p.idleTimeout = m_aiResponseIdleTimeout->value();
    const auto profile = captureAiProfile();
    if (!p.model.isEmpty() && profile != m_initialProfile) {
        m_initialProfile = profile;
        m_aiProfiles[m_aiProfileKey] = m_initialProfile;
    }
    p.profiles = m_aiProfiles;
    p.metadata = m_aiMetadata;
}

void SettingsView::onProviderChanged(int)
{
    if (m_loadingAiProfile || m_editing < 0) return;
    captureProvider();
    auto& p = m_aiDraft.providers[m_editing];
    const auto type = m_aiProviderCombo->currentData().toString();
    if (type == p.type) return;
    auto& drafts = m_presetDrafts[p.id];
    drafts[p.type] = p;
    auto next = drafts.value(type, AiProvider::create(type));
    next.id = p.id;
    next.enabled = p.enabled;
    if (p.name != getProviderConfig(p.type).label) next.name = p.name;
    p = next;
    showProvider(m_editing);
}

void SettingsView::buildModelManager(SettingsPage* page)
{
    auto* section = new AdvancedSection("管理模型", "勾选显示，点击星标收藏。双击显示名称可改名，留空恢复模型 ID。", page);
    section->setObjectName("aiModelManager");
    auto* card = new Card(section);
    auto* layout = new QVBoxLayout(card);
    m_modelFilter = new ElaLineEdit(card);
    m_modelFilter->setObjectName("aiModelFilter");
    m_modelFilter->setPlaceholderText("搜索模型 ID 或显示名称");
    layout->addWidget(m_modelFilter);
    m_modelList = new QTreeWidget(card);
    m_modelList->setObjectName("aiModelList");
    m_modelList->setRootIsDecorated(false);
    m_modelList->setFrameShape(QFrame::NoFrame);
    m_modelList->setHeaderLabels({"模型 ID", "显示名称", "输入", "收藏"});
    m_modelList->setItemDelegate(new ModelListDelegate(m_modelList));
    m_modelList->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_modelList->setTextElideMode(Qt::ElideMiddle);
    m_modelList->header()->setStretchLastSection(false);
    m_modelList->header()->setSectionResizeMode(ModelId, QHeaderView::Stretch);
    m_modelList->header()->setSectionResizeMode(DisplayName, QHeaderView::Stretch);
    m_modelList->setColumnWidth(InputType, 76);
    m_modelList->setColumnWidth(Favorite, 56);
    m_modelList->setMinimumHeight(170);
    m_modelList->setUniformRowHeights(true);
    layout->addWidget(m_modelList);
    section->addRow(card);
    page->addBlock(section);
    connect(section, &AdvancedSection::expandedChanged, this, &SettingsView::refreshModelList);
    connect(m_modelFilter, &QLineEdit::textChanged, this, [this](const QString& text) {
        for (int i = 0; i < m_modelList->topLevelItemCount(); ++i) {
            auto* item = m_modelList->topLevelItem(i);
            item->setHidden(!matchesModel(item, text.trimmed()));
        }
    });
    connect(m_modelList, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
        if (m_editing < 0) return;
        auto& p = m_aiDraft.providers[m_editing];
        const auto id = item->text(ModelId);
        if (column == DisplayName) {
            p.setModelAlias(id, item->text(DisplayName));
            const QSignalBlocker blocker(m_modelList);
            item->setText(DisplayName, p.modelAliases.value(id).toString());
            item->setToolTip(DisplayName, p.modelToolTip(id));
            item->setHidden(!matchesModel(item, m_modelFilter->text().trimmed()));
            // Qt 更新候选项数据时可能把当前行的 ID 写回编辑框，覆盖刚手输的初始模型。
            const QSignalBlocker comboBlocker(m_aiModelCombo);
            const auto initial = m_aiModelCombo->currentText();
            updateModelLabel(m_aiModelCombo, m_aiModelCombo->findText(id), p);
            if (m_aiModelCombo->currentText() != initial) m_aiModelCombo->setEditText(initial);
        } else if (column == ModelId) {
            p.hidden.removeAll(id);
            if (item->checkState(ModelId) != Qt::Checked) p.hidden.append(id);
        }
    });
    connect(m_modelList, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int column) {
        if (m_editing < 0) return;
        const auto id = item->text(ModelId);
        if (column == Favorite) {
            auto& favorites = m_aiDraft.providers[m_editing].favorites;
            if (!favorites.removeAll(id)) favorites.append(id);
            item->setText(Favorite, favorites.contains(id) ? "★" : "☆");
        }
    });
    connect(m_modelList, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int column) {
        if (column == ModelId) m_aiModelCombo->setCurrentText(item->text(ModelId));
    });
}

void SettingsView::refreshModelCombo()
{
    captureProvider();
    const auto p = m_aiDraft.providers.value(m_editing);
    const QSignalBlocker blocker(m_aiModelCombo);
    m_aiModelCombo->clear();
    addModelIds(m_aiModelCombo, p, true);
    m_aiModelCombo->setCurrentText(p.model);
    refreshModelList();
}

void SettingsView::refreshModelList()
{
    const QSignalBlocker blocker(m_modelList);
    m_modelList->clear();
    if (m_editing < 0) return;
    auto p = m_aiDraft.providers.at(m_editing);
    p.model = m_aiModelCombo->currentText().trimmed();
    for (const auto& id : p.models(true)) {
        const auto meta = ModelCapabilities::cachedModel(p.metadata, p.base, id);
        const auto caps = ModelCapabilities::suggestions(meta, p.base, id);
        const QString input = !caps.imageInput ? "未声明" : *caps.imageInput ? "图文" : "仅文字";
        auto* item = new QTreeWidgetItem(m_modelList, {id, p.modelAliases.value(id).toString(),
                                                      input, p.favorites.contains(id) ? "★" : "☆"});
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        item->setCheckState(ModelId, p.hidden.contains(id) ? Qt::Unchecked : Qt::Checked);
        item->setToolTip(ModelId, id + "\n双击编辑此模型的参数");
        item->setToolTip(DisplayName, p.modelToolTip(id));
        item->setTextAlignment(Favorite, Qt::AlignCenter);
        item->setSizeHint(ModelId, QSize(0, 34));
        item->setHidden(!matchesModel(item, m_modelFilter->text().trimmed()));
    }
}

bool SettingsView::saveCatalog()
{
    syncTranslationChoices();
    const auto& draft = std::as_const(m_aiDraft);
    QSet<QString> names;
    for (int i = 0; i < draft.providers.size(); ++i) {
        const auto& p = draft.providers.at(i);
        QString error;
        QString invalidModel;
        if (p.name.isEmpty() || names.contains(p.name)) error = "请为每个供应商填写不同的名称";
        else if (!p.base.isEmpty() && p.endpoint().isEmpty()) error = "接口根地址无效，请填写 http:// 或 https:// 地址";
        names.insert(p.name);
        for (auto it = p.profiles.constBegin(); error.isEmpty() && it != p.profiles.constEnd(); ++it) {
            const auto parts = QJsonDocument::fromJson(it.key().toUtf8()).array();
            if (parts.size() != 2 || parts.at(0).toString() != p.endpoint()) continue;
            const auto model = parts.at(1).toString();
            if (model.isEmpty()) continue;
            const auto profile = it.value().toObject();
            bool valid = false;
            profile.value("ai_seed").toVariant().toInt(&valid);
            if (!valid && profile.value("ai_enabled_parameters").toString().split(',').contains("seed"))
                error = "随机种子必须为整数";
            else {
                auto options = AiRequestOptions::forProvider(p, model, m_aiStreamThinking->getIsToggled());
                ApiClient::buildRequestBody(options.toChatParams({}), options.streamThinking, &error);
            }
            if (!error.isEmpty()) {
                invalidModel = model;
                error = model + " · " + error;
            }
        }
        if (!error.isEmpty()) {
            showProvider(i);
            if (!invalidModel.isEmpty()) m_aiModelCombo->setCurrentText(invalidModel);
            selectCategory("ai");
            m_aiErrorLabel->setText(error);
            m_aiErrorRow->show();
            ElaMessageBar::warning(ElaMessageBarType::TopRight, "AI 服务", error, 3500, window());
            return false;
        }
    }
    m_settings->ai = draft;
    return true;
}

void SettingsView::buildDefaultModels(SettingsPage* page)
{
    page->addSection("默认模型", "选择固定模型后，翻译页临时切换只影响本次草稿。");
    using Mode = TranslationMode;
    const auto add = [this, page](Mode mode, const QString& label, const QString& name) {
        auto* card = new SettingsCard(label, {}, page);
        card->setControlStretch(1);
        auto* combo = new ElaComboBox(card);
        combo->setAccessibleName(label);
        combo->setObjectName(name);
        combo->setMinimumWidth(170);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        card->addControl(combo);
        page->addBlock(card);
        m_modeDefaults[mode] = combo;
        connect(combo, &QComboBox::currentIndexChanged, this, [this, mode, combo](int index) {
            if (index == 0) m_aiDraft.defaults.remove(mode);
            if (index > 0) m_aiDraft.defaults[mode] = {combo->currentData().toString(),
                                                       combo->currentData(Qt::UserRole + 1).toString()};
        });
    };
    add(Mode::Text, "纯文字", "aiDefaultText");
    add(Mode::Ocr, "本地 OCR 后翻译", "aiDefaultOcr");
    add(Mode::Image, "发送原图", "aiDefaultImage");
}

void SettingsView::refreshDefaultModels()
{
    for (auto it = m_modeDefaults.cbegin(); it != m_modeDefaults.cend(); ++it) {
        auto* combo = it.value();
        const QSignalBlocker blocker(combo);
        combo->clear();
        combo->addItem("跟随最近选择");
        const auto ref = m_aiDraft.defaults.value(it.key());
        int selected = 0;
        for (const auto& p : std::as_const(m_aiDraft.providers)) {
            if (!p.enabled) continue;
            bool first = true;
            for (const auto& id : p.models()) {
                if (it.key() == TranslationMode::Image) {
                    const auto meta = ModelCapabilities::cachedModel(p.metadata, p.base, id);
                    if (ModelCapabilities::suggestions(meta, p.base, id).imageInput == false) continue;
                }
                if (first && combo->count() > 1) combo->insertSeparator(combo->count());
                first = false;
                combo->addItem(p.name + " · " + p.modelDisplayName(id), p.id);
                const int index = combo->count() - 1;
                combo->setItemData(index, id, Qt::UserRole + 1);
                combo->setItemData(index, p.modelToolTip(id), Qt::ToolTipRole);
                if (ref == AiModelRef{p.id, id}) selected = index;
            }
        }
        if (!selected && m_aiDraft.defaults.contains(it.key())) {
            selected = combo->count();
            combo->addItem("不可用，请重新选择 · " + ref.model, ref.providerId);
            combo->setItemData(selected, ref.model, Qt::UserRole + 1);
        }
        combo->setCurrentIndex(selected);
    }
}
