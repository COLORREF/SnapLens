# Qt 与 Tesseract 静态构建

目标为 Windows x64 图形程序。Qt 6.11.2、ElaWidgetTools、Tesseract 5.5.2、Leptonica 1.87、spdlog 和 MSVC 运行库使用静态链接。简体中文、英文、日文、韩文语言包作为 Qt 资源嵌入 EXE。程序使用 Windows 系统 DLL，运行时仍可生成设置、日志及用户下载的扩展语言包。

## 构建和测试

使用 VS x64 开发者终端，安装 CMake 3.20 及以上版本、Ninja 和 Git。Qt 和 OCR SDK 均使用 Release x64 `/MT`。

1. 从 [最新发行页](https://github.com/COLORREF/SnapLens/releases/latest)下载 `tesseract.zip`，解压到仓库根目录的 `sdk/` 下。确认存在 `sdk/tesseract/include`、`sdk/tesseract/lib` 和 `sdk/tesseract/tessdata`。静态库清单见 [SnapLensOcr.cmake](../cmake/SnapLensOcr.cmake)。
2. 单独准备 Qt 6.11.2 静态版，放在 `sdk/qt-6.11.2-static` 或通过 `QT_ROOT` 指定。需要 WidgetsPrivate、Windows 平台插件和 Schannel。可参考[从源码构建 Qt](logging.md#准备本机静态-qt)。
3. 在仓库根目录执行以下命令，首次准备依赖时需要联网。

```powershell
cmake --preset release -DSNAPLENS_PREPARE_ASSETS=ON
cmake --build --preset release
ctest --preset release
dumpbin /dependents dist/SnapLens.exe
```

第一条命令读取发布预设，并按提交获取 [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools/commit/d4893194681999b76f03769ff5e49ffd8d17469c) 和 [spdlog](https://github.com/gabime/spdlog/commit/79524ddd08a4ec981b7fea76afd08ee05f83755d)，按 SHA-256 校验 [tessdata_fast](https://github.com/tesseract-ocr/tessdata_fast) 四个语言包。已有文件版本不符时保留原文件并报告差异。准备好依赖后可用 `cmake --preset release` 离线配置。只准备依赖时也可单独运行 `cmake -P cmake/PrepareAssets.cmake`。

SDK 不在默认目录时，复制 `CMakeUserPresets.json.example` 到 `CMakeUserPresets.json`，在 `local-sdk` 里填写 `SNAPLENS_SDK_ROOT` 或各项路径，命令改用 `local-release`。Qt 也可通过环境变量 `QT_ROOT` 或配置参数 `-DQT_ROOT=...` 指定。切换 SDK 或链接方式时使用新构建目录，详见[配置选项](build-config.md)。上述命令只向 `dist` 复制单个 EXE，未指定发布目录时双静态默认使用 `dist-static`。构建不会清理目录已有文件。独立运行验证时将 EXE 单独复制到空目录，清除 Qt 插件路径和 `TESSDATA_PREFIX`，将 PATH 限制在 Windows 及 System32，再运行 `--regression-checks`。

## 模块边界

- `SnapLens::Platform` 封装 Windows 热键、窗口枚举、光标读取与约束。`SnipSession` 管理每个屏幕的覆盖层，按设置抑制主窗口隐藏动画，等待桌面合成后抓屏。普通截图交给应用控制器处理，页面选区只返回对应的图片输入组件。
- `SnapLens::Ocr` 提供语言包定位、校验和识别。`OcrPage` 和截图翻译共用该入口，快捷键弹窗也复用主页的工具页面。默认先从 EXE 同级的 `tessdata` 读取模型，其余由 Tesseract 的 FileReader 从内置资源读取。运行时不再自动搜索开发 SDK 或用户数据目录。显式设置其他目录时以该目录为准。
- `SnapLens::Ai` 负责接口、参数和模型能力解析。`TranslationService` 管理进度与取消，文本和截图任务分别组装消息。AI 设置和 OCR 语言包管理分别在 `src/ui/settings/ai_settings.cpp` 和 `src/ui/settings/ocr_lang_manager.cpp`。
- `Ela::WidgetTools` 由 [SnapLensEla.cmake](../cmake/SnapLensEla.cmake) 静态编译。构建副本中会移除 DLL 导出标记、适配 QChar 构造方式，并由 [ElaNativePainting.cmake](../cmake/ElaNativePainting.cmake) 将透明背景、边框和文字内边距转为 Qt 局部属性。SDK 目录保持原样。详见[界面绘制说明](ui-painting.md)。

## 回归范围

### 分层验证

- `capture_core` 只链接 `SnapLens::CaptureCore` 与 Qt Gui，验证图层、几何、预览和历史。`translation_draft` 验证图文顺序、校订与过期任务。这两项都无需创建窗口。`logging`、`ai_catalog`、`ui_painting` 分别检查日志、供应商目录和界面绘制约束。
- 提供 Qt 离屏插件时，`ai_providers`、`translation_paste`、`ocr_paste`、`capture_results`、`capture_menu` 和 `capture_editor` 使用独立进程验证交互。`regression_offscreen` 运行 `-platform offscreen --regression-checks --no-desktop`，覆盖配置、取色、JPEG 互读、本地 OCR、模拟 AI 请求、流式响应、取消及原图确认。报告在 `offscreen/regression/results.txt`。
- `regression` 还会注册 Windows 热键、抓取真实桌面，检查窗口遮挡、隐藏恢复和截图分发。请在可交互的 Windows 桌面上运行。报告在 `regression/results.txt`。`dialogs` 和 `snapshots` 验证对话框和界面快照，快照目录为 `ui-snapshots`。以上路径均相对构建目录。

默认测试预设将 Qt 平台和字体目录仅设置在测试进程中，跳过需要实际抓屏的 `regression`。完整桌面回归使用单独的预设。

```powershell
ctest --preset release
ctest --preset desktop
```

本机发布配置对应 `ctest --preset local-release` 和 `ctest --preset local-desktop`。测试只向本机模拟接口提交合成内容。线上服务、实体多屏和不同 Windows 版本需分别验证。

## 冲突的准确位置

两边均使用 libjpeg-turbo **3.2.0**，但构建时选择了不同的兼容 ABI：

| 消费方 | 头文件 | JPEG_LIB_VERSION |
| --- | --- | --- |
| 已安装 Qt 静态 JPEG 插件 | `<QT_ROOT>/include/QtJpeg/jconfig.h` | 80 |
| OCR SDK / Leptonica | `sdk/tesseract/include/jconfig.h` | 62 |

Qt 的 `plugins/imageformats/qjpeg.lib` 按 ABI 80 编译，SDK 的 `lib/jpeg.lib` 提供 ABI 62。Qt 的 `lib/Qt6BundledLibjpeg.lib` 和 SDK 都导出未加前缀的 `jpeg_CreateCompress`、`jpeg_CreateDecompress` 等符号；静态链接器可以从其中一个库解析符号，并不验证调用者使用的 C 结构体 ABI。

原链接结果使 Qt 插件调用到了 SDK 的 ABI 62 实现。Ela 初始化窗口时解码资源 `:/include/Image/Cirno.jpg`，触发 `Wrong JPEG library version: library is 62, caller expects 80`。这不是图片文件格式问题，也不是静态 Qt 和静态 Tesseract 天生不兼容。只改变链接顺序可能把问题转移到 Leptonica；只改版本宏则会掩盖结构体布局不兼容。

## 已实施方案

`cmake/StaticJpeg.cmake` 在静态构建中排除原有 `Qt6::QJpegPlugin`，用 Qt **v6.11.2 原版 JPEG 插件源码**重新构建 `SnapLensJpegPlugin`，包含 OCR SDK 的 JPEG 头文件并链接同一份 SDK `jpeg.lib`。应用静态注册新插件，因此仍可通过 QImage 正常读写 JPG。

最终链接不再包含原 `qjpeg.lib` 或 `Qt6BundledLibjpeg.lib`。Qt、Leptonica 统一使用 SDK JPEG ABI，Tesseract 和 Qt 仍为静态链接。没有修改已安装的 Qt 或 OCR SDK，也没有禁用 JPG。

插件源码位于 `third_party/qtjpeg/`，原始 URL、SHA-256 与许可证随源码保留，构建无需下载。插件使用 Qt 私有 API，因此当前明确要求 Qt 6.11.2；升级 Qt 时必须同步插件源码、版本检查和来源记录。
