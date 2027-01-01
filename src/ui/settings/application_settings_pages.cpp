#include "application_settings_pages.h"
#include "ocr_lang_manager.h"
#include "ocr/language_packs.h"
#include "settings.h"
#include "ui/snapkit.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QSignalBlocker>

using namespace SnapUi;

GeneralSettingsPage::GeneralSettingsPage(const Settings& s)
    : SettingsPage("常规", "外观主题、启动方式、关闭行为、通知与日志级别。")
{
    addSection("外观");
    auto* themeCard = new SettingsCard("主题", "默认跟随系统的深浅色设置", this);
    m_themeCombo = new ElaComboBox(themeCard);
    m_themeCombo->addItem("跟随系统", QStringLiteral("system"));
    m_themeCombo->addItem("浅色",     QStringLiteral("light"));
    m_themeCombo->addItem("深色",     QStringLiteral("dark"));
    const int themeIdx = m_themeCombo->findData(s.theme_mode);
    if (themeIdx >= 0) m_themeCombo->setCurrentIndex(themeIdx);
    m_themeCombo->setMinimumWidth(190);
    themeCard->addControl(m_themeCombo);
    addBlock(themeCard);
    // 主题即时生效（便于边看边调），实际取值随「保存设置」落盘。
    connect(m_themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                applyThemeMode(themeModeFromString(
                    m_themeCombo->currentData().toString()));
            });

    addSection("启动与关闭");
    addBlock(comboRowData("启动方式",
                            "选择启动时打开工具箱或在后台运行",
                            {{"打开工具箱首页", QStringLiteral("translate")},
                             {"后台运行（系统托盘）", QStringLiteral("screenshot")}},
                            s.app_mode == "translate" ? 0 : 1,
                            &m_appModeCombo, this));
    m_appModeCombo->setObjectName("startupMode");
    connect(m_appModeCombo, &QComboBox::currentIndexChanged, this, [this] { m_appModeEdited = true; });

    auto* closeCard = new SettingsCard("关闭主窗口时",
                                       "选择「每次询问」会在关闭时确认", this);
    m_closeToTrayCombo = new ElaComboBox(closeCard);
    m_closeToTrayCombo->setObjectName("closeToTray");
    m_closeToTrayCombo->addItems({"每次询问", "后台运行（最小化到托盘）", "退出程序"});
    connect(m_closeToTrayCombo, &QComboBox::currentIndexChanged, this, [this] { m_closeToTrayEdited = true; });
    m_closeToTrayCombo->setMinimumWidth(190);
    closeCard->addControl(m_closeToTrayCombo);
    addBlock(closeCard);

    // 每个通知或日志开关只登记一次，回填和保存共用相同的字段。
    const auto addToggle = [this, &s](const QString& title, const QString& description, bool Settings::* field) {
        ElaToggleSwitch* control;
        addBlock(toggleRow(title, description, s.*field, &control, this));
        m_toggles.append(Toggle{field, control});
    };
    addSection("通知", "关闭后不再弹出系统通知（日志不受影响）");
    addToggle("复制到剪贴板", {}, &Settings::notify_copy);
    addToggle("截图保存成功", {}, &Settings::notify_save_success);
    addToggle("截图保存失败", {}, &Settings::notify_save_fail);
    addToggle("屏幕抓取失败", {}, &Settings::notify_capture_fail);
    addToggle("快捷键注册失败", {}, &Settings::notify_hotkey_fail);
    addToggle("AI 翻译成功", {}, &Settings::notify_translate_success);
    addToggle("AI 翻译失败", {}, &Settings::notify_translate_fail);
    addToggle("OCR 识别失败", {}, &Settings::notify_ocr_fail);
    addToggle("语言包下载结果", {}, &Settings::notify_lang_download);

    addSection("日志级别", "勾选即启用，保存后立即生效");
    addToggle("DEBUG 调试信息", "包含每次操作细节，日志量最大", &Settings::log_debug_enabled);
    addToggle("INFO 一般信息", "关键流程与结果", &Settings::log_info_enabled);
    addToggle("WARNING 警告", "可恢复的异常情况", &Settings::log_warning_enabled);
    addToggle("ERROR 错误", "失败与异常，建议始终开启", &Settings::log_error_enabled);

    // 标题栏也可以切换主题，回填下拉框时避免再触发一次主题切换。
    connect(ThemeNotifier::instance(), &ThemeNotifier::themeModeChanged, this, [this](ThemeMode mode) {
        const QSignalBlocker block(m_themeCombo);
        m_themeCombo->setCurrentIndex(m_themeCombo->findData(themeModeToString(mode)));
    });
    syncWindowPreferences(s);
}

void GeneralSettingsPage::load(const Settings& s, bool reset)
{
    markSaved(s);
    // 恢复本页默认也是用户明确修改，后续同步不能覆盖这两个值。
    m_appModeEdited = m_closeToTrayEdited = reset;
    for (const auto& toggle : m_toggles) setToggle(toggle.control, s.*toggle.field);
    m_themeCombo->setCurrentIndex(m_themeCombo->findData(s.theme_mode));
}

void GeneralSettingsPage::markSaved(const Settings& s)
{
    m_appModeEdited = m_closeToTrayEdited = false;
    syncWindowPreferences(s);
}

// 托盘和关闭对话框也能即时保存这两项。只同步用户还未在设置页修改的值。
void GeneralSettingsPage::syncWindowPreferences(const Settings& s)
{
    if (!m_appModeEdited) {
        const QSignalBlocker block(m_appModeCombo);
        m_appModeCombo->setCurrentIndex(m_appModeCombo->findData(s.app_mode));
    }
    if (!m_closeToTrayEdited) {
        const QSignalBlocker block(m_closeToTrayCombo);
        const auto& value = s.close_to_tray;
        m_closeToTrayCombo->setCurrentIndex(value.isNull() ? 0 : value.toBool() ? 1 : 2);
    }
}

void GeneralSettingsPage::collect(Settings& draft) const
{
    draft.theme_mode = m_themeCombo->currentData().toString();
    if (m_appModeEdited) draft.app_mode = m_appModeCombo->currentData().toString();
    if (m_closeToTrayEdited) {
        const int index = m_closeToTrayCombo->currentIndex();
        draft.close_to_tray = index == 0 ? QVariant() : QVariant(index == 1);
    }
    for (const auto& toggle : m_toggles) draft.*toggle.field = toggle.control->getIsToggled();
}

StorageSettingsPage::StorageSettingsPage(const Settings& s)
    : SettingsPage("存储", "截图文件与配置文件的落盘位置、格式。")
{
    addSection("截图文件");
    auto* dirCard = pathRow("图片保存位置", "确认时自动保存和手动保存截图共用此目录",
                            s.save_dir, {}, {"浏览…"}, this);
    addBlock(dirCard);
    m_dirEdit = pathRowEdit(dirCard);
    const auto connectBrowse = [this](SettingsCard* card, QLineEdit* edit, const QString& title) {
        connect(pathRowButton(card, 0), &QPushButton::clicked, this, [this, edit, title] {
            const auto dir = QFileDialog::getExistingDirectory(this, title, edit->text());
            if (!dir.isEmpty()) edit->setText(dir);
        });
    };
    connectBrowse(dirCard, m_dirEdit, "选择图片保存目录");

    addBlock(comboRow("图片保存格式", "PNG 无损体积大，JPG 有损体积小，BMP 无压缩",
                            {"png", "jpg", "bmp"},
                            qMax(0, QStringList{"png", "jpg", "bmp"}
                                        .indexOf(s.save_format.toLower())),
                            &m_formatCombo, this));

    addSection("配置文件");
    auto* configCard = pathRow("配置保存位置",
                               "留空表示与程序同目录",
                               s.config_dir, "（程序所在目录）",
                               {"浏览…", "默认"}, this);
    addBlock(configCard);
    m_configEdit = pathRowEdit(configCard);
    connectBrowse(configCard, m_configEdit, "选择配置保存目录");
    auto* defaultBtn = pathRowButton(configCard, 1);
    defaultBtn->setToolTip("恢复为程序所在目录");
    connect(defaultBtn, &QPushButton::clicked, m_configEdit, &QLineEdit::clear);
}

void StorageSettingsPage::load(const Settings& s)
{
    m_dirEdit->setText(s.save_dir);
    const int fmtIdx = m_formatCombo->findText(s.save_format.toLower());
    if (fmtIdx >= 0) m_formatCombo->setCurrentIndex(fmtIdx);
    m_configEdit->setText(s.config_dir);
}

void StorageSettingsPage::collect(Settings& draft) const
{
    draft.save_dir = m_dirEdit->text().trimmed();
    draft.save_format = m_formatCombo->currentText();
    draft.config_dir = m_configEdit->text().trimmed();
}

QString StorageSettingsPage::validationError() const
{
    if (m_dirEdit->text().trimmed().isEmpty()) return "保存目录不能为空。";
    return {};
}

OcrSettingsPage::OcrSettingsPage(const Settings& s, NotifyManager* notify)
    : SettingsPage("OCR 识别", "Tesseract 语言包管理与数据目录。")
{
    addSection("语言包");
    auto* panel = new PanelCard("已安装与可下载的语言",
                                "勾选的语言会参与识别，语言越多速度越慢。", this);
    m_ocrLangList = new OcrLangManager(s.ai_ocr_langs,
                                       s.ocr_tessdata_dir,
                                       notify, this, panel);
    panel->setContent(m_ocrLangList);
    addBlock(panel, Dim::SectionGap - Dim::RowGap);

    addSection("数据目录");
    auto* tessdataCard = pathRow("语言包目录", "留空使用内置语言包和程序目录下的 tessdata。指定其他目录后只加载其中的语言包。",
                                 s.ocr_tessdata_dir, "程序所在目录下的 tessdata",
                                 {"浏览…"}, this);
    addBlock(tessdataCard);
    m_ocrTessdataEdit = pathRowEdit(tessdataCard);
    connect(pathRowButton(tessdataCard, 0), &QPushButton::clicked, this, [this] {
        const auto current = LanguagePacks::directory(m_ocrTessdataEdit->text());
        const auto selected = QFileDialog::getExistingDirectory(this, "选择语言包目录",
            QDir(current).exists() ? current : QCoreApplication::applicationDirPath());
        if (selected.isEmpty()) return;
        // 选择默认位置时保持配置留空，移动程序后仍能跟随 EXE。
        m_ocrTessdataEdit->setText(QDir(selected) == QDir(LanguagePacks::directory()) ? QString() : selected);
        m_ocrLangList->reload(m_ocrLangList->getSelectedLangs(), m_ocrTessdataEdit->text());
    });

    connect(m_ocrTessdataEdit, &QLineEdit::editingFinished, this, [this] {
        m_ocrLangList->reload(m_ocrLangList->getSelectedLangs(), m_ocrTessdataEdit->text());
    });
}

void OcrSettingsPage::load(const Settings& s)
{
    m_ocrLangList->reload(s.ai_ocr_langs, s.ocr_tessdata_dir);
    m_ocrTessdataEdit->setText(s.ocr_tessdata_dir);
}

void OcrSettingsPage::collect(Settings& draft) const
{
    draft.ai_ocr_langs = m_ocrLangList->getSelectedLangs();
    draft.ocr_tessdata_dir = m_ocrTessdataEdit->text().trimmed();
}
