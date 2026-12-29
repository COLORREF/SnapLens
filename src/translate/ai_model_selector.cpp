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
    row->setSpacing(8);
    row->addWidget(SnapUi::detailText("模型", this));
    m_model = new ElaComboBox(this);
    m_model->setObjectName("translationModel");
    m_model->setEditable(true);
    m_model->setMinimumWidth(160);
    m_model->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_model->lineEdit()->setPlaceholderText("选择或输入模型");
    row->addWidget(m_model, 8);
    row->addWidget(SnapUi::detailText("深度思考", this));
    m_thinking = new ElaComboBox(this);
    m_thinking->setObjectName("translationThinking");
    row->addWidget(m_thinking, 3);
    row->addWidget(SnapUi::detailText("档位", this));
    m_effort = new ElaComboBox(this);
    m_effort->setObjectName("translationEffort");
    m_effort->setEditable(true);
    m_effort->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    row->addWidget(m_effort, 5);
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
