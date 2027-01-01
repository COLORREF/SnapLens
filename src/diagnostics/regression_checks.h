#pragma once
#include <QStringList>
class MainWindow;
void checkPopupCapture(MainWindow& window, QStringList& failures);
void checkAiProviders(QStringList& failures);
void checkSelectionRendering(QStringList& failures);
void checkAnnotationToolbar(QStringList& failures);
void checkSceneCache(QStringList& failures);
int checkCaptureEditor();

class QApplication;
/** @brief 运行本地功能回归（禁用用户配置写入）；成功返回 0，失败返回 1。 */
int runRegressionChecks(QApplication& app);
