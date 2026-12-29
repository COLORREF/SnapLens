#include "settings_view.h"
#include "settings.h"
#include "translate/ai_client.h"
#include "translate/ai_request_options.h"
#include "translate/model_capabilities.h"
#include "translate/providers.h"
#include "log/log_manager.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QVBoxLayout>

using namespace SnapUi;

namespace {
/// WinUI3 的错误语义色（ElaTheme 未提供，按主题给一对）。
QColor errorColor()
{
    return eTheme->getThemeMode() == ElaThemeType::Dark
               ? QColor(QStringLiteral("#FF99A4"))
               : QColor(QStringLiteral("#C42B1C"));
}

}

// 页面：AI 服务
// ============================================================================

QWidget* SettingsView::buildAiSettingsTab()
{
    auto* page = new SettingsPage("AI 服务",
                                  "选择预设服务，或连接本地、代理及反代的 OpenAI 兼容接口。");

    page->addSection("连接");
    auto* providerCard = new SettingsCard("服务商", "自定义服务可填写本机或代理地址", page);
    m_aiProviderCombo = new ElaComboBox(providerCard);
    m_aiProviderCombo->setObjectName("aiProviderCombo");
    for (const auto& pid : PROVIDER_CONFIGS.keys())
        m_aiProviderCombo->addItem(PROVIDER_CONFIGS[pid].label, pid);
    const int pidx = m_aiProviderCombo->findData(m_settings->ai_provider);
    if (pidx >= 0) m_aiProviderCombo->setCurrentIndex(pidx);
    m_aiProviderCombo->setMinimumWidth(190);
    providerCard->addControl(m_aiProviderCombo);
    // 连接放在初始下标设置之后：避免构造期把已保存的 API 地址/Key 覆盖成服务商默认值
    connect(m_aiProviderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsView::onProviderChanged);
    page->addBlock(providerCard);

    auto* keyCard = new SettingsCard("API Key", "自定义服务可留空；仅保存在本机 settings.json 中", page);
    keyCard->setControlStretch(1);
    m_aiApiKeyEdit = new ElaLineEdit(keyCard);
    m_aiApiKeyEdit->setObjectName("aiApiKeyEdit");
    m_aiApiKeyEdit->setText(m_settings->ai_api_key);
    m_aiApiKeyEdit->setPlaceholderText("sk-...");
    m_aiApiKeyEdit->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    m_aiApiKeyEdit->setMinimumWidth(240);
    keyCard->addControl(m_aiApiKeyEdit);
    page->addBlock(keyCard);

    auto* baseCard = new SettingsCard("接口根地址", "例如 http://127.0.0.1:5001/v1；自动请求 /models 和 /chat/completions", page);
    baseCard->setControlStretch(1);
    m_aiApiBaseEdit = new ElaLineEdit(baseCard);
    m_aiApiBaseEdit->setObjectName("aiApiBaseEdit");
    m_aiApiBaseEdit->setText(m_settings->ai_api_base);
    m_aiApiBaseEdit->setPlaceholderText("http://127.0.0.1:5001/v1");
    m_aiApiBaseEdit->setMinimumWidth(240);
    baseCard->addControl(m_aiApiBaseEdit);
    page->addBlock(baseCard);

    auto* customModelsCard = new SettingsCard("手动模型列表", "仅自定义服务：用逗号分隔模型 ID；也可直接在下方输入模型", page);
    customModelsCard->setControlStretch(1);
    m_aiCustomModelsEdit = new ElaLineEdit(customModelsCard);
    m_aiCustomModelsEdit->setObjectName("aiCustomModelsEdit");
    m_aiCustomModelsEdit->setText(m_settings->ai_custom_models);
    m_aiCustomModelsEdit->setPlaceholderText("model-a, model-b");
    m_aiCustomModelsEdit->setMinimumWidth(240);
    customModelsCard->addControl(m_aiCustomModelsEdit);
    m_aiCustomModelsCard = customModelsCard;
    page->addBlock(customModelsCard);
    customModelsCard->setVisible(m_settings->ai_provider == "custom");

    auto* modelCard = new SettingsCard("模型", "可直接输入，也可从服务商拉取", page);
    modelCard->setControlStretch(1);
    auto* modelHost = new QWidget(modelCard);
    auto* modelRow = new QHBoxLayout(modelHost);
    modelRow->setContentsMargins(0, 0, 0, 0);
    modelRow->setSpacing(8);
    m_aiModelCombo = new ElaComboBox(modelHost);
    m_aiModelCombo->setObjectName("aiModelCombo");
    m_aiModelCombo->setEditable(true);
    m_aiModelCombo->setMinimumWidth(200);
    m_aiModelCombo->setCurrentText(m_settings->ai_model);
    m_aiModelCombo->setPlaceholderText("输入模型名称，或点击右侧按钮获取");
    connect(m_aiCustomModelsEdit, &QLineEdit::editingFinished, this, [this] {
        if (m_aiProviderCombo->currentData().toString() != "custom") return;
        const QSignalBlocker blocker(m_aiModelCombo);
        const QString selected = m_aiModelCombo->currentText();
        m_aiModelCombo->clear();
        for (const QString& value : m_aiCustomModelsEdit->text().split(QRegularExpression("[,，;；]"), Qt::SkipEmptyParts)) {
            const QString model = value.trimmed();
            if (!model.isEmpty() && m_aiModelCombo->findText(model) < 0) m_aiModelCombo->addItem(model);
        }
        m_aiModelCombo->setCurrentText(selected);
    });
    modelRow->addWidget(m_aiModelCombo, 1);
    m_fetchModelsBtn = secondaryButton("获取模型与能力", modelHost);
    m_fetchModelsBtn->setMinimumWidth(120);
    m_fetchModelsBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_fetchModelsBtn, &QPushButton::clicked, this, &SettingsView::onFetchModels);
    modelRow->addWidget(m_fetchModelsBtn);
    modelCard->addControl(modelHost);
    page->addBlock(modelCard);

    // 拉取失败时的说明条（默认隐藏）
    m_aiErrorRow = new QWidget(page);
    auto* errLayout = new QHBoxLayout(m_aiErrorRow);
    errLayout->setContentsMargins(12, 8, 12, 8);
    m_aiErrorLabel = new ElaText(m_aiErrorRow);
    m_aiErrorLabel->setTextPixelSize(12);
    m_aiErrorLabel->setIsWrapAnywhere(true);
    bindTheme(m_aiErrorLabel, [this] {
        m_aiErrorLabel->setStyleSheet(
            QStringLiteral("background: transparent; color: %1;")
                .arg(errorColor().name(QColor::HexArgb)));
    });
    errLayout->addWidget(m_aiErrorLabel);
    m_aiErrorRow->setVisible(false);
    page->addBlock(m_aiErrorRow, 0);

    // 服务商能力与文档来源提示：参数是否支持、区间上下限都随服务商变化，
    // 在页面顶部说明依据，避免用户按经验乱填后收到 400。
    m_aiParamHintRow = new QWidget(page);
    auto* hintLayout = new QHBoxLayout(m_aiParamHintRow);
    hintLayout->setContentsMargins(12, 8, 12, 8);
    m_aiParamHint = new ElaText(m_aiParamHintRow);
    m_aiParamHint->setTextPixelSize(12);
    m_aiParamHint->setIsWrapAnywhere(true);
    bindTheme(m_aiParamHint, [this] {
        m_aiParamHint->setStyleSheet(QStringLiteral("background: transparent; color: %1;")
                                         .arg(eTheme->getThemeMode() == ElaThemeType::Dark
                                                  ? QStringLiteral("#9DA5B2")
                                                  : QStringLiteral("#5A5F6A")));
    });
    hintLayout->addWidget(m_aiParamHint);
    page->addBlock(m_aiParamHintRow, 0);

    // 常用参数：普通用户真正会调的两项，直接平铺。
    page->addSection("常用参数", "参数按接口地址和模型分别保存；可选参数默认不发送。");

    auto* maxTokensCard = spinRow(
        "最大输出 Token",
        "单次输出预算，不是上下文窗口；关闭自定义时由模型决定",
        m_settings->ai_max_tokens, 1, 2147483647, 256, QString(),
        &m_aiMaxTokens, page);
    page->addBlock(maxTokensCard);
    m_aiMaxTokensCard = maxTokensCard;

    auto* timeoutCard = spinRow("连接与发送超时", "限制建立连接和发送请求的时间，不限制 AI 思考与生成总时长",
                                m_settings->ai_timeout, 5, 120, 5, " 秒",
                                &m_aiTimeout, page);
    page->addBlock(timeoutCard);
    page->addBlock(spinRow("响应空闲超时", "连续未收到响应数据才计时；思考文本和心跳会重置。0 表示不限，适合长推理及非流式请求",
        m_settings->ai_response_idle_timeout, 0, 3600, 30, " 秒", &m_aiResponseIdleTimeout, page));
    m_aiResponseIdleTimeout->setSpecialValueText("不限");

    page->addSection("思考与推理",
                     "显式设置前请确认当前模型支持；自动表示不发送，未知模型可使用高级 JSON。");

    auto* thinkingCard = new SettingsCard(
        "思考模式", "开启后模型先推理再作答；自动表示不发送该字段", page);
    m_aiThinkingCombo = new ElaComboBox(thinkingCard);
    m_aiThinkingCombo->setObjectName(QStringLiteral("aiThinkingCombo"));
    m_aiThinkingCombo->addItem("自动（不发送）", "auto");
    m_aiThinkingCombo->addItem("开启思考", "on");
    m_aiThinkingCombo->addItem("关闭思考", "off");
    m_aiThinkingCombo->setMinimumWidth(200);
    {
        const int idx = m_aiThinkingCombo->findData(m_settings->ai_thinking);
        if (idx >= 0) m_aiThinkingCombo->setCurrentIndex(idx);
    }
    thinkingCard->addControl(m_aiThinkingCombo);
    page->addBlock(thinkingCard);
    m_aiThinkingCard = thinkingCard;

    auto* effortCard = new SettingsCard(
        "推理强度", "优先显示上游声明的档位；无资料时显示通用候选，可手动输入", page);
    m_aiEffortCombo = new ElaComboBox(effortCard);
    m_aiEffortCombo->setObjectName(QStringLiteral("aiEffortCombo"));
    m_aiEffortCombo->setMinimumWidth(200);
    effortCard->addControl(m_aiEffortCombo);
    page->addBlock(effortCard);
    m_aiEffortCard = effortCard;

    // 高级设置：采样、惩罚项、种子、停止序列等细粒度参数默认收起，
    // 普通用户无需关心；留「自动」即不发送，交给服务商默认值。
    m_aiAdvanced = new AdvancedSection(
        "高级设置",
        "采样、惩罚项与停止序列等细粒度参数。留「自动」即不发送，使用服务商默认值；"
        "显式值原样发送，是否支持由当前模型决定。",
        page);
    m_aiAdvanced->setObjectName(QStringLiteral("aiAdvancedSection"));
    page->addBlock(m_aiAdvanced);

    auto* doSampleCard = new SettingsCard(
        "启用采样", "显式发送 do_sample；是否支持及与温度的关系由当前模型决定", m_aiAdvanced);
    m_aiDoSampleCombo = new ElaComboBox(doSampleCard);
    m_aiDoSampleCombo->setObjectName(QStringLiteral("aiDoSampleCombo"));
    m_aiDoSampleCombo->addItem("自动（不发送，用服务商默认）", "auto");
    m_aiDoSampleCombo->addItem("开启采样", "on");
    m_aiDoSampleCombo->addItem("关闭采样（发送 false）", "off");
    m_aiDoSampleCombo->setMinimumWidth(220);
    {
        const int idx = m_aiDoSampleCombo->findData(m_settings->ai_do_sample);
        if (idx >= 0) m_aiDoSampleCombo->setCurrentIndex(idx);
    }
    doSampleCard->addControl(m_aiDoSampleCombo);
    m_aiAdvanced->addRow(doSampleCard);
    m_aiDoSampleCard = doSampleCard;

    auto* tempCard = decimalSliderRow(
        "温度 Temperature",
        "可选采样参数；只有勾选自定义才发送",
        m_settings->ai_temperature, 0.0, 2.0, 2, QString(), &m_aiTemperature, m_aiAdvanced);
    m_aiAdvanced->addRow(tempCard);

    auto* topPCard = decimalSliderRow(
        "Top P（核采样）",
        "通常与温度二选一调整；只有勾选自定义才发送",
        m_settings->ai_top_p, 0.0, 1.0, 2, QString(), &m_aiTopP, m_aiAdvanced);
    m_aiAdvanced->addRow(topPCard);

    auto* freqCard = decimalSliderRow(
        "频率惩罚 Frequency Penalty",
        "正值抑制重复用词；0 为不惩罚",
        m_settings->ai_frequency_penalty, -2.0, 2.0, 2, QString(),
        &m_aiFrequencyPenalty, m_aiAdvanced);
    m_aiAdvanced->addRow(freqCard);

    auto* presCard = decimalSliderRow(
        "存在惩罚 Presence Penalty",
        "正值鼓励引入新内容；0 为不惩罚",
        m_settings->ai_presence_penalty, -2.0, 2.0, 2, QString(),
        &m_aiPresencePenalty, m_aiAdvanced);
    m_aiAdvanced->addRow(presCard);

    auto* seedCard = new SettingsCard("随机种子 Seed",
                                      "勾选自定义才发送；0 也可作为显式种子",
                                      m_aiAdvanced);
    m_aiSeedEdit = new ElaLineEdit(seedCard);
    m_aiSeedEdit->setText(QString::number(m_settings->ai_seed));
    m_aiSeedEdit->setPlaceholderText("整数种子");
    m_aiSeedEdit->setFixedWidth(120);
    seedCard->addControl(m_aiSeedEdit);
    m_aiAdvanced->addRow(seedCard);

    auto* stopPanel = new PanelCard("停止序列",
                                    "留空不发送；每行一项，数量限制由当前模型决定", m_aiAdvanced);
    m_aiStopEdit = new ElaPlainTextEdit(stopPanel);
    m_aiStopEdit->setObjectName(QStringLiteral("aiStopEdit"));
    m_aiStopEdit->setPlainText(m_settings->ai_stop);
    m_aiStopEdit->setPlaceholderText("每行一个停止词，例如：\n###\n</answer>");
    m_aiStopEdit->setMinimumHeight(84);
    stopPanel->setContent(m_aiStopEdit);
    m_aiAdvanced->addRow(stopPanel);
    m_aiStopRows = {stopPanel};

    auto* streamUsageCard = toggleRow(
        "流式请求附带用量统计",
        "在流式响应末尾返回 token 用量（stream_options.include_usage）",
        m_settings->ai_stream_usage, &m_aiStreamUsage, m_aiAdvanced);
    if (m_aiStreamUsage) m_aiStreamUsage->setObjectName(QStringLiteral("aiStreamUsageToggle"));
    m_aiAdvanced->addRow(streamUsageCard);
    m_aiStreamUsageRows = {streamUsageCard};

    m_aiTemperatureRows = {tempCard, topPCard};
    m_aiPenaltyRows = {freqCard, presCard};
    m_aiSeedRows = {seedCard};

    for (const auto& entry : QList<QPair<QString, QWidget*>>{
            {"max_tokens", maxTokensCard}, {"temperature", tempCard},
            {"top_p", topPCard}, {"frequency_penalty", freqCard},
            {"presence_penalty", presCard}, {"seed", seedCard}}) {
        auto* check = new ElaCheckBox("自定义（发送）", entry.second);
        check->setObjectName("aiSend_" + entry.first);
        static_cast<SettingsCard*>(entry.second)->addControl(check);
        m_aiParameterChecks[entry.first] = check;
        QWidget* editor = entry.first == "max_tokens" ? static_cast<QWidget*>(m_aiMaxTokens)
            : entry.first == "temperature" ? static_cast<QWidget*>(m_aiTemperature)
            : entry.first == "top_p" ? static_cast<QWidget*>(m_aiTopP)
            : entry.first == "frequency_penalty" ? static_cast<QWidget*>(m_aiFrequencyPenalty)
            : entry.first == "presence_penalty" ? static_cast<QWidget*>(m_aiPresencePenalty)
            : static_cast<QWidget*>(m_aiSeedEdit);
        editor->setEnabled(false);
        connect(check, &QCheckBox::toggled, editor, &QWidget::setEnabled);
    }
    auto* outputFieldCard = new SettingsCard("输出长度字段", "预设只建议字段形式；上限取决于实际模型", m_aiAdvanced);
    m_aiOutputField = new ElaComboBox(outputFieldCard);
    m_aiOutputField->addItem("自动（上游声明 → 预设）", "auto");
    m_aiOutputField->addItem("max_tokens", "max_tokens");
    m_aiOutputField->addItem("max_completion_tokens", "max_completion_tokens");
    outputFieldCard->addControl(m_aiOutputField);
    m_aiAdvanced->addRow(outputFieldCard);
    auto* thinkingFormatCard = new SettingsCard("思考开关字段", "其他形式请留思考模式为自动，在下方填写 JSON", m_aiAdvanced);
    m_aiThinkingFormat = new ElaComboBox(thinkingFormatCard);
    m_aiThinkingFormat->addItem("自动（上游声明 → 预设）", "auto");
    m_aiThinkingFormat->addItem("thinking.type", "thinking");
    m_aiThinkingFormat->addItem("enable_thinking", "enable_thinking");
    thinkingFormatCard->addControl(m_aiThinkingFormat);
    m_aiAdvanced->addRow(thinkingFormatCard);

    m_aiEffortCombo->setEditable(true);
    for (const QString& value : {"auto", "none", "minimal", "low", "medium", "high", "xhigh", "max"})
        m_aiEffortCombo->addItem(value, value);
    m_aiEffortCombo->setToolTip("auto 表示不发送。其他值为常见示例，不代表当前模型支持；可直接输入。");
    auto* extraCard = new PanelCard("自定义请求参数（当前模型）",
        "JSON 对象覆盖上述字段；嵌套对象整体替换；顶层 null 删除字段。不能覆盖 model/messages/stream。不要填写密钥。",
        m_aiAdvanced);
    m_aiExtraBody = new ElaPlainTextEdit(extraCard);
    m_aiExtraBody->setObjectName("aiExtraBody");
    m_aiExtraBody->setPlaceholderText("{\n  \"reasoning_effort\": \"high\"\n}");
    m_aiExtraBody->setMinimumHeight(130);
    extraCard->setContent(m_aiExtraBody);
    m_aiAdvanced->addRow(extraCard);
    auto* previewCard = new PanelCard("请求参数预览",
        "点击刷新查看实际字段。消息为示例，不含 API Key；预览不发送网络请求。",
        m_aiAdvanced);
    auto* previewHost = new QWidget(previewCard);
    auto* previewLayout = new QVBoxLayout(previewHost);
    auto* previewButton = new ElaPushButton("刷新请求预览", previewHost);
    m_aiRequestPreview = new ElaPlainTextEdit(previewHost);
    m_aiRequestPreview->setReadOnly(true);
    m_aiRequestPreview->setMinimumHeight(160);
    previewLayout->addWidget(previewButton);
    previewLayout->addWidget(m_aiRequestPreview);
    previewCard->setContent(previewHost);
    m_aiAdvanced->addRow(previewCard);
    auto* metadataCard = new PanelCard("上游模型资料（缓存）",
        "获取模型与能力时刷新，失败保留缓存。仅展示接口实际返回的内容；资料可能过期或不完整。",
        m_aiAdvanced);
    m_aiMetadataPreview = new ElaPlainTextEdit(metadataCard);
    m_aiMetadataPreview->setObjectName("aiMetadataPreview");
    m_aiMetadataPreview->setReadOnly(true);
    m_aiMetadataPreview->setMinimumHeight(150);
    metadataCard->setContent(m_aiMetadataPreview);
    m_aiAdvanced->addRow(metadataCard);
    connect(previewButton, &QPushButton::clicked, this, &SettingsView::previewAiRequest);
    for (auto* slider : {m_aiTemperature, m_aiTopP, m_aiFrequencyPenalty, m_aiPresencePenalty})
        connect(slider, &QSlider::valueChanged, m_aiRequestPreview, &QPlainTextEdit::clear);
    for (auto* combo : {m_aiThinkingCombo, m_aiDoSampleCombo, m_aiEffortCombo, m_aiThinkingFormat, m_aiOutputField})
        connect(combo, &QComboBox::currentTextChanged, m_aiRequestPreview, &QPlainTextEdit::clear);
    for (auto* check : m_aiParameterChecks)
        connect(check, &QCheckBox::toggled, m_aiRequestPreview, &QPlainTextEdit::clear);
    connect(m_aiExtraBody, &QPlainTextEdit::textChanged, m_aiRequestPreview, &QPlainTextEdit::clear);
    connect(m_aiStopEdit, &QPlainTextEdit::textChanged, m_aiRequestPreview, &QPlainTextEdit::clear);
    connect(m_aiSeedEdit, &QLineEdit::textChanged, m_aiRequestPreview, &QPlainTextEdit::clear);
    connect(m_aiMaxTokens, &QSpinBox::valueChanged, m_aiRequestPreview, &QPlainTextEdit::clear);
    connect(m_aiStreamUsage, &ElaToggleSwitch::toggled, m_aiRequestPreview, &QPlainTextEdit::clear);
    connect(m_aiModelCombo, &QComboBox::currentTextChanged, this, [this] { switchAiProfile(); });
    // setText 不触发 editingFinished。地址自动回填后立即定位配置，不能等到保存时再切换。
    connect(m_aiApiBaseEdit, &QLineEdit::textChanged, this, [this] {
        ++m_fetchGen;
        if (!m_aiApiBaseEdit->isModified()) switchAiProfile();
    });
    connect(m_aiApiBaseEdit, &QLineEdit::editingFinished, this, &SettingsView::switchAiProfile);
    m_aiProfiles = QJsonDocument::fromJson(m_settings->ai_model_profiles.toUtf8()).object();
    m_aiMetadata = QJsonDocument::fromJson(m_settings->ai_model_metadata.toUtf8()).object();
    applyAiProfile(m_settings->toDict());
    switchAiProfile();
    appendPageReset(page, "ai_settings", "AI 设置页面");
    refreshAiPage();
    return page;
}

// ============================================================================
void SettingsView::onProviderChanged(int)
{
    const QSignalBlocker modelBlocker(m_aiModelCombo);
    const QSignalBlocker baseBlocker(m_aiApiBaseEdit);
    ++m_fetchGen;
    QString newPid = m_aiProviderCombo->currentData().toString();
    auto cfg = getProviderConfig(newPid);
    if (!m_currentProvider.isEmpty() && m_currentProvider != newPid) {
        m_providerKeys[m_currentProvider] = m_aiApiKeyEdit->text().trimmed();
        m_providerBases[m_currentProvider] = m_aiApiBaseEdit->text().trimmed();
        m_providerModels[m_currentProvider] = m_aiModelCombo->currentText().trimmed();
    }
    if (newPid != m_currentProvider) {
        m_aiApiBaseEdit->setText(m_providerBases.value(newPid, cfg.apiBase));
        m_aiApiKeyEdit->setText(m_providerKeys.value(newPid));
        m_aiModelCombo->clear();
        m_aiModelCombo->addItems(m_aiMetadata.value(providerEndpoint(m_aiApiBaseEdit->text(), "models").toString())
            .toObject().value("models").toObject().keys());
        if (newPid == "custom") {
            for (const QString& value : m_aiCustomModelsEdit->text().split(QRegularExpression("[,，;；]"), Qt::SkipEmptyParts)) {
                const QString model = value.trimmed();
                if (!model.isEmpty() && m_aiModelCombo->findText(model) < 0) m_aiModelCombo->addItem(model);
            }
        }
        m_aiModelCombo->setCurrentText(m_providerModels.value(newPid, cfg.defaultModel));
    }
    m_aiCustomModelsCard->setVisible(newPid == "custom");
    m_currentProvider = newPid;
    switchAiProfile();
}

void SettingsView::refreshAiPage()
{
    if (!m_aiParamHint || !m_aiModelCombo) return;
    QString hint = "接口格式：OpenAI Chat Completions。自动参数不发送；显式值不按服务商静默裁剪。";
    const auto endpoint = providerEndpoint(m_aiApiBaseEdit->text(), "models").toString();
    const auto cache = m_aiMetadata.value(endpoint).toObject();
    const auto info = ModelCapabilities::cachedModel(m_aiMetadata, m_aiApiBaseEdit->text(),
                                                    m_aiModelCombo->currentText());
    const auto caps = ModelCapabilities::suggestions(info, m_aiApiBaseEdit->text(), m_aiModelCombo->currentText());
    hint += !caps.imageInput ? "\n图片输入：未声明，可在截图翻译中手动选择直传。"
        : !*caps.imageInput ? "\n图片输入：接口声明不支持。"
        : caps.imageSource == ModelCapabilities::Source::Upstream ? "\n图片输入：接口声明支持。" : "\n图片输入：官方模型文档支持。";
    const bool upstreamEfforts = caps.effortSource == ModelCapabilities::Source::Upstream;
    const bool upstreamThinkingModes = caps.thinkingSource == ModelCapabilities::Source::Upstream;
    const bool documentedEfforts = caps.effortSource == ModelCapabilities::Source::Documentation;
    const bool documentedThinkingModes = caps.thinkingSource == ModelCapabilities::Source::Documentation;
    if (m_aiMetadataPreview) m_aiMetadataPreview->setPlainText(info.isEmpty()
        ? QStringLiteral("尚未获取该端点/模型的资料，可点击“获取模型与能力”。")
        : QStringLiteral("获取时间：%1\n来源：%2\n\n%3").arg(
            cache.value("fetched_at").toString(), endpoint,
            QString::fromUtf8(QJsonDocument(info).toJson(QJsonDocument::Indented))));
    auto number = [](qint64 value) { return value > 0 ? QString::number(value) : QStringLiteral("未知"); };
    hint += QString("\n上游资料：上下文窗口 %1；输入上限 %2；输出上限 %3。")
        .arg(number(caps.contextWindow), number(caps.maxInputTokens), number(caps.maxOutputTokens));
    if (!info.isEmpty()) hint += " 获取时间：" + cache.value("fetched_at").toString();
    if (caps.parameters)
        hint += "\n上游声明的参数：" + (caps.parameters->isEmpty() ? QStringLiteral("空列表") : caps.parameters->join(", "));
    const QString effortSource = upstreamEfforts ? QStringLiteral("上游缓存中的档位声明")
        : (documentedEfforts ? QStringLiteral("GLM 模型作者文档候选（列表接口未返回档位）")
        : (caps.reasoning && !*caps.reasoning ? QStringLiteral("上游声明不支持推理")
                                            : QStringLiteral("通用候选（当前模型未声明档位）")));
    if (m_aiEffortCombo) {
        const QSignalBlocker blocker(m_aiEffortCombo);
        const QString selected = m_aiEffortCombo->currentText().trimmed();
        m_aiEffortCombo->clear();
        m_aiEffortCombo->addItem("auto", "auto");
        for (const auto& effort : caps.effortChoices())
            if (effort != "auto") m_aiEffortCombo->addItem(effort, effort);
        // Refresh suggestions without converting, discarding or activating a saved choice.
        if (!selected.isEmpty() && m_aiEffortCombo->findText(selected) < 0)
            m_aiEffortCombo->addItem(selected, selected);
        m_aiEffortCombo->setCurrentText(selected.isEmpty() ? QStringLiteral("auto") : selected);
        m_aiEffortCombo->setToolTip(effortSource + "。auto 不发送；其他值按 reasoning_effort 原样发送。"
            "目录中的内部档位 ID 不一定是 API 取值；不同字段或关闭语义请使用高级 JSON。"
            + (caps.defaultEffort.isEmpty() ? QString{} : (upstreamEfforts ? " 上游声明的默认档位：" : " 文档给出的默认档位：") + caps.defaultEffort));
        if (caps.efforts && selected != "auto" && !selected.isEmpty() && !caps.efforts->contains(selected))
            hint += upstreamEfforts ? "\n当前档位不在上游声明中，已保留你的设置；请确认该通道支持此值。"
                : "\n当前档位不在文档候选中，已保留你的设置；请确认该通道支持此值。";
    }
    if (m_aiThinkingCombo) {
        const QSignalBlocker blocker(m_aiThinkingCombo);
        const QString selected = m_aiThinkingCombo->currentData().toString();
        const QStringList modes = caps.thinkingModes.value_or(
            caps.reasoning && !*caps.reasoning ? QStringList{} : QStringList{"on", "off"});
        m_aiThinkingCombo->clear();
        m_aiThinkingCombo->addItem("自动（不发送）", "auto");
        for (const auto& mode : modes)
            m_aiThinkingCombo->addItem(mode == "on" ? "开启思考" : "关闭思考", mode);
        if (!selected.isEmpty() && m_aiThinkingCombo->findData(selected) < 0)
            m_aiThinkingCombo->addItem(selected == "on" ? "开启思考（已保存）" : "关闭思考（已保存）", selected);
        m_aiThinkingCombo->setCurrentIndex(qMax(0, m_aiThinkingCombo->findData(selected)));
        m_aiThinkingCombo->setToolTip(upstreamThinkingModes ? "选项来自上游明确声明的开关形式。"
            : documentedThinkingModes ? "选项来自 GLM 模型作者文档，非模型列表接口声明；此模型不能关闭思考。"
            : "上游未声明可用的开关形式。通用选项是否可用取决于模型；可在高级设置指定字段。易混淆：支持思考不代表允许关闭思考。");
        if (documentedThinkingModes && selected == "off")
            hint += "\n该 GLM 模型文档不支持关闭思考；已保留你的旧设置，发送前请改为自动或开启。";
    }
    hint += "\n推理档位来源：" + effortSource;
    if (!caps.defaultEffort.isEmpty()) hint += (upstreamEfforts ? "；声明的默认值：" : "；文档默认值：")
        + caps.defaultEffort + "（不会自动发送）";
    if (caps.reasoning && !*caps.reasoning)
        hint += "\n上游声明不支持推理；如仍需发送，请手动设置并确认该通道的实际支持情况。";
    if (caps.maxOutputTokens > 0 && m_aiParameterChecks.value("max_tokens")
        && m_aiParameterChecks.value("max_tokens")->isChecked() && m_aiMaxTokens->value() > caps.maxOutputTokens)
        hint += "\n当前输出预算超过缓存声明的上限，已保留你的设置；请核对上限或刷新模型资料。";
    hint += "\n资料仅供参考；支持推理不代表允许关闭。上下文容量、输入上限和输出预算分别处理。";
    m_aiParamHint->setText(hint);
}

QJsonObject SettingsView::captureAiProfile() const
{
    QStringList enabled;
    for (auto it = m_aiParameterChecks.begin(); it != m_aiParameterChecks.end(); ++it)
        if (it.value()->isChecked()) enabled.append(it.key());
    return {
        {"ai_enabled_parameters", enabled.join(',')},
        {"ai_temperature", m_aiTemperature->value() / 100.0},
        {"ai_top_p", m_aiTopP->value() / 100.0},
        {"ai_frequency_penalty", m_aiFrequencyPenalty->value() / 100.0},
        {"ai_presence_penalty", m_aiPresencePenalty->value() / 100.0},
        {"ai_max_tokens", m_aiMaxTokens->value()},
        {"ai_seed", m_aiSeedEdit->text()},
        {"ai_do_sample", m_aiDoSampleCombo->currentData().toString()},
        {"ai_thinking", m_aiThinkingCombo->currentData().toString()},
        {"ai_reasoning_effort", m_aiEffortCombo->currentText().trimmed()},
        {"ai_thinking_format", m_aiThinkingFormat->currentData().toString()},
        {"ai_max_tokens_field", m_aiOutputField->currentData().toString()},
        {"ai_stop", m_aiStopEdit->toPlainText()},
        {"ai_stream_usage", m_aiStreamUsage->getIsToggled()},
        {"ai_extra_body", m_aiExtraBody->toPlainText()}
    };
}

void SettingsView::applyAiProfile(const QJsonObject& profile)
{
    const Settings s(profile);
    const auto enabled = s.ai_enabled_parameters.split(',');
    for (auto it = m_aiParameterChecks.begin(); it != m_aiParameterChecks.end(); ++it)
        it.value()->setChecked(enabled.contains(it.key()));
    m_aiTemperature->setValue(qRound(s.ai_temperature * 100));
    m_aiTopP->setValue(qRound(s.ai_top_p * 100));
    m_aiFrequencyPenalty->setValue(qRound(s.ai_frequency_penalty * 100));
    m_aiPresencePenalty->setValue(qRound(s.ai_presence_penalty * 100));
    m_aiMaxTokens->setValue(s.ai_max_tokens);
    m_aiSeedEdit->setText(profile.value("ai_seed").isString()
        ? profile.value("ai_seed").toString() : QString::number(s.ai_seed));
    m_aiDoSampleCombo->setCurrentIndex(qMax(0, m_aiDoSampleCombo->findData(s.ai_do_sample)));
    if (m_aiThinkingCombo->findData(s.ai_thinking) < 0)
        m_aiThinkingCombo->addItem(s.ai_thinking == "on" ? "开启思考" : "关闭思考", s.ai_thinking);
    m_aiThinkingCombo->setCurrentIndex(qMax(0, m_aiThinkingCombo->findData(s.ai_thinking)));
    m_aiEffortCombo->setCurrentText(s.ai_reasoning_effort);
    m_aiThinkingFormat->setCurrentIndex(qMax(0, m_aiThinkingFormat->findData(s.ai_thinking_format)));
    m_aiOutputField->setCurrentIndex(qMax(0, m_aiOutputField->findData(s.ai_max_tokens_field)));
    m_aiStopEdit->setPlainText(s.ai_stop);
    const QSignalBlocker usageBlocker(m_aiStreamUsage);
    m_aiStreamUsage->setIsToggled(s.ai_stream_usage);
    m_aiExtraBody->setPlainText(s.ai_extra_body);
    m_aiRequestPreview->clear();
}

void SettingsView::switchAiProfile()
{
    if (m_loadingAiProfile || !m_aiExtraBody) return;
    // JSON 数组编码避免地址/模型 ID 中分隔符引起键冲突；末尾斜杠统一。
    const QString key = aiModelProfileKey(m_aiApiBaseEdit->text(), m_aiModelCombo->currentText());
    if (key != m_aiProfileKey) {
        if (!m_aiProfileKey.isEmpty()) m_aiProfiles[m_aiProfileKey] = captureAiProfile();
        // 仅首次升级且无模型配置时保留旧配置；未知模型使用自动参数。
        if (!m_aiProfileKey.isEmpty() || !m_aiProfiles.isEmpty())
            applyAiProfile(m_aiProfiles.value(key).toObject());
        m_aiProfileKey = key;
    }
    refreshAiPage();
}

QJsonObject SettingsView::buildAiPreview(const QJsonObject& profile, QString& error) const
{
    auto p = AiRequestOptions::fromSettings(Settings(profile)).toChatParams({});
    p.provider = m_aiProviderCombo->currentData().toString();
    p.model = m_aiModelCombo->currentText().trimmed();
    p.modelMetadata = ModelCapabilities::cachedModel(m_aiMetadata, m_aiApiBaseEdit->text(), p.model);
    p.messages = QJsonArray{QJsonObject{{"role", "user"}, {"content", "（示例消息）"}}};
    return ApiClient::buildRequestBody(p, m_aiStreamThinking->getIsToggled(), &error);
}

void SettingsView::previewAiRequest()
{
    switchAiProfile();
    QString error;
    const auto body = buildAiPreview(captureAiProfile(), error);
    m_aiRequestPreview->setPlainText(error.isEmpty()
        ? QString::fromUtf8(QJsonDocument(body).toJson(QJsonDocument::Indented)) : error);
}

void SettingsView::onFetchModels()
{
    QString apiKey = m_aiApiKeyEdit->text().trimmed();
    QString apiBase = m_aiApiBaseEdit->text().trimmed();
    m_aiErrorRow->setVisible(false);
    if (apiKey.isEmpty() && providerNeedsApiKey(m_aiProviderCombo->currentData().toString())) {
        m_aiErrorLabel->setText("请先填写 API Key");
        m_aiErrorRow->setVisible(true);
        m_aiApiKeyEdit->setFocus();
        return;
    }
    if (providerEndpoint(apiBase, QStringLiteral("models")).isEmpty()) {
        m_aiErrorLabel->setText("请填写有效的 http:// 或 https:// 接口根地址");
        m_aiErrorRow->setVisible(true);
        m_aiApiBaseEdit->setFocus();
        return;
    }

    // 异步获取；回调校验请求代次，避免切换服务后旧结果覆盖新配置。
    m_fetchModelsBtn->setEnabled(false);
    m_fetchModelsBtn->setText("获取中…");
    const int gen = ++m_fetchGen;

    if (!m_aiClient) m_aiClient = std::make_unique<ApiClient>();
    m_aiClient->listModelsAsync(apiKey, apiBase, 10,
        [this, gen, apiBase](const ApiClient::ModelsResult& result) {
            m_fetchModelsBtn->setEnabled(true);
            m_fetchModelsBtn->setText("获取模型与能力");

            // 过期结果丢弃：期间用户已恢复默认/再次发起获取
            if (gen != m_fetchGen || apiBase != m_aiApiBaseEdit->text().trimmed()) {
                SNAP_LOG_DEBUG("SettingsView: 丢弃过期的模型列表结果（代次不匹配）");
                return;
            }
            if (result.errorCode == 0 && !result.modelIds.isEmpty()) {
                m_aiMetadata[providerEndpoint(apiBase, "models").toString()] = QJsonObject{
                    {"models", result.metadata},
                    {"fetched_at", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
                m_aiRequestPreview->clear();

                const QSignalBlocker blocker(m_aiModelCombo);
                const QString selected = m_aiModelCombo->currentText();
                m_aiModelCombo->clear();
                m_aiModelCombo->addItems(result.modelIds);
                if (!selected.isEmpty()) m_aiModelCombo->setCurrentText(selected);
                switchAiProfile();
            } else if (result.errorCode == -2) {
                m_aiErrorLabel->setText("请求超时。继续使用已有缓存；没有缓存时使用通用候选，已选参数保持不变。");
                m_aiErrorRow->setVisible(true);
            } else {
                QString hint = result.errorMsg.contains("鉴权")
                                   ? "API Key 鉴权失败，请确认 Key 是否正确"
                                   : "获取模型列表失败，可手动输入模型名称";
                m_aiErrorLabel->setText(hint + "\n" + result.errorMsg
                    + "\n继续使用已有缓存；没有缓存时使用通用候选，已选参数保持不变。");
                m_aiErrorRow->setVisible(true);
            }
        });
}
