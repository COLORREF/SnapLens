#pragma once

#include "ai_request_options.h"
#include <QWidget>

class QLineEdit;
class QComboBox;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class Settings;

// 各翻译入口共享同一接口的最近模型以及每个模型的思考偏好。
class AiModelSelector : public QWidget {
    Q_OBJECT
public:
    explicit AiModelSelector(Settings* settings, QWidget* parent = nullptr);
    void refresh();
    void setMode(TranslationMode mode, bool reset = false);
    AiModelRef currentRef() const;
    AiRequestOptions snapshot();

signals:
    void modelChanged(const AiModelRef& ref);
    void settingsRequested();

protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;

private:
    void openPopup();
    void showModels();
    void filterModels();
    void populateModels(const AiModelRef& ref);
    void updateButton();
    void refreshChoices();
    bool rememberChoice(const QString& field = {}, const QString& value = {});
    void saveEdit(QComboBox* combo);
    Settings* m_settings;
    QPushButton* m_button;
    QWidget* m_popup;
    QStackedWidget* m_pages;
    QTreeWidget* m_models;
    QLineEdit* m_search;
    QComboBox* m_provider;
    QComboBox* m_model;
    QComboBox* m_thinking;
    QComboBox* m_effort;
    TranslationMode m_mode = TranslationMode::Text;
    AiModelRef m_temporary;
    AiModelRef m_defaultAtSelection;
    AiModelRef m_savedRef;
    QJsonObject m_savedChoices;
    bool m_refreshing = false;
};
