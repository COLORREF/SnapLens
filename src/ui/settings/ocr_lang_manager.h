#pragma once
#include <QWidget>
#include <QMap>
#include <QSet>
class QCheckBox;
class QNetworkAccessManager;
class QNetworkReply;
class NotifyManager;

class OcrLangManager : public QWidget {
    Q_OBJECT
public:
    /// customTessdataDir：用户自定义的语言包目录（非空优先使用），为空时自动检测。
    explicit OcrLangManager(const QString& currentLangs, const QString& customTessdataDir,
                            NotifyManager* notifyManager,
                            QWidget* settingsViewParent = nullptr, QWidget* parent = nullptr);

    QString getSelectedLangs() const;
    void reload(const QString& languages, const QString& directory);

private:
    void rebuildUi();
    void startDownload(const QString& code, const QString& name, const QString& url);
    void deleteLang(const QString& code, const QString& name);

    QString        m_tessdataDir;
    QSet<QString>  m_selected;
    QSet<QString>  m_installed;
    NotifyManager* m_notifyManager = nullptr;
    QWidget*       m_settingsViewParent = nullptr;
    QMap<QString, QCheckBox*> m_checks;

    // Download tracking — key → (reply, name)
    QMap<QString, QPair<QNetworkReply*, QString>> m_downloads;
    QNetworkAccessManager* m_nam = nullptr;
};
