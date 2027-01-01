#include "ai_model_selector.h"
#include "model_capabilities.h"
#include "providers.h"
#include "../settings.h"
#include "../ui/snapkit.h"
#include "../ui/widgets/model_combo.h"

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLineEdit>
#include <QHeaderView>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QTreeWidget>
#include <utility>
#include <QShowEvent>
#include <QSignalBlocker>

namespace {
class ModelButton final : public ElaPushButton {
public:
    explicit ModelButton(QWidget* parent) : ElaPushButton(parent)
    {
        setBorderRadius(5);
        setFixedHeight(32);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }

    // ElaPushButton 居中绘制标题，两侧留出相等的空间，避免长名称挤到箭头。
    static constexpr int ArrowInset = 15;
    static constexpr int TextInset = ArrowInset + 4 + 6;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        ElaPushButton::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto color = !isEnabled() ? ElaThemeColor(eTheme->getThemeMode(), BasicTextDisable)
                         : isDown() ? SnapUi::colorTextSecondary() : SnapUi::colorText();
        painter.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // 与 ElaComboBox 的下拉符号保持一致，不依赖字体基线。
        painter.translate(isRightToLeft() ? ArrowInset : width() - ArrowInset, height() / 2.0);
        const QPointF chevron[] = {{-4, -2}, {0, 2}, {4, -2}};
        painter.drawPolyline(chevron, 3);
    }
};

class ModelTree final : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

protected:
    void drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QTreeWidget::drawRow(painter, option, index);
        if (!index.parent().isValid() && indexAbove(index).isValid())
            painter->fillRect(0, option.rect.top(), viewport()->width(), 1, SnapUi::colorBorder());
    }
};

QString thinkingLabel(const QJsonObject& body)
{
    if (body.contains("enable_thinking") && body.contains("thinking")) return "自定义";
    if (body.contains("enable_thinking")) {
        const auto flag = body.value("enable_thinking");
        if (!flag.isBool()) return "自定义";
        return flag.toBool() ? "开启" : "关闭";
    }
    if (body.contains("thinking")) {
        const auto type = body.value("thinking").toObject().value("type").toString();
        if (type == "enabled") return "开启";
        if (type == "disabled") return "关闭";
        return "自定义";
    }
    return "自动";
}
}

AiModelSelector::AiModelSelector(Settings* settings, QWidget* parent)
    : QWidget(parent), m_settings(settings)
{
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setMinimumWidth(108);
    setMaximumWidth(224);
    m_button = new ModelButton(this);
    m_button->setObjectName("translationModelButton");
    row->addWidget(m_button);
    connect(m_button, &QPushButton::clicked, this, &AiModelSelector::openPopup);

    m_popup = new QWidget(this, Qt::Popup);
    m_popup->setObjectName("translationModelPopup");
    // 弹出层没有主窗口的底色，不能直接在透明背景上使用卡片的半透明填充。
    m_popup->setAutoFillBackground(true);
    SnapUi::bindTheme(m_popup, [this] {
        auto pal = m_popup->palette();
        auto background = SnapUi::colorRail();
        background.setAlpha(255);
        pal.setColor(QPalette::Window, background);
        pal.setColor(QPalette::Base, background);
        m_popup->setPalette(pal);
    });
    auto* body = new QVBoxLayout(m_popup);
    body->setContentsMargins(0, 0, 0, 0);
    m_pages = new QStackedWidget(m_popup);
    body->addWidget(m_pages);
    auto* list = new SnapUi::Card(m_pages);
    auto* listLayout = new QVBoxLayout(list);
    listLayout->setContentsMargins(10, 10, 10, 10);
    auto* heading = new QHBoxLayout();
    heading->addWidget(SnapUi::cardTitle("选择模型", list), 1);
    auto* settingsButton = SnapUi::subtleButton("AI 设置", list);
    heading->addWidget(settingsButton);
    listLayout->addLayout(heading);
    connect(settingsButton, &QPushButton::clicked, this, [this] {
        m_popup->hide();
        emit settingsRequested();
    });
    m_search = new ElaLineEdit(list);
    m_search->setObjectName("translationModelSearch");
    m_search->setPlaceholderText("搜索供应商、显示名称或模型 ID");
    m_search->setClearButtonEnabled(true);
    listLayout->addWidget(m_search);
    m_models = new ModelTree(list);
    m_models->setObjectName("translationModels");
    m_models->setColumnCount(3);
    m_models->setHeaderHidden(true);
    m_models->setRootIsDecorated(true);
    m_models->setIndentation(16);
    m_models->setTextElideMode(Qt::ElideMiddle);
    m_models->setFrameShape(QFrame::NoFrame);
    m_models->viewport()->setAutoFillBackground(false);
    m_models->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_models->setSelectionMode(QAbstractItemView::SingleSelection);
    m_models->header()->setStretchLastSection(false);
    m_models->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_models->setColumnWidth(1, 72);
    m_models->setColumnWidth(2, 38);
    m_models->setUniformRowHeights(true);
    m_models->setAccessibleName("选择模型，按右方向键调整思考模式和档位");
    listLayout->addWidget(m_models, 1);
    auto* custom = SnapUi::subtleButton("输入模型 ID 或调整思考和档位", list);
    listLayout->addWidget(custom);
    m_pages->addWidget(list);

    auto* panel = new SnapUi::Card(m_pages);
    auto* detail = new QVBoxLayout(panel);
    auto* back = SnapUi::subtleButton("‹  返回模型列表", panel);
    detail->addWidget(back, 0, Qt::AlignLeft);
    detail->addWidget(SnapUi::detailText("供应商", panel));
    m_provider = new ElaComboBox(panel);
    m_provider->setObjectName("translationProvider");
    m_provider->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    detail->addWidget(m_provider);
    detail->addWidget(SnapUi::detailText("模型 ID", panel));
    m_model = new ElaComboBox(panel);
    m_model->setObjectName("translationModel");
    SnapUi::setupModelIdCombo(m_model);
    m_model->lineEdit()->setPlaceholderText("选择或输入模型 ID");
    detail->addWidget(m_model);
    detail->addWidget(SnapUi::detailText("深度思考", panel));
    m_thinking = new ElaComboBox(panel);
    m_thinking->setObjectName("translationThinking");
    detail->addWidget(m_thinking);
    detail->addWidget(SnapUi::detailText("档位", panel));
    m_effort = new ElaComboBox(panel);
    m_effort->setObjectName("translationEffort");
    m_effort->setEditable(true);
    m_effort->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    detail->addWidget(m_effort);
    detail->addStretch();
    auto* done = SnapUi::primaryButton("完成", panel);
    detail->addWidget(done);
    m_pages->addWidget(panel);
    connect(done, &QPushButton::clicked, m_popup, &QWidget::hide);
    connect(back, &QPushButton::clicked, this, &AiModelSelector::showModels);
    connect(custom, &QPushButton::clicked, this, [this] {
        m_pages->setCurrentIndex(1);
        m_model->setFocus();
        m_model->lineEdit()->selectAll();
    });
    connect(m_search, &QLineEdit::textChanged, this, &AiModelSelector::filterModels);
    connect(m_provider, &QComboBox::currentIndexChanged, this, [this] {
        if (m_refreshing) return;
        const auto id = m_provider->currentData().toString();
        const auto* p = m_settings->ai.find(id);
        if (!p || !p->enabled) return;
        populateModels({id, p->recentModel()});
        if (!m_model->currentText().isEmpty()) rememberChoice();
        refreshChoices();
    });
    auto select = [this](QTreeWidgetItem* item, bool tune) {
        if (!item) return;
        if (!item->parent()) {
            item->setExpanded(!item->isExpanded());
            return;
        }
        const AiModelRef ref{item->data(0, Qt::UserRole).toString(), item->data(0, Qt::UserRole + 1).toString()};
        populateModels(ref);
        if (!rememberChoice()) return;
        refreshChoices();
        if (!tune) m_popup->hide();
        else {
            m_pages->setCurrentIndex(1);
            m_model->setFocus();
        }
    };
    connect(m_search, &QLineEdit::returnPressed, this, [this, select] {
        select(m_models->currentItem(), false);
    });
    connect(m_models, &QTreeWidget::itemClicked, this, [select](QTreeWidgetItem* item, int column) {
        select(item, column == 2);
    });
    for (const auto key : {Qt::Key_Right, Qt::Key_Return, Qt::Key_Enter}) {
        auto* shortcut = new QShortcut(QKeySequence(key), m_models);
        shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut, &QShortcut::activated, this, [this, select, key] {
            select(m_models->currentItem(), key == Qt::Key_Right);
        });
    }
    for (auto* combo : {m_model, m_effort}) {
        combo->setInsertPolicy(QComboBox::NoInsert);
        combo->setCompleter(nullptr);
        connect(combo, &QComboBox::currentTextChanged, this, [this, combo] {
            if (m_refreshing) return;
            // 下拉选择立即保存，手输等到完成编辑，避免把半截模型名写入历史。
            if (!combo->lineEdit()->isModified()) saveEdit(combo);
        });
        connect(combo->lineEdit(), &QLineEdit::editingFinished, this, [this, combo] {
            if (!m_refreshing && combo->lineEdit()->isModified()) saveEdit(combo);
        });
    }
    connect(m_thinking, &QComboBox::currentIndexChanged, this, [this] {
        if (m_refreshing) return;
        const auto mode = m_thinking->currentData().toString();
        rememberChoice("thinking", mode == "json" ? QString() : mode);
    });
    refresh();
}

void AiModelSelector::openPopup()
{
    refresh();
    m_search->clear();
    showModels();
    const QRect work = m_button->screen()->availableGeometry();
    m_popup->resize(QSize(398, 434).boundedTo(work.size()));
    m_popup->setAttribute(Qt::WA_NoMouseReplay);
    const auto anchor = m_button->mapToGlobal(QPoint());
    const int x = anchor.x() + m_button->width() - m_popup->width();
    const int above = anchor.y() - m_popup->height() - 6;
    const int y = above >= work.top() ? above : anchor.y() + m_button->height() + 6;
    m_popup->move(qBound(work.left(), x, work.right() - m_popup->width() + 1),
                  qBound(work.top(), y, work.bottom() - m_popup->height() + 1));
    m_popup->show();
    m_models->setFocus();
    if (m_models->currentItem()) m_models->scrollToItem(m_models->currentItem());
}

void AiModelSelector::showModels()
{
    m_models->clear();
    auto* favorites = new QTreeWidgetItem(m_models, {"★  收藏"});
    auto styleGroup = [](QTreeWidgetItem* group) {
        group->setFirstColumnSpanned(true);
        group->setExpanded(true);
        group->setSizeHint(0, QSize(0, 32));
        auto font = group->font(0);
        font.setBold(true);
        group->setFont(0, font);
    };
    styleGroup(favorites);
    for (const auto& p : std::as_const(m_settings->ai.providers)) {
        if (!p.enabled) continue;
        const auto ids = p.models();
        if (ids.isEmpty()) continue;
        auto* group = new QTreeWidgetItem(m_models, {p.name});
        styleGroup(group);
        for (const auto& id : ids) {
            const auto metadata = ModelCapabilities::cachedModel(p.metadata, p.base, id);
            const auto caps = ModelCapabilities::suggestions(metadata, p.base, id);
            const QString input = !caps.imageInput ? "未声明" : *caps.imageInput ? "图文" : "仅文字";
            auto add = [&](QTreeWidgetItem* parent, const QString& text) {
                auto* item = new QTreeWidgetItem(parent, {text, input, "❯"});
                item->setData(0, Qt::UserRole, p.id);
                item->setData(0, Qt::UserRole + 1, id);
                item->setToolTip(0, p.modelToolTip(id));
                item->setToolTip(1, "图片输入能力");
                item->setToolTip(2, "选择此模型并调整思考和档位");
                item->setTextAlignment(2, Qt::AlignCenter);
                if (p.id == m_savedRef.providerId && id == m_savedRef.model && parent == group)
                    m_models->setCurrentItem(item);
            };
            const auto label = p.modelDisplayName(id);
            add(group, label);
            if (p.favorites.contains(id)) add(favorites, p.name + " · " + label);
        }
    }
    filterModels();
    m_pages->setCurrentIndex(0);
    m_models->setFocus();
}

void AiModelSelector::filterModels()
{
    const auto query = m_search->text().trimmed();
    QTreeWidgetItem* first = nullptr;
    for (int i = 0; i < m_models->topLevelItemCount(); ++i) {
        auto* group = m_models->topLevelItem(i);
        bool match = false;
        for (int j = 0; j < group->childCount(); ++j) {
            auto* item = group->child(j);
            const bool show = group->text(0).contains(query, Qt::CaseInsensitive)
                || item->text(0).contains(query, Qt::CaseInsensitive)
                || item->data(0, Qt::UserRole + 1).toString().contains(query, Qt::CaseInsensitive);
            item->setHidden(!show);
            if (show && !first) first = item;
            match |= show;
        }
        group->setHidden(!match);
        if (match && !query.isEmpty()) group->setExpanded(true);
    }
    auto* current = m_models->currentItem();
    if (!current || !current->parent() || current->isHidden()) m_models->setCurrentItem(first);
}

void AiModelSelector::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateButton();
}

void AiModelSelector::updateButton()
{
    const auto id = m_model->currentText().trimmed();
    const auto* provider = m_settings ? std::as_const(m_settings->ai).find(m_provider->currentData().toString()) : nullptr;
    const auto model = provider ? provider->modelDisplayName(id) : id;
    const auto thinking = m_thinking->currentText();
    const auto effort = m_effort->currentText();
    QString title = model.isEmpty() ? QStringLiteral("选择模型") : model;
    if (m_effort->isEnabled())
        title += " · " + (thinking.startsWith("关闭") ? QStringLiteral("关闭") :
                           effort != "自动" ? effort : thinking);
    const auto full = (provider ? provider->modelToolTip(id) : model) + "\n思考 " + thinking + "  ·  档位 " + effort;
    m_button->setAccessibleName(model.isEmpty() ? title : full);
    m_button->setToolTip(model.isEmpty() ? title : full);
    const auto metrics = m_button->fontMetrics();
    const int available = width() - 2 * ModelButton::TextInset;
    // 先收起档位，避免长自定义档位把模型名截断到无法辨认。
    if (!model.isEmpty() && metrics.horizontalAdvance(title) > available) title = model;
    if (!model.isEmpty() && m_provider->count() > 1) {
        const auto name = m_provider->currentText();
        const auto combined = name + " · " + model;
        // 优先保留完整别名；未命名时保留账号后缀以区分相同的 ID。
        if (metrics.horizontalAdvance(combined) <= available) title = combined;
        else if (model != id) title = model;
        else {
            const auto prefix = metrics.elidedText(name, Qt::ElideMiddle, available * 2 / 5) + " · ";
            title = prefix + metrics.elidedText(model, Qt::ElideMiddle, available - metrics.horizontalAdvance(prefix));
        }
    }
    const auto label = metrics.elidedText(title, Qt::ElideMiddle, available);
    m_button->setText(label);
    // Ela 直接绘制原文，别名中的 & 应原样显示，也不应注册 Alt 快捷键。
    if (label.contains('&')) m_button->setShortcut({});
}

void AiModelSelector::setMode(TranslationMode mode, bool reset)
{
    if (m_mode == mode && !reset) return;
    m_mode = mode;
    m_temporary = {};
    refresh();
}

AiModelRef AiModelSelector::currentRef() const
{
    const auto& catalog = m_settings->ai;
    if (!m_temporary.providerId.isEmpty())
        return catalog.available(m_temporary) ? m_temporary : AiModelRef{};
    return catalog.forMode(m_mode);
}

void AiModelSelector::refresh()
{
    if (!m_settings || m_refreshing) return;
    // 用户明确更换了本场景的固定模型或改回跟随最近选择时，旧草稿的覆盖不再适用。
    const auto& defaults = m_settings->ai.defaults;
    if (!defaults.contains(m_mode) || !(defaults.value(m_mode) == m_defaultAtSelection))
        m_temporary = {};
    m_savedRef = currentRef();
    const auto* p = m_settings->ai.find(m_savedRef.providerId);
    m_savedChoices = p ? p->choices : QJsonObject{};
    m_refreshing = true;
    m_provider->clear();
    for (const auto& provider : std::as_const(m_settings->ai.providers))
        if (provider.enabled) m_provider->addItem(provider.name, provider.id);
    populateModels(m_savedRef);
    refreshChoices();
}

void AiModelSelector::populateModels(const AiModelRef& ref)
{
    m_refreshing = true;
    m_provider->setCurrentIndex(m_provider->findData(ref.providerId));
    const auto* p = m_settings->ai.find(ref.providerId);
    m_model->clear();
    if (p && p->enabled) SnapUi::addModelIds(m_model, *p);
    m_model->setCurrentIndex(m_model->findText(ref.model));
    m_model->lineEdit()->setModified(false);
    m_refreshing = false;
}

void AiModelSelector::refreshChoices()
{
    if (!m_settings) return;
    m_refreshing = true;
    const auto model = m_model->currentText().trimmed();
    const AiModelRef ref{m_provider->currentData().toString(), model};
    const auto options = AiRequestOptions::forModel(*m_settings, ref);
    const auto caps = ModelCapabilities::suggestions(options.modelMetadata, options.apiBase, model);
    const auto modes = caps.thinkingChoices(options.provider, options.thinkingFormat);
    const bool supported = !model.isEmpty() && caps.reasoning != false;
    const auto extra = QJsonDocument::fromJson(options.extraBody.toUtf8()).object();
    m_thinking->clear();
    m_thinking->addItem("自动", "auto");
    if (supported) {
        for (const auto& mode : modes)
            m_thinking->addItem(mode == "on" ? "开启" : "关闭", mode);
    }
    QString thinking = options.thinking;
    if (supported && (extra.contains("thinking") || extra.contains("enable_thinking"))) {
        m_thinking->addItem(thinkingLabel(extra) + " · JSON", "json");
        if (!options.overrideThinking) thinking = "json";
    }
    m_thinking->setCurrentIndex(qMax(0, m_thinking->findData(thinking)));
    m_thinking->setEnabled(m_thinking->count() > 1);
    m_effort->clear();
    m_effort->addItem("自动");
    if (supported) {
        for (const auto& level : caps.effortChoices())
            if (level != "auto" && m_effort->findText(level) < 0) m_effort->addItem(level);
        QString effort = options.reasoningEffort;
        if (extra.contains("reasoning_effort")) {
            const auto label = extra.value("reasoning_effort").toString("自定义") + " · JSON";
            m_effort->addItem(label, "json");
            if (!options.overrideEffort) effort = label;
        }
        if (!effort.isEmpty() && effort != "auto") {
            if (m_effort->findText(effort) < 0) m_effort->addItem(effort);
            m_effort->setCurrentIndex(m_effort->findText(effort));
        }
    }
    m_effort->setEnabled(supported);
    const QString source = caps.effortSource == ModelCapabilities::Source::Upstream ? "接口声明"
        : caps.effortSource == ModelCapabilities::Source::Documentation ? "模型文档" : "通用候选，支持情况未知";
    m_model->setToolTip(options.providerName + " · 选择或输入模型 ID，自动记住上次使用的模型");
    if (!supported) {
        const QString reason = model.isEmpty() ? "请先选择模型" : "模型不支持深度思考";
        m_thinking->setToolTip(reason);
        m_effort->setToolTip(reason);
    } else {
        m_thinking->setToolTip(modes.isEmpty() ? "开关格式未知，可在 AI 高级设置指定字段"
            : "按模型记住思考模式。自动表示不发送开关，由模型决定。");
        m_effort->setToolTip("档位来源：" + source + "。可手动输入，自动表示不发送档位。");
    }
    m_refreshing = false;
    updateButton();
    emit modelChanged(ref);
}

void AiModelSelector::saveEdit(QComboBox* combo)
{
    combo->lineEdit()->setModified(false);
    if (combo == m_model) {
        if (rememberChoice()) refreshChoices();
        return;
    }
    const auto text = m_effort->currentText().trimmed();
    if (text.isEmpty() || text == "auto" || text == "自动") {
        const QSignalBlocker blocker(m_effort);
        m_effort->setCurrentIndex(0);
        rememberChoice("effort", "auto");
    } else if (m_effort->itemData(m_effort->findText(text)) == "json") {
        rememberChoice("effort");
    } else {
        rememberChoice("effort", text);
    }
}

bool AiModelSelector::rememberChoice(const QString& field, const QString& value)
{
    if (!m_settings || m_provider->currentIndex() < 0) return false;
    auto choices = TranslationChoices::load(*m_settings, m_provider->currentData().toString());
    choices.model = m_model->currentText().trimmed();
    if (choices.model.isEmpty()) return false;
    auto entry = choices.models.value(choices.model).toObject();
    if (!field.isEmpty()) {
        if (value.isEmpty()) entry.remove(field);
        else entry[field] = value;
    }
    choices.models[choices.model] = entry;
    const bool fixed = m_settings->ai.defaults.contains(m_mode);
    if (!choices.save(*m_settings, !fixed)) {
        refresh();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, "保存失败", "无法保存翻译偏好，已恢复上次选择。", 3000, window());
        return false;
    }
    m_temporary = fixed ? AiModelRef{choices.providerId, choices.model} : AiModelRef{};
    m_defaultAtSelection = m_settings->ai.defaults.value(m_mode);
    updateButton();
    m_savedRef = currentRef();
    const auto* selected = m_settings->ai.find(m_savedRef.providerId);
    m_savedChoices = selected ? selected->choices : QJsonObject{};
    if (m_model->findText(choices.model) < 0) {
        const QSignalBlocker blocker(m_model);
        m_model->addItem(choices.model);
        m_model->setCurrentIndex(m_model->findText(choices.model));
    }
    return true;
}

AiRequestOptions AiModelSelector::snapshot()
{
    if (!m_settings) return {};
    const auto* p = m_settings->ai.find(m_savedRef.providerId);
    if (p && m_savedRef == currentRef() && m_savedChoices == p->choices) {
        for (auto* combo : {m_model, m_effort})
            if (combo->lineEdit()->isModified()) saveEdit(combo);
        if (m_model->currentText().trimmed().isEmpty()) return {};
    }
    // 发送前重新核对外部修改的接口、初始模型和能力，通知截图页检查接收方。
    refresh();
    return AiRequestOptions::forModel(*m_settings, currentRef());
}

void AiModelSelector::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
}

bool AiModelSelector::event(QEvent* event)
{
    if (event->type() == QEvent::WindowActivate && m_settings) {
        const auto* p = m_settings->ai.find(m_savedRef.providerId);
        if (!p || !(m_savedRef == currentRef()) || m_savedChoices != p->choices) refresh();
    }
    return QWidget::event(event);
}
