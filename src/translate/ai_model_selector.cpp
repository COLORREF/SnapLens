#include "ai_model_selector.h"
#include "model_capabilities.h"
#include "providers.h"
#include "../settings.h"
#include "../ui/snapkit.h"

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QRegularExpression>
#include <QShowEvent>
#include <QVBoxLayout>

namespace {
// 从请求构建器读取合并高级 JSON 后的实际参数，避免把服务商候选值当作已发送值。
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
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);
    auto* row = new QHBoxLayout;
    row->setSpacing(8);
    root->addLayout(row);
    row->addWidget(SnapUi::detailText("模型", this));
    m_model = new ElaComboBox(this);
    m_model->setObjectName("translationModel");
    m_model->setEditable(true);
    m_model->setMinimumWidth(160);
    m_model->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_model->setToolTip("选择已获取的模型，或输入当前服务商的模型 ID；获取列表请到 AI 设置");
    row->addWidget(m_model, 2);
    row->addWidget(SnapUi::detailText("深度思考", this));
    m_thinking = new ElaComboBox(this);
    m_thinking->setObjectName("translationThinking");
    row->addWidget(m_thinking, 1);
    row->addWidget(SnapUi::detailText("档位", this));
    m_effort = new ElaComboBox(this);
    m_effort->setObjectName("translationEffort");
    m_effort->setEditable(true);
    m_effort->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    row->addWidget(m_effort, 1);
    m_hint = SnapUi::detailText({}, this);
    root->addWidget(m_hint);
    for (auto* combo : {m_model, m_thinking, m_effort}) combo->installEventFilter(this);
    connect(m_model, &QComboBox::currentTextChanged, this, [this] {
        if (!m_refreshing) refreshChoices();
    });
    connect(m_thinking, &QComboBox::currentIndexChanged, this, [this] { rememberChoice(); });
    connect(m_effort, &QComboBox::currentTextChanged, this, [this] { rememberChoice(); });
    refresh();
}

void AiModelSelector::refresh()
{
    if (!m_settings || m_refreshing) return;
    const QString defaults = aiModelProfileKey(m_settings->ai_api_base, m_settings->ai_model)
        + m_settings->ai_provider;
    const bool changed = defaults != m_defaults;
    const QString selected = changed ? m_settings->ai_model : m_model->currentText();
    if (changed) m_choices.clear();
    m_defaults = defaults;
    m_refreshing = true;
    const auto cache = QJsonDocument::fromJson(m_settings->ai_model_metadata.toUtf8()).object();
    QStringList models = cache.value(providerEndpoint(m_settings->ai_api_base, "models").toString())
        .toObject().value("models").toObject().keys();
    if (m_settings->ai_provider == "custom")
        models += m_settings->ai_custom_models.split(QRegularExpression("[,，;；\\r\\n]+"), Qt::SkipEmptyParts);
    models += QStringList{m_settings->ai_model, selected};
    m_model->clear();
    for (const auto& value : models) {
        const auto id = value.trimmed();
        if (!id.isEmpty() && m_model->findText(id) < 0) m_model->addItem(id);
    }
    m_model->setCurrentText(selected);
    m_refreshing = false;
    refreshChoices();
}

void AiModelSelector::refreshChoices()
{
    if (!m_settings) return;
    m_refreshing = true;
    m_activeModel = m_model->currentText().trimmed();
    const auto options = AiRequestOptions::fromSettings(*m_settings, m_activeModel);
    const auto caps = ModelCapabilities::suggestions(options.modelMetadata, options.apiBase, m_activeModel);
    const auto provider = getProviderConfig(options.provider);
    // 只提供能编码到请求中的开关。仅支持推理强度的接口仍可选择右侧档位。
    const bool switchKnown = !caps.thinkingFormat.isEmpty()
        || provider.thinkingStyle != ThinkingStyle::None
        || options.thinkingFormat == "thinking" || options.thinkingFormat == "enable_thinking";
    if (caps.reasoning == false) m_choices.remove(m_activeModel);
    const auto body = ApiClient::buildRequestBody(options.toChatParams({}), false);
    const auto thinking = thinkingLabel(body);
    const auto effortValue = body.value("reasoning_effort");
    const auto effort = effortValue.isUndefined() ? QStringLiteral("自动") : effortValue.toString("自定义");
    auto& choice = m_choices[m_activeModel];
    // 仅撤销被新配置替换的临时选择，保存截图等无关设置不应重置翻译页。
    if (choice.savedThinking != thinking) choice.thinking = "profile";
    if (choice.savedEffort != effort) choice.effort = "profile";
    choice.savedThinking = thinking;
    choice.savedEffort = effort;
    m_thinking->setEnabled(caps.reasoning != false);
    m_effort->setEnabled(caps.reasoning != false);
    m_thinking->clear();
    m_thinking->addItem(thinking + "（继承）", "profile");
    m_thinking->addItem("自动（不发送）", "auto");
    if (switchKnown && caps.reasoning != false) {
        for (const auto& mode : caps.thinkingModes.value_or(QStringList{"on", "off"}))
            m_thinking->addItem(mode == "on" ? "开启" : "关闭", mode);
    }
    if (m_thinking->findData(choice.thinking) < 0) choice.thinking = "profile";
    m_thinking->setCurrentIndex(m_thinking->findData(choice.thinking));
    m_effort->clear();
    m_effort->addItem(effort + "（继承）", "profile");
    m_effort->addItem("auto");
    for (const auto& level : caps.effortChoices())
        if (m_effort->findText(level) < 0) m_effort->addItem(level);
    if (choice.effort != "profile") m_effort->setCurrentText(choice.effort);
    const QString source = caps.effortSource == ModelCapabilities::Source::Upstream ? "接口声明"
        : caps.effortSource == ModelCapabilities::Source::Documentation ? "模型文档候选" : "通用候选，支持情况未知";
    const QString status = caps.reasoning == false ? "模型不支持深度思考"
        : !switchKnown ? "开关格式未知，可选档位或在 AI 设置中指定字段"
        : "思考档位参考" + source;
    m_hint->setText(QString("%1 · %2 · 临时选择仅对本页生效").arg(provider.label, status));
    m_effort->setToolTip(QString("继承模型档位 %1（含高级 JSON）。临时选择覆盖 reasoning_effort，auto 不发送。")
        .arg(effort));
    m_thinking->setToolTip("继承模型的思考配置（含高级 JSON）。临时选择覆盖本次请求的思考字段。低档位不等于关闭思考。");
    m_refreshing = false;
    emit modelChanged(m_activeModel);
}

QString AiModelSelector::effortSelection() const
{
    return m_effort->currentText() == m_effort->itemText(0)
        ? QStringLiteral("profile") : m_effort->currentText().trimmed();
}

void AiModelSelector::rememberChoice()
{
    if (m_refreshing) return;
    auto& choice = m_choices[m_activeModel];
    choice.thinking = m_thinking->currentData().toString();
    choice.effort = effortSelection();
}

AiRequestOptions AiModelSelector::snapshot()
{
    refresh(); // Settings may have been saved while this window remained open.
    if (!m_settings) return {};
    auto options = AiRequestOptions::fromSettings(*m_settings, m_model->currentText());
    options.model = m_model->currentText().trimmed(); // Empty user input remains a validation error.
    const auto choice = m_choices.value(m_activeModel);
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(options.extraBody.toUtf8(), &parseError);
    auto extra = doc.object();
    if (choice.thinking != "profile") {
        options.thinking = choice.thinking;
        extra.remove("thinking");
        extra.remove("enable_thinking");
    }
    if (choice.effort != "profile") {
        options.reasoningEffort = choice.effort;
        extra.remove("reasoning_effort");
    }
    // Preserve invalid JSON so normal request validation still reports it.
    if (doc.isObject() && parseError.error == QJsonParseError::NoError)
        options.extraBody = QString::fromUtf8(QJsonDocument(extra).toJson(QJsonDocument::Compact));
    return options;
}

void AiModelSelector::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
}

bool AiModelSelector::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::FocusIn) refresh();
    return QWidget::eventFilter(watched, event);
}
