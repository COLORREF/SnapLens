#pragma once

#include <QJsonObject>
#include <QMap>
#include <QStringList>

enum class TranslationMode { Text, Ocr, Image };

// 实例 ID 区分同一网关的多个账号。预设类型只决定地址初值和协议字段。
struct AiModelRef {
    QString providerId;
    QString model;
    bool operator==(const AiModelRef& other) const {
        return providerId == other.providerId && model == other.model;
    }
};

struct AiProvider {
    QString id;
    QString name;
    QString type;
    QString base;
    QString key;
    QString model;
    QString manualModels;
    bool enabled = true;
    int timeout = 30;
    int idleTimeout = 0;
    QJsonObject profiles;
    QJsonObject metadata;
    QJsonObject choices;
    // 仅用于界面展示。请求、参数、收藏和场景默认值始终使用模型 ID。
    QJsonObject modelAliases;
    QStringList hidden;
    QStringList favorites;

    static AiProvider create(const QString& type);
    AiProvider duplicate() const;
    QString endpoint() const;
    QString recentModel() const;
    void setModelAlias(const QString& modelId, const QString& alias);
    QString modelDisplayName(const QString& modelId) const;
    QString modelToolTip(const QString& modelId) const;
    QStringList models(bool includeHidden = false) const;
    bool canConnect() const;
};

struct AiCatalog {
    QList<AiProvider> providers;
    QString activeId;
    QMap<TranslationMode, AiModelRef> defaults;

    const AiProvider* find(const QString& id) const;
    AiProvider* find(const QString& id);
    AiModelRef selected() const;
    AiModelRef forMode(TranslationMode mode) const;
    bool available(const AiModelRef& ref) const;
    static AiCatalog fromSettings(const QJsonObject& settings);
    QJsonObject toJson() const;
};
