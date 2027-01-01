#pragma once

#include "settings_page.h"
#include "translate/ai_catalog.h"
#include <memory>

class ApiClient;
class NotifyManager;
class QListWidget;
class QTreeWidget;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;

// 供应商、连接和参数在本页编辑。宿主负责翻译场景默认值、持久化和保存后的通知。
class AiProviderPage final : public SnapUi::SettingsPage
{
    Q_OBJECT
public:
    AiProviderPage(const AiCatalog& live, NotifyManager* notify, QWidget* parent = nullptr);
    ~AiProviderPage() override;

    void loadCatalog(const AiCatalog& catalog, bool reset = false);
    void syncTranslationChoices();
    void setStreaming(bool streaming);
    const AiCatalog& collect();
    bool validateCatalog();
    void markSaved();

private:
    const AiCatalog& m_live;
    NotifyManager* m_notifyManager;
    bool m_streaming = false;

    AiCatalog m_aiDraft;
    QMap<QString, QMap<QString, AiProvider>> m_presetDrafts;
    int m_editing = -1;
    bool m_activeEdited = false;
    QListWidget* m_providerList = nullptr;
    QLineEdit* m_providerName = nullptr;
    ElaToggleSwitch* m_providerEnabled = nullptr;
    QPushButton* m_useProvider = nullptr;
    QPushButton* m_testConnection = nullptr;
    QList<QWidget*> m_providerControls;
    QTreeWidget* m_modelList = nullptr;
    QLineEdit* m_modelFilter = nullptr;
    void buildProviderManager(SnapUi::SettingsPage* page);
    void buildModelManager(SnapUi::SettingsPage* page);
    void showProvider(int index);
    void captureProvider();
    void refreshProviderList();
    void refreshModelList();
    void refreshModelCombo();
    void fetchModels(bool testOnly);
    void invalidateModelFetch();
    void mergeTranslationChoices();
    void refreshAiPage();
    void onProviderChanged(int index);
    AiProvider providerForDisplay() const;
    QComboBox* m_aiProviderCombo = nullptr;
    QLineEdit* m_aiApiKeyEdit = nullptr;
    QLineEdit* m_aiApiBaseEdit = nullptr;
    QLineEdit* m_aiCustomModelsEdit = nullptr;
    QComboBox* m_aiModelCombo = nullptr;
    QPushButton* m_fetchModelsBtn = nullptr;
    SnapUi::TextLabel* m_aiErrorLabel = nullptr;
    QWidget* m_aiErrorRow = nullptr;
    SnapUi::TextLabel* m_aiParamHint = nullptr;   // 服务商能力/来源文档提示条
    QSpinBox* m_aiResponseIdleTimeout = nullptr;
    QSpinBox* m_aiTimeout = nullptr;
    QSlider* m_aiTemperature = nullptr;
    QSpinBox* m_aiMaxTokens = nullptr;
    QSlider* m_aiTopP = nullptr;
    QSlider* m_aiFrequencyPenalty = nullptr;
    QSlider* m_aiPresencePenalty = nullptr;
    QLineEdit* m_aiSeedEdit = nullptr;
    QComboBox* m_aiDoSampleCombo = nullptr;
    QComboBox* m_aiThinkingFormat = nullptr;
    QComboBox* m_aiOutputField = nullptr;
    QPlainTextEdit* m_aiExtraBody = nullptr;
    QPlainTextEdit* m_aiRequestPreview = nullptr;
    QPlainTextEdit* m_aiMetadataPreview = nullptr;
    QMap<QString, QCheckBox*> m_aiParameterChecks;
    QJsonObject m_aiProfiles;
    QJsonObject m_initialProfile;
    QJsonObject m_aiMetadata;
    QString m_aiProfileKey;
    bool m_loadingAiProfile = false;
    QJsonObject captureAiProfile() const;
    void applyAiProfile(const QJsonObject& profile);
    void switchAiProfile();
    QJsonObject buildAiPreview(const QJsonObject& profile, QString& error) const;
    void previewAiRequest();
    QPlainTextEdit* m_aiStopEdit = nullptr;
    ElaToggleSwitch* m_aiStreamUsage = nullptr;

    // 模型获取专用客户端；随视图析构自动取消请求。
    std::unique_ptr<ApiClient> m_aiClient;
    // 代次：每次发起获取 / 恢复默认时递增，回调据此丢弃过期结果。
    int m_fetchGen = 0;
};
