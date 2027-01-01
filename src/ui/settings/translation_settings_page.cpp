#include "translation_settings_page.h"
#include "translate/model_capabilities.h"
#include "settings.h"
#include "ui/snapkit.h"
#include <QSignalBlocker>

using namespace SnapUi;

TranslationSettingsPage::TranslationSettingsPage(const Settings& s)
    : SettingsPage("翻译", "默认目标语言、翻译行为与提示词模板。")
{
    buildDefaultModels();
    m_defaultModels = s.ai.defaults;
    refreshDefaultModels(s.ai);
    addSection("默认行为");
    auto* langCard = new SettingsCard("默认目标语言", "AI 翻译页面和截图工具栏弹窗预选的语言", this);
    m_aiTargetLangCombo = new ElaComboBox(langCard);
    m_aiTargetLangCombo->setEditable(true);
    m_aiTargetLangCombo->addItems({
        "简体中文", "繁体中文（台湾）", "繁体中文（香港）",
        "英语", "日语", "韩语", "法语", "德语",
        "西班牙语", "葡萄牙语", "俄语", "阿拉伯语",
        "泰语", "越南语",
    });
    const int tli = m_aiTargetLangCombo->findText(s.ai_target_lang);
    if (tli >= 0) m_aiTargetLangCombo->setCurrentIndex(tli);
    else m_aiTargetLangCombo->setCurrentText(s.ai_target_lang);
    m_aiTargetLangCombo->setMinimumWidth(190);
    langCard->addControl(m_aiTargetLangCombo);
    addBlock(langCard);

    addBlock(toggleRow("图片翻译优先发送原图",
                             "发送完整图片前需手动确认。模型明确不支持图片时，自动切换为发送 OCR 文字。",
                             s.ai_prefer_image, &m_aiPreferImage, this));
    m_aiPreferImage->setObjectName("aiPreferImage");
    addBlock(toggleRow("截图工具栏翻译前确认",
                             "关闭后，工具栏弹窗可自动识别并发送文字。主页选图和直接发图始终需手动确认。",
                             s.ai_confirm_before_translate,
                             &m_aiConfirmBefore, this));
    addBlock(toggleRow("流式显示译文与思考过程",
                             "生成过程中更新译文，模型返回思考内容时可展开查看",
                             s.ai_stream_thinking,
                             &m_aiStreamThinking, this));
    connect(m_aiStreamThinking, &ElaToggleSwitch::toggled, this, &TranslationSettingsPage::streamingChanged);

    addSection("提示词", "占位符会在翻译时被替换，可按需微调语气与术语偏好。");
    {
        auto* panel = new PanelCard("图文翻译提示词",
                                    "本地 OCR 和发送原图共用，原文按编辑顺序单独发送。可用 {target_lang} 和 {scenario}", this);
        m_aiPromptEdit = new ElaPlainTextEdit(panel);
        m_aiPromptEdit->setPlainText(s.ai_translation_prompt);
        m_aiPromptEdit->setPlaceholderText(DEFAULT_TRANSLATION_PROMPT);
        m_aiPromptEdit->setMinimumHeight(140);
        panel->setContent(m_aiPromptEdit);
        addBlock(panel, Dim::SectionGap - Dim::RowGap);
    }
    {
        auto* panel = new PanelCard(
            "文本翻译提示词",
            "占位符：{source_text} 原文、{target_lang} 目标语言、{scenario} 翻译场景", this);
        m_textPromptEdit = new ElaPlainTextEdit(panel);
        m_textPromptEdit->setPlainText(s.text_translation_prompt);
        m_textPromptEdit->setPlaceholderText(DEFAULT_TEXT_TRANSLATION_PROMPT);
        m_textPromptEdit->setMinimumHeight(140);
        panel->setContent(m_textPromptEdit);
        addBlock(panel, Dim::SectionGap - Dim::RowGap);
    }
}

void TranslationSettingsPage::buildDefaultModels()
{
    addSection("默认模型", "选择固定模型后，翻译页临时切换只影响本次草稿。");
    using Mode = TranslationMode;
    const auto add = [this](Mode mode, const QString& label, const QString& name) {
        auto* card = new SettingsCard(label, {}, this);
        card->setControlStretch(1);
        auto* combo = new ElaComboBox(card);
        combo->setAccessibleName(label);
        combo->setObjectName(name);
        combo->setMinimumWidth(170);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        card->addControl(combo);
        addBlock(card);
        m_modeDefaults[mode] = combo;
        connect(combo, &QComboBox::currentIndexChanged, this, [this, mode, combo](int index) {
            if (index == 0) m_defaultModels.remove(mode);
            if (index > 0) m_defaultModels[mode] = {combo->currentData().toString(),
                                                       combo->currentData(Qt::UserRole + 1).toString()};
        });
    };
    add(Mode::Text, "纯文字", "aiDefaultText");
    add(Mode::Ocr, "本地 OCR 后翻译", "aiDefaultOcr");
    add(Mode::Image, "发送原图", "aiDefaultImage");
}

void TranslationSettingsPage::refreshDefaultModels(const AiCatalog& catalog)
{
    for (auto it = m_modeDefaults.cbegin(); it != m_modeDefaults.cend(); ++it) {
        auto* combo = it.value();
        const QSignalBlocker blocker(combo);
        combo->clear();
        combo->addItem("跟随最近选择");
        const auto ref = m_defaultModels.value(it.key());
        int selected = 0;
        for (const auto& p : catalog.providers) {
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
        if (!selected && m_defaultModels.contains(it.key())) {
            selected = combo->count();
            combo->addItem("不可用，请重新选择 · " + ref.model, ref.providerId);
            combo->setItemData(selected, ref.model, Qt::UserRole + 1);
        }
        combo->setCurrentIndex(selected);
    }
}

void TranslationSettingsPage::clearDefaultModels()
{
    m_defaultModels.clear();
    for (auto* combo : m_modeDefaults) combo->setCurrentIndex(0);
}

void TranslationSettingsPage::load(const Settings& s, const AiCatalog& catalog)
{
    m_defaultModels = s.ai.defaults;
    refreshDefaultModels(catalog);
    const int tli = m_aiTargetLangCombo->findText(s.ai_target_lang);
    if (tli >= 0) m_aiTargetLangCombo->setCurrentIndex(tli);
    else m_aiTargetLangCombo->setCurrentText(s.ai_target_lang);
    setToggle(m_aiPreferImage, s.ai_prefer_image);
    setToggle(m_aiConfirmBefore, s.ai_confirm_before_translate);
    setToggle(m_aiStreamThinking, s.ai_stream_thinking);
    m_aiPromptEdit->setPlainText(s.ai_translation_prompt);
    m_textPromptEdit->setPlainText(s.text_translation_prompt);
    emit streamingChanged(s.ai_stream_thinking);
}

void TranslationSettingsPage::collect(Settings& draft) const
{
    draft.ai.defaults = m_defaultModels;
    draft.ai_target_lang = m_aiTargetLangCombo->currentText();
    draft.ai_prefer_image = m_aiPreferImage->getIsToggled();
    draft.ai_confirm_before_translate = m_aiConfirmBefore->getIsToggled();
    draft.ai_stream_thinking = m_aiStreamThinking->getIsToggled();
    draft.ai_translation_prompt = m_aiPromptEdit->toPlainText().trimmed();
    draft.text_translation_prompt = m_textPromptEdit->toPlainText().trimmed();
}
