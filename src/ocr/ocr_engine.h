#ifndef SNAPLENS_OCR_OCR_ENGINE_H
#define SNAPLENS_OCR_OCR_ENGINE_H

#include <QString>
#include <functional>
#include <memory>
#include <QImage>
#include <QMutex>
namespace tesseract { class TessBaseAPI; }

/** @brief 拥有一个 Tesseract 实例；每个识别任务独立创建，成员操作由互斥锁保护。 */
class OcrEngine {
public:
    OcrEngine();
    ~OcrEngine();
    
    /** @brief 加载语言模型；目录和语言均相同时复用已初始化的引擎。
     * @param tessdataDir 包含 .traineddata 的目录。
     * @param language 以 + 分隔的语言代码，如 chi_sim+eng。
     * @return 模型是否成功加载。
     */
    bool init(const QString& tessdataDir, const QString& language);
    
    void shutdown();
    bool isInitialized() const;
    
    /** @brief 同步识别像素数据；调用期间数据必须保持有效，失败时返回空字符串。 */
    QString extractText(const unsigned char* imageData, int width, int height,
                        int bytesPerPixel, int bytesPerLine);
    
    // Extract text from image file path. Thread-safe.
    QString extractTextFile(const QString& imagePath);
    
    // Set Tesseract variable
    bool setVariable(const char* name, const char* value);
    
    // Get Tesseract version
    static QString version();
    
    // 程序目录下的默认扩展语言包目录，包含内置模型的列表由 LanguagePacks 提供。
    static QString findTessdataDir();
    
private:
    OcrEngine(const OcrEngine&) = delete;
    OcrEngine& operator=(const OcrEngine&) = delete;
    
    std::unique_ptr<tesseract::TessBaseAPI> m_api;
    QString m_currentLanguage;
    QString m_currentDirectory;
    
    mutable QMutex m_mutex;
};

struct OcrResult {
    QString text;
    QString error;
};
OcrResult recognizeImage(const QImage& source, const QString& languages, const QString& directory);

// 在后台使用独立引擎，结果仅在接收对象仍存活时回到其所属线程。
void recognizeImageAsync(QObject* receiver, const QImage& source, const QString& languages,
                         const QString& directory, std::function<void(const OcrResult&)> callback);

#endif // SNAPLENS_OCR_OCR_ENGINE_H
