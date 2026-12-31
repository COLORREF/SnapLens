#include <QCoreApplication>
#include <QFuture>
#include <QPromise>
#include <QThread>
#include <QThreadPool>
#include "ocr_engine.h"

#include <tesseract/baseapi.h>
#include <QMutexLocker>

#include "log/log_manager.h"

#include "language_packs.h"
#include <algorithm>

OcrEngine::OcrEngine() = default;
OcrEngine::~OcrEngine() = default;

bool OcrEngine::init(const QString& tessdataDir, const QString& language)
{
    QMutexLocker locker(&m_mutex);

    const QString dir = LanguagePacks::directory(tessdataDir);
    if (m_api && m_currentLanguage == language && m_currentDirectory == dir) return true;
    m_api.reset();
    if (!LanguagePacks::ready(dir, language)) return false;

    auto api = std::make_unique<tesseract::TessBaseAPI>();
    // data_size=0 表示首参是数据目录；通过 Qt 读取资源和 Windows Unicode 路径。
    if (api->Init(dir.toUtf8().constData(), 0, language.toUtf8().constData(),
                  tesseract::OEM_DEFAULT, nullptr, 0, nullptr, nullptr, false,
                  LanguagePacks::readFile) != 0) return false;
    std::vector<std::string> loaded;
    api->GetLoadedLanguagesAsVector(&loaded);
    for (const auto& lang : language.split('+'))
        if (std::find(loaded.begin(), loaded.end(), lang.toStdString()) == loaded.end()) return false;
    m_api = std::move(api);
    m_currentLanguage = language;
    m_currentDirectory = dir;
    return true;
}

void OcrEngine::shutdown()
{
    QMutexLocker locker(&m_mutex);
    m_api.reset();
}

bool OcrEngine::isInitialized() const
{
    QMutexLocker locker(&m_mutex);
    return bool(m_api);
}

QString OcrEngine::extractText(const unsigned char* imageData, int width, int height,
                               int bytesPerPixel, int bytesPerLine)
{
    QMutexLocker locker(&m_mutex);

    if (!m_api || !imageData || width <= 0 || height <= 0) return {};
    if (bytesPerLine <= 0) {
        bytesPerLine = width * bytesPerPixel;
    }

    SNAP_LOG_DEBUG(QStringLiteral("extractText: image=%1x%2 bpp=%3 bpl=%4")
                       .arg(width).arg(height).arg(bytesPerPixel).arg(bytesPerLine));

    m_api->SetImage(imageData, width, height, bytesPerPixel, bytesPerLine);
    if (m_api->Recognize(nullptr) != 0) {
        SNAP_LOG_ERROR("Tesseract 识别失败");
        m_api->Clear();
        return {};
    }
    const std::unique_ptr<char[]> text(m_api->GetUTF8Text());
    m_api->Clear();
    return QString::fromUtf8(text.get());
}

QString OcrEngine::extractTextFile(const QString& imagePath)
{
    const auto rgb = QImage(imagePath).convertToFormat(QImage::Format_RGB888);
    return extractText(rgb.constBits(), rgb.width(), rgb.height(), 3, int(rgb.bytesPerLine()));
}

bool OcrEngine::setVariable(const char* name, const char* value)
{
    QMutexLocker locker(&m_mutex);
    return m_api && m_api->SetVariable(name, value);
}

QString OcrEngine::version()
{
    return QString::fromUtf8(tesseract::TessBaseAPI::Version());
}

QString OcrEngine::findTessdataDir()
{
    return LanguagePacks::directory();
}

OcrResult recognizeImage(const QImage& source, const QString& languages, const QString& directory)
{
    OcrEngine engine;
    if (!engine.init(directory, languages))
        return {{}, QString("无法加载 OCR 语言包 %1，请检查识别设置。").arg(languages)};
    const auto rgb = source.convertToFormat(QImage::Format_RGB888);
    auto text = engine.extractText(rgb.constBits(), rgb.width(), rgb.height(), 3,
                                   int(rgb.bytesPerLine())).trimmed();
    if (text.isEmpty()) return {{}, "图片中未检测到文字"};
    return {text, {}};
}

void recognizeImageAsync(QObject* receiver, const QImage& source, const QString& languages,
                         const QString& directory, std::function<void(const OcrResult&)> callback)
{
    // 每个引擎都要加载整套语言模型。窗口数量不限，只限制同时工作的引擎数量。
    static auto* workers = [] {
        auto* app = QCoreApplication::instance();
        auto* pool = new QThreadPool(app);
        pool->setMaxThreadCount(qBound(1, QThread::idealThreadCount(), 2));
        QObject::connect(app, &QCoreApplication::aboutToQuit, pool, [pool] {
            pool->clear();
            pool->waitForDone();
        });
        return pool;
    }();

    QPromise<OcrResult> promise;
    // 接收页面销毁后 Qt 会取消回调，尚未开始的任务也可跳过。
    const auto delivery = promise.future().then(receiver, std::move(callback));
    workers->start([source, languages, directory, delivery, promise = std::move(promise)]() mutable {
        if (delivery.isCanceled()) return;
        promise.start();
        promise.addResult(recognizeImage(source, languages, directory));
        promise.finish();
    });
}
