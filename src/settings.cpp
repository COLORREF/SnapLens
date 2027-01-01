#include "settings.h"
#include "log/log_manager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

// ---------------------------------------------------------------------------
// 内部常量
// ---------------------------------------------------------------------------
static const char* SETTINGS_FILE = "settings.json";
static const char* BOOTSTRAP_FILE = ".config_location";

// ---------------------------------------------------------------------------
// 路径辅助函数
// ---------------------------------------------------------------------------

static QString programDir()
{
    return QCoreApplication::applicationDirPath();
}

static QString resolveConfigDir()
{
    QString bootstrap = QDir(programDir()).filePath(BOOTSTRAP_FILE);
    QFile f(bootstrap);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QString custom = QString::fromUtf8(f.readAll()).trimmed();
        f.close();
        if (!custom.isEmpty() && QDir(custom).exists()) {
            return custom;
        }
    }
    return programDir();
}

static bool writeBootstrap(const QString& customDir)
{
    const QString bootstrap = QDir(programDir()).filePath(BOOTSTRAP_FILE);
    if (customDir.isEmpty())
        return !QFile::exists(bootstrap) || QFile::remove(bootstrap);
    QSaveFile f(bootstrap);
    const QByteArray bytes = customDir.toUtf8();
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit();
}

static QString defaultSaveDir()
{
    QString pics = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return QDir::cleanPath(
        QDir(pics.isEmpty() ? QDir::homePath() : pics).filePath("SnapLens"));
}

// ---------------------------------------------------------------------------
// validators::oneOf 实现（L15：从头文件移入 .cpp，消除 settings.h 对日志系统
// 的传递包含依赖；日志行为保持不变）
// ---------------------------------------------------------------------------

std::function<QVariant(const QVariant&)> validators::oneOf(QVector<QString> choices)
{
    return [choices](const QVariant& v) -> QVariant {
        QString s = v.toString();
        if (choices.contains(s)) return QVariant(s);
        SNAP_LOG_WARNING(QString("配置值 '%1' 不在有效选项 %2 中，回退为 '%3'")
                             .arg(s, choices.join(','), choices.first()));
        return QVariant(choices.first());
    };
}

// ---------------------------------------------------------------------------
// 成员设置辅助：根据 key 将 QVariant 写入 Settings 对应成员
//
// setMember / getMember 由 SETTING_LIST 宏（settings.h）自动生成，
// 与 SETTING_DEFS 一一对应，新增设置项时读写桥接由编译器同步生成。
// ---------------------------------------------------------------------------

// 宽松类型转换：保持与原先 toInt()/toBool()/toDouble()/toString() 一致的行为
// （QVariant::value<T>() 为严格转换，字符串 "100" 无法转 int，故不用）
template<typename T> T convertSetting(const QVariant& v);
template<> QString convertSetting<QString>(const QVariant& v) { return v.toString(); }
template<> int     convertSetting<int>(const QVariant& v)     { return v.toInt(); }
template<> bool    convertSetting<bool>(const QVariant& v)    { return v.toBool(); }
template<> double  convertSetting<double>(const QVariant& v)  { return v.toDouble(); }
template<> QVariant convertSetting<QVariant>(const QVariant& v) { return v; }

static void setMember(Settings* s, const QString& key, const QVariant& value)
{
#define SETTING_SET(type, name) \
    if (key == QLatin1String(#name)) { s->name = convertSetting<type>(value); return; }
    SETTING_LIST(SETTING_SET)
#undef SETTING_SET
    // 未知 key：静默忽略（与原先行为一致）
}

static QVariant getMember(const Settings* s, const QString& key)
{
#define SETTING_GET(type, name) \
    if (key == QLatin1String(#name)) return s->name;
    SETTING_LIST(SETTING_GET)
#undef SETTING_GET
    return QVariant();
}

// ---------------------------------------------------------------------------
// Settings 实现
// ---------------------------------------------------------------------------

// 旧版会把预置提示词也写入配置。仅升级完整匹配的旧默认值，保留用户的模板。
namespace {
constexpr auto LEGACY_TRANSLATION_PROMPT = R"PROMPT(请将以下文字内容翻译为{target_lang}。

注意事项：
1. 原文来自 OCR 识别，可能存在个别字符识别错误。如果遇到明显不合理的词语或字符，请根据上下文合理推测原文意图，并在翻译时自动修正补全。
2. 如果遇到无法理解的乱码、无意义的符号串、或与上下文完全不相关的长串字母/数字（明显是 OCR 误识别产生的噪音），请在翻译结果末尾单独注明'[注：部分内容疑似 OCR 识别错误，已跳过]'，不要强行翻译无意义内容。
3. 只输出翻译后的文本，保持原文的段落结构和换行，不要添加任何解释、注释或额外信息（上述 OCR 错误注解除外）。
4. 如果原文为空或没有可翻译的内容，请回复'图片中未检测到文字'。)PROMPT";

constexpr auto LEGACY_TEXT_TRANSLATION_PROMPT = R"PROMPT(你是一个{scenario}领域的专业翻译助手。
请将以下文本翻译为{target_lang}，无论原文是什么语言。

要求：
1. 保持原文语义和专业术语的准确性
2. 保持原文的段落结构和格式
3. 只输出翻译结果，不要添加任何解释

原文：
{source_text})PROMPT";
}

Settings::Settings(const QJsonObject& data)
{
    for (const auto& d : SETTING_DEFS) {
        QVariant raw = data.contains(d.key) ? data.value(d.key).toVariant() : d.defaultValue;
        if (d.validator) {
            raw = d.validator(raw);
        }
        setMember(this, d.key, raw);
    }

    ai = AiCatalog::fromSettings(data);
    settings_version = qMax(settings_version, SETTINGS_VERSION);
    if (ai_translation_prompt == LEGACY_TRANSLATION_PROMPT)
        ai_translation_prompt = DEFAULT_TRANSLATION_PROMPT;
    if (text_translation_prompt == LEGACY_TEXT_TRANSLATION_PROMPT)
        text_translation_prompt = DEFAULT_TEXT_TRANSLATION_PROMPT;

    if (data.contains("save_dir") && !data.value("save_dir").isNull()
        && !data.value("save_dir").toString().isEmpty()) {
        save_dir = QDir::cleanPath(data.value("save_dir").toString());
    } else {
        save_dir = QDir::cleanPath(defaultSaveDir());
    }
}

QJsonObject Settings::toDict() const
{
    QJsonObject result;
    for (const auto& d : SETTING_DEFS) {
        result[d.key] = QJsonValue::fromVariant(getMember(this, d.key));
    }
    result["ai_catalog"] = ai.toJson();
    result["save_dir"] = save_dir;
    return result;
}

SettingsChanges Settings::changesSince(const Settings& previous) const
{
    SettingsChanges changed;
    changed.hotkey = hotkey != previous.hotkey;
    changed.capture = changed.hotkey || hide_main_on_capture != previous.hide_main_on_capture
        || capture_output != previous.capture_output || ocr_capture_output != previous.ocr_capture_output
        || translation_capture_output != previous.translation_capture_output;
    changed.startup = app_mode != previous.app_mode;
    changed.logging = log_debug_enabled != previous.log_debug_enabled || log_info_enabled != previous.log_info_enabled
        || log_warning_enabled != previous.log_warning_enabled || log_error_enabled != previous.log_error_enabled;
    changed.ocr = ai_ocr_langs != previous.ai_ocr_langs || ocr_tessdata_dir != previous.ocr_tessdata_dir;
    changed.translation = ai_target_lang != previous.ai_target_lang || ai_prefer_image != previous.ai_prefer_image
        || ai_confirm_before_translate != previous.ai_confirm_before_translate || ai_stream_thinking != previous.ai_stream_thinking
        || ai_translation_prompt != previous.ai_translation_prompt || text_translation_prompt != previous.text_translation_prompt
        || ai.toJson() != previous.ai.toJson();
    return changed;
}

void Settings::updateFromDict(const QJsonObject& data)
{
    for (const auto& d : SETTING_DEFS) {
        if (data.contains(d.key)) {
            QVariant raw = data.value(d.key).toVariant();
            if (d.validator) {
                raw = d.validator(raw);
            }
            setMember(this, d.key, raw);
        }
    }
    if (data.contains("ai_catalog")) ai = AiCatalog::fromSettings(data);
    if (data.contains("save_dir")) {
        QJsonValue sv = data.value("save_dir");
        if (sv.isNull() || sv.toString().isEmpty()) {
            save_dir = QDir::cleanPath(defaultSaveDir());
        } else {
            save_dir = QDir::cleanPath(sv.toString());
        }
    }
}

bool Settings::save() const
{
    if (!m_persistenceEnabled) return true;
    const QString targetDir = config_dir.isEmpty() ? programDir() : config_dir;
    const QString path = QDir(targetDir).filePath(SETTINGS_FILE);
    if (!QDir().mkpath(targetDir)) return false;
    QSaveFile f(path);
    const QByteArray bytes = QJsonDocument(toDict()).toJson(QJsonDocument::Indented);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        SNAP_LOG_ERROR(QString("保存设置失败 (%1): %2").arg(path, f.errorString()));
        return false;
    }
    // Clearing a custom directory must also clear the old bootstrap pointer.
    if (!writeBootstrap(config_dir)) {
        SNAP_LOG_ERROR("更新配置目录指向失败");
        return false;
    }
    return true;
}

QJsonObject Settings::defaultsDict()
{
    QJsonObject result;
    for (const auto& d : SETTING_DEFS) {
        result[d.key] = QJsonValue::fromVariant(d.defaultValue);
    }
    return result;
}

bool Settings::configFileExists()
{
    return QFileInfo::exists(
        QDir(resolveConfigDir()).filePath(SETTINGS_FILE));
}

Settings Settings::load()
{
    QString path = QDir(resolveConfigDir()).filePath(SETTINGS_FILE);

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        // FileNotFound is expected on first run, other errors deserve a warning
        if (f.exists() || f.error() != QFileDevice::NoError) {
            SNAP_LOG_WARNING(QString("读取设置文件失败 (%1): %2").arg(path, f.errorString()));
        }
        return Settings(defaultsDict());
    }

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseError);
    f.close();

    if (parseError.error != QJsonParseError::NoError || doc.isNull()) {
        SNAP_LOG_WARNING(QString("设置文件 JSON 解析失败 (%1): %2")
                             .arg(path, parseError.errorString()));
        return Settings(defaultsDict());
    }

    if (!doc.isObject()) {
        SNAP_LOG_WARNING(QString("设置文件格式错误 (%1): 不是 JSON 对象").arg(path));
        return Settings(defaultsDict());
    }

    return Settings(doc.object());
}
