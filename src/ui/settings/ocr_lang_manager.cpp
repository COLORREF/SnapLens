#include "ocr_lang_manager.h"
#include "ui/snapkit.h"
#include "ocr/language_packs.h"
#include "notify/notify_manager.h"
#include <QDir>
#include <QGridLayout>
#include <QScreen>
#include <QSaveFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QVBoxLayout>

using namespace SnapUi;

static const QString languageRepo = QStringLiteral("tesseract-ocr/tessdata_fast");

/// 卡片内部的小分组标题（比页面分区标题低一级）。
static SnapUi::TextLabel* makeGroupLabel(const QString& text, QWidget* parent)
{
    auto* label = new SnapUi::TextLabel(text, parent);
    label->setTextPixelSize(13);
    QFont font = label->font();
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    return label;
}

static QMap<QString, QString> knownLangs() {
    return {
        {"chi_sim","中文简体"},{"chi_tra","中文繁体"},{"eng","英文"},{"jpn","日语"},
        {"kor","韩语"},{"fra","法语"},{"deu","德语"},{"spa","西班牙语"},{"rus","俄语"},
        {"ara","阿拉伯语"},{"tha","泰语"},{"vie","越南语"},{"por","葡萄牙语"},
        {"ita","意大利语"},{"nld","荷兰语"},{"pol","波兰语"},{"tur","土耳其语"},
        {"hin","印地语"},{"ind","印尼语"},{"msa","马来语"},{"nor","挪威语"},
        {"swe","瑞典语"},{"dan","丹麦语"},{"fin","芬兰语"},{"hun","匈牙利语"},
        {"ces","捷克语"},{"ron","罗马尼亚语"},{"ukr","乌克兰语"},{"heb","希伯来语"},
        {"ell","希腊语"},
    };
}

static void clearLayoutRecursively(QLayout* layout)
{
    while (auto* item = layout->takeAt(0)) {
        if (auto* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        } else if (item->layout()) {
            clearLayoutRecursively(item->layout());
        }
        delete item; // 子布局本身就是 item。
    }
}

OcrLangManager::OcrLangManager(const QString& currentLangs, const QString& customTessdataDir,
                               NotifyManager* notifyManager,
                               QWidget* settingsViewParent, QWidget* parent)
    : QWidget(parent)
    , m_notifyManager(notifyManager)
    , m_settingsViewParent(settingsViewParent)
    , m_nam(new QNetworkAccessManager(this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    reload(currentLangs, customTessdataDir);
}

void OcrLangManager::reload(const QString& languages, const QString& directory)
{
    // A directory change must not redirect an in-flight download to another path.
    for (const auto& download : std::as_const(m_downloads)) {
        disconnect(download.first, nullptr, this, nullptr);
        download.first->abort();
        download.first->deleteLater();
    }
    m_downloads.clear();
    m_tessdataDir = LanguagePacks::directory(directory);
    m_selected.clear();
    for (const auto& language : languages.split('+', Qt::SkipEmptyParts)) m_selected.insert(language);
    m_installed = LanguagePacks::installed(m_tessdataDir);
    rebuildUi();
}

void OcrLangManager::rebuildUi() {
    auto* lay = qobject_cast<QVBoxLayout*>(layout());
    clearLayoutRecursively(lay);
    m_checks.clear();

    lay->addWidget(caption("扩展语言包目录：" + QDir::toNativeSeparators(m_tessdataDir), this));

    auto allKnown = knownLangs();
    QMap<QString, QString> installedKnown, available;
    QSet<QString> downloadingCodes;
    for (auto it = m_downloads.begin(); it != m_downloads.end(); ++it)
        downloadingCodes.insert(it.key());

    for (auto it = allKnown.begin(); it != allKnown.end(); ++it) {
        if (m_installed.contains(it.key()) || downloadingCodes.contains(it.key()))
            installedKnown[it.key()] = it.value();
        else
            available[it.key()] = it.value();
    }
    QSet<QString> unknownInstalled = m_installed - QSet<QString>(allKnown.keyBegin(), allKnown.keyEnd());

    if (!installedKnown.isEmpty() || !unknownInstalled.isEmpty() || !m_downloads.isEmpty()) {
        lay->addSpacing(6);
        lay->addWidget(makeGroupLabel("已安装", this));
        QStringList sorted = installedKnown.keys();
        sorted.sort();
        for (const auto& code : sorted) {
            auto* row = new QHBoxLayout();
            bool isDownloading = downloadingCodes.contains(code);

            auto* cb = new ElaCheckBox(installedKnown[code] + " (" + code + ")");
            cb->setChecked(m_selected.contains(code));
            connect(cb, &QCheckBox::toggled, this, [this, code](bool checked) {
                if (checked) m_selected.insert(code); else m_selected.remove(code);
            });
            cb->setEnabled(!isDownloading);
            row->addWidget(cb);
            m_checks[code] = cb;

            if (isDownloading) {
                auto* bar = new ElaProgressBar();
                bar->setRange(0, 100);
                bar->setValue(0);
                bar->setFixedWidth(120);
                bar->setFixedHeight(16);
                bar->setFormat("%p%");
                row->addWidget(bar);
                auto* reply = m_downloads[code].first;
                connect(reply, &QNetworkReply::downloadProgress, bar,
                        [bar](qint64 received, qint64 total) {
                    if (total > 0) {
                        bar->setRange(0, static_cast<int>(total));
                        bar->setValue(static_cast<int>(received));
                    }
                });
            } else if (LanguagePacks::path(m_tessdataDir, code).startsWith(":/")) {
                row->addWidget(caption("内置", this));
            } else {
                auto* delBtn = subtleButton("删除", this);
                delBtn->setFixedWidth(56);
                connect(delBtn, &QPushButton::clicked, this, [this, code, name = installedKnown[code]]() {
                    deleteLang(code, name);
                });
                row->addWidget(delBtn);
            }
            row->addStretch();
            lay->addLayout(row);
        }
        for (const auto& code : unknownInstalled) {
            auto* row = new QHBoxLayout();
            auto* cb = new ElaCheckBox(code + "（未知语言）");
            cb->setChecked(m_selected.contains(code));
            connect(cb, &QCheckBox::toggled, this, [this, code](bool checked) {
                if (checked) m_selected.insert(code); else m_selected.remove(code);
            });
            row->addWidget(cb);
            m_checks[code] = cb;

            auto* delBtn = subtleButton("删除", this);
            delBtn->setFixedWidth(56);
            connect(delBtn, &QPushButton::clicked, this, [this, code]() {
                deleteLang(code, code);
            });
            row->addWidget(delBtn);
            row->addStretch();
            lay->addLayout(row);
        }
    }

    if (!available.isEmpty()) {
        lay->addSpacing(8);
        lay->addWidget(makeGroupLabel("可下载：", this));
        QStringList availKeys = available.keys();
        availKeys.sort();
        for (const auto& code : availKeys) {
            auto* row = new QHBoxLayout();
            row->addWidget(cardTitle(QStringLiteral("%1 (%2)").arg(available[code], code),
                                     this));
            row->addStretch();
            auto* dlBtn = subtleButton("下载", this);
            dlBtn->setFixedWidth(56);
            dlBtn->setAccessibleName(QString("下载%1语言包").arg(available[code]));
            const QString url = QString("https://cdn.jsdelivr.net/gh/%1@main/%2.traineddata").arg(languageRepo, code);
            connect(dlBtn, &QPushButton::clicked, this, [this, code, name = available[code], url]() {
                startDownload(code, name, url);
            });
            row->addWidget(dlBtn);
            lay->addLayout(row);
        }
    }

    lay->addStretch();
}

static QWidget* downloadDetails(const QString& url, const QString& path, QWidget* parent)
{
    auto* details = new QWidget(parent);
    auto* grid = new QGridLayout(details);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    grid->setColumnStretch(1, 1);

    const QString repoUrl = "https://github.com/" + languageRepo;
    auto* repo = new SnapUi::TextLabel(details);
    repo->setTextPixelSize(13);
    repo->setWordWrap(false);
    repo->setTextFormat(Qt::RichText);
    repo->setTextInteractionFlags(Qt::TextBrowserInteraction | Qt::TextSelectableByKeyboard);
    repo->setOpenExternalLinks(true);
    repo->setText(QStringLiteral(R"(<a href="%1">%1</a>)").arg(repoUrl));
    grid->addWidget(makeGroupLabel("GitHub 仓库", details), 0, 0);
    grid->addWidget(repo, 0, 1);

    // 地址和路径各自保持一行。常规长度完整展示，超长内容随光标横向滚动。
    const int maxWidth = qMin(620, details->screen()->availableGeometry().width() - 180);
    auto addField = [&](int row, const QString& label, const QString& value) {
        auto* field = new ElaLineEdit(details);
        field->setAccessibleName(label);
        field->setReadOnly(true);
        field->setIsClearButtonEnable(false);
        auto font = field->font();
        font.setPixelSize(13);
        font.setLetterSpacing(QFont::AbsoluteSpacing, 0);
        field->setFont(font);
        field->setTextMargins(0, 0, 8, 0);
        field->setText(value);
        field->setCursorPosition(0);
        const int width = field->fontMetrics().horizontalAdvance(value) + 32;
        field->setMinimumWidth(qMin(maxWidth, width));
        if (width > maxWidth) field->setToolTip("拖选文字后可复制，按 Home 或 End 查看开头或结尾");
        grid->addWidget(makeGroupLabel(label, details), row, 0);
        grid->addWidget(field, row, 1);
    };
    addField(1, "下载地址", url);
    addField(2, "保存位置", QDir::toNativeSeparators(path));
    return details;
}

void OcrLangManager::startDownload(const QString& code, const QString& name, const QString& url)
{
    const auto path = QDir(m_tessdataDir).filePath(code + ".traineddata");
    if (m_notifyManager && !m_notifyManager->confirm(
            QString("下载「%1」语言包（%2）？").arg(name, code),
            "此语言包由第三方 CDN jsDelivr 提供，非 Tesseract 官方直接分发。",
            m_settingsViewParent, "下载", downloadDetails(url, path, this)))
        return;

    if (!QDir().mkpath(m_tessdataDir)) {
        if (m_notifyManager)
            m_notifyManager->warn("无法创建语言包目录",
                "请检查写入权限，或在 OCR 设置中选择其他目录。\n" + QDir::toNativeSeparators(m_tessdataDir),
                m_settingsViewParent);
        return;
    }
    QUrl qurl(url);
    QNetworkRequest req(qurl);
    req.setTransferTimeout(30000);

    auto* reply = m_nam->get(req);
    m_downloads[code] = {reply, name};

    rebuildUi();
    connect(reply, &QNetworkReply::finished, this, [this, code, name, reply, path]() {
        m_downloads.remove(code);
        QString error;
        if (reply->error() != QNetworkReply::NoError) {
            error = reply->errorString();
        } else {
            const QByteArray data = reply->readAll();
            QSaveFile file(path);
            if (data.isEmpty() || data.startsWith('<')) error = "服务器未返回语言包";
            else if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
                error = file.errorString();
        }
        if (error.isEmpty()) {
            m_installed.insert(code);
            m_selected.insert(code);
        }
        rebuildUi();
        if (m_notifyManager) {
            if (error.isEmpty()) m_notifyManager->notify("lang_download_success", "语言包下载",
                QString("「%1」下载完成，已自动启用。").arg(name));
            else m_notifyManager->notify("lang_download_fail", "下载失败", name + "：" + error);
        }
        reply->deleteLater();
    });
}

void OcrLangManager::deleteLang(const QString& code, const QString& name)
{
    if (!m_notifyManager || !m_notifyManager->confirm("确认删除",
            QString("确定要删除语言包「%1」(%2) 吗？\n\n"
                    "文件将被永久删除：\n%3/%2.traineddata")
                .arg(name).arg(code).arg(m_tessdataDir),
            m_settingsViewParent))
        return;

    QString filePath = QDir(m_tessdataDir).filePath(code + ".traineddata");
    if (QFile::remove(filePath)) {
        m_installed = LanguagePacks::installed(m_tessdataDir);
        m_selected.remove(code);
        rebuildUi();
        if (m_notifyManager)
            m_notifyManager->info("已删除", QString("语言包「%1」已删除。").arg(name),
                                  m_settingsViewParent);
    } else {
        if (m_notifyManager)
            m_notifyManager->warn("删除失败", QString("无法删除文件：%1").arg(filePath),
                                  m_settingsViewParent);
    }
}

QString OcrLangManager::getSelectedLangs() const {
    // 默认配置可能包含尚未安装的语言；这些语言没有复选框，不能隐式保存为启用。
    // 重新扫描也避免将已被外部删除的语言包保存到下一次 OCR 任务。
    QStringList languages = (m_selected & LanguagePacks::installed(m_tessdataDir)).values();
    languages.sort();
    return languages.join('+');
}
