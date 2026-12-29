#pragma once

#include "ai_request_options.h"
#include <QWidget>

class QComboBox;
class Settings;

// 各翻译入口共享同一接口的最近模型以及每个模型的思考偏好。
class AiModelSelector : public QWidget {
    Q_OBJECT
public:
    explicit AiModelSelector(Settings* settings, QWidget* parent = nullptr);
    void refresh();
    AiRequestOptions snapshot();

signals:
    void modelChanged(const QString& model);

protected:
    void showEvent(QShowEvent* event) override;
    bool event(QEvent* event) override;

private:
    void refreshChoices();
    void rememberChoice(const QString& field = {}, const QString& value = {});
    void saveEdit(QComboBox* combo);
    Settings* m_settings;
    QComboBox* m_model;
    QComboBox* m_thinking;
    QComboBox* m_effort;
    QString m_savedChoices;
    bool m_refreshing = false;
};
