#include "ai_model_selector.h"
#include "model_capabilities.h"
#include "providers.h"
#include "../settings.h"
#include "../ui/snapkit.h"

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLineEdit>
#include <QHeaderView>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QRegularExpression>
#include <QShowEvent>
#include <QSignalBlocker>

namespace {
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
    m_button = SnapUi::subtleButton({}, this);
    m_button->setObjectName("translationModelButton");
    m_button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_button->setFixedHeight(32);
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
    m_models = new QTreeWidget(list);
    m_models->setObjectName("translationModels");
    m_models->setColumnCount(3);
    m_models->setHeaderHidden(true);
    m_models->setRootIsDecorated(false);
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
    detail->addWidget(SnapUi::detailText("模型", panel));
    m_model = new ElaComboBox(panel);
    m_model->setObjectName("translationModel");
    m_model->setEditable(true);
    m_model->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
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
    auto select = [this](QTreeWidgetItem* item, bool tune) {
        if (!item) return;
        m_model->setCurrentIndex(m_model->findText(item->text(0)));
        if (!tune) m_popup->hide();
        else {
            m_pages->setCurrentIndex(1);
            m_model->setFocus();
        }
    };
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
            if (combo == m_model) refreshChoices();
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
    showModels();
    const QRect work = m_button->screen()->availableGeometry();
    m_popup->resize(QSize(350, 320).boundedTo(work.size()));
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
    const auto cache = QJsonDocument::fromJson(m_settings->ai_model_metadata.toUtf8()).object();
    for (int i = 0; i < m_model->count(); ++i) {
        const auto id = m_model->itemText(i);
        const auto base = m_settings->ai_api_base;
        const auto metadata = ModelCapabilities::cachedModel(cache, base, id);
        const auto caps = ModelCapabilities::suggestions(metadata, base, id);
        const QString type = !caps.imageInput ? "未声明" : *caps.imageInput ? "图文" : "仅文字";
        auto* item = new QTreeWidgetItem(m_models, {id, type, "❯"});
        item->setSizeHint(0, QSize(0, 34));
        item->setTextAlignment(2, Qt::AlignCenter);
        item->setToolTip(0, id);
        item->setToolTip(1, "图片输入能力");
        item->setToolTip(2, "选择此模型并调整思考和档位");
        if (id == m_model->currentText()) m_models->setCurrentItem(item);
    }
    m_pages->setCurrentIndex(0);
    m_models->setFocus();
}

void AiModelSelector::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateButton();
}

void AiModelSelector::updateButton()
{
    const auto model = m_model->currentText().trimmed();
    const auto thinking = m_thinking->currentText();
    const auto effort = m_effort->currentText();
    QString title = model.isEmpty() ? QStringLiteral("选择模型") : model;
    if (m_effort->isEnabled())
        title += " · " + (thinking.startsWith("关闭") ? QStringLiteral("关闭") :
                           effort != "自动" ? effort : thinking);
    const QString full = model + "  ·  思考 " + thinking + "  ·  档位 " + effort;
    m_button->setAccessibleName(model.isEmpty() ? title : full);
    m_button->setToolTip(m_model->toolTip() + "\n" + full);
    const auto metrics = m_button->fontMetrics();
    const int available = qMax(55, width() - 42);
    // 先收起档位，避免长自定义档位把模型名截断到无法辨认。
    if (!model.isEmpty() && metrics.horizontalAdvance(title) > available) title = model;
    auto label = metrics.elidedText(title, Qt::ElideMiddle, available);
    m_button->setText(label.replace("&", "&&") + "  ⌄");
}

void AiModelSelector::refresh()
{
    if (!m_settings || m_refreshing) return;
    const auto choices = TranslationChoices::load(*m_settings);
    m_savedChoices = m_settings->ai_translation_choices;
    m_refreshing = true;
    const auto cache = QJsonDocument::fromJson(m_settings->ai_model_metadata.toUtf8()).object();
    QStringList models = cache.value(providerEndpoint(m_settings->ai_api_base, "models").toString())
        .toObject().value("models").toObject().keys();
    if (m_settings->ai_provider == "custom")
        models += m_settings->ai_custom_models.split(QRegularExpression("[,，;；\\r\\n]+"), Qt::SkipEmptyParts);
    models += choices.models.keys();
    models += QStringList{m_settings->ai_model, choices.model};
    m_model->clear();
    for (const auto& value : models) {
        const auto id = value.trimmed();
        if (!id.isEmpty() && m_model->findText(id) < 0) m_model->addItem(id);
    }
    m_model->setCurrentIndex(m_model->findText(choices.model));
    m_refreshing = false;
    refreshChoices();
}

void AiModelSelector::refreshChoices()
{
    if (!m_settings) return;
    m_refreshing = true;
    const auto model = m_model->currentText().trimmed();
    const auto options = AiRequestOptions::fromSettings(*m_settings, model);
    const auto caps = ModelCapabilities::suggestions(options.modelMetadata, options.apiBase, model);
    const auto provider = getProviderConfig(options.provider);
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
    m_model->setToolTip(provider.label + " · 选择或输入模型 ID，自动记住上次使用的模型");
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
    emit modelChanged(model);
}

void AiModelSelector::saveEdit(QComboBox* combo)
{
    combo->lineEdit()->setModified(false);
    if (combo == m_model) {
        rememberChoice();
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

void AiModelSelector::rememberChoice(const QString& field, const QString& value)
{
    if (!m_settings) return;
    auto choices = TranslationChoices::load(*m_settings);
    choices.model = m_model->currentText().trimmed();
    if (choices.model.isEmpty()) return;
    auto entry = choices.models.value(choices.model).toObject();
    if (!field.isEmpty()) {
        if (value.isEmpty()) entry.remove(field);
        else entry[field] = value;
    }
    choices.models[choices.model] = entry;
    if (!choices.save(*m_settings)) {
        refresh();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, "保存失败", "无法保存翻译偏好，已恢复上次选择。", 3000, window());
        return;
    }
    updateButton();
    m_savedChoices = m_settings->ai_translation_choices;
    if (m_model->findText(choices.model) < 0) {
        const QSignalBlocker blocker(m_model);
        m_model->addItem(choices.model);
        m_model->setCurrentIndex(m_model->findText(choices.model));
    }
}

AiRequestOptions AiModelSelector::snapshot()
{
    if (!m_settings) return {};
    if (m_savedChoices == m_settings->ai_translation_choices) {
        for (auto* combo : {m_model, m_effort})
            if (combo->lineEdit()->isModified()) saveEdit(combo);
        if (m_model->currentText().trimmed().isEmpty()) return {};
    }
    // 发送前重新核对外部修改的接口、初始模型和能力，通知截图页检查接收方。
    refresh();
    return AiRequestOptions::fromSettings(*m_settings);
}

void AiModelSelector::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
}

bool AiModelSelector::event(QEvent* event)
{
    if (event->type() == QEvent::WindowActivate && m_settings
        && m_savedChoices != m_settings->ai_translation_choices) refresh();
    return QWidget::event(event);
}
