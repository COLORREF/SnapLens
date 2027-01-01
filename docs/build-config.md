# CMake 构建配置

## 在新机器上开始

在 VS 的 **x64 开发者终端**中运行命令，确保能找到 `cl`、Ninja、Git 和 CMake 3.20 或更高版本。预设使用 Ninja，命令行从当前终端获取 MSVC 环境。支持预设的 IDE 可以读取 `architecture` 中的 x64 提示。

| 文件 | 用途 |
| --- | --- |
| [CMakePresets.json](../CMakePresets.json) | 团队共用的配置、构建和测试入口，使用相对于仓库的路径 |
| [CMakeUserPresets.json.example](../CMakeUserPresets.json.example) | 新机器可直接复制的模板，列出两种链接方式所需的选项 |
| `CMakeUserPresets.json` | 本机路径、链接方式、并行度和输出目录，由 Git 忽略 |

按[静态构建说明](static-build.md)自行准备 Qt 和 OCR SDK。使用仓库默认的 `sdk/` 布局时可以直接用 `dev` 和 `release`，无需本机文件。自定义机器配置时只需复制一次模板。

```powershell
if (-not (Test-Path -LiteralPath CMakeUserPresets.json)) {
    Copy-Item -LiteralPath CMakeUserPresets.json.example -Destination CMakeUserPresets.json
}
cmake --list-presets
```

在 `CMakeUserPresets.json` 的 `local-sdk.cacheVariables` 中调整 `SNAPLENS_SDK_ROOT`，例如 `D:/SnapLens SDK`。Qt、OCR、Ela 或 spdlog 分开安装时再填写对应单项。Windows 路径推荐使用正斜杠。两套本机预设都优先继承 `local-sdk`，不会修改共享预设或全局环境。

```powershell
cmake --preset local-dev -DSNAPLENS_PREPARE_ASSETS=ON
cmake --build --preset local-dev
ctest --preset local-dev
```

第一次配置可启用 `SNAPLENS_PREPARE_ASSETS`，按固定的 Git 提交和哈希准备 ElaWidgetTools、spdlog 和四个 OCR 语言包。只获取缺少的文件，版本不符时保留已有文件并报错。准备好后使用 `cmake --preset local-dev`，预设默认关闭自动准备。单独执行 `cmake -P cmake/PrepareAssets.cmake` 时不读取预设，自定义路径可使用 `cmake "-DSNAPLENS_SDK_ROOT=D:/SnapLens SDK" -P cmake/PrepareAssets.cmake`。

## 日常使用

配置、构建与离屏测试使用同一个预设名。每个预设单独使用 `build/<预设名>/`，避免不同工具链共用 CMake 缓存。

| 配置 / 构建 / 测试 | 类型 | 程序输出目录 |
| --- | --- | --- |
| `dev`、`local-dev` | RelWithDebInfo，使用 Release SDK 并保留调试符号 | `build/<预设名>/package/` |
| `release`、`local-release` | Release | `dist/` |

```powershell
cmake --preset local-release
cmake --build --preset local-release
ctest --preset local-release
```

- 只编译应用可加 `--target SnapLens`。限制并行度可加 `--parallel 6`，或在本机 `buildPresets` 的相应条目添加 `"jobs": 6`。
- 离屏测试使用独立的 Qt 平台和字体设置，跳过真实桌面测试。完整回归使用 `ctest --preset desktop` 或 `ctest --preset local-desktop`，分别对应已构建的 `release` 和 `local-release`。
- 切换 Qt、编译器、架构或链接方式时，请使用新构建目录。也可在 CMake 3.24 及以上版本使用 `cmake --fresh --preset local-dev` 重新生成缓存。若需同时保留多套 SDK，复制本机预设并给配置、构建、测试指定对应的新名称。发布时也可在本机配置中单独指定 `SNAPLENS_DIST_DIR`，避免不同组合的运行库混在一起。

## SDK 与链接方式

[SnapLensSdkPaths.cmake](../cmake/SnapLensSdkPaths.cmake) 统一解析依赖路径，[SnapLensOptions.cmake](../cmake/SnapLensOptions.cmake) 负责开关、链接方式和 MSVC 运行库。项目支持命令行 `-D名称=值` 覆盖预设。单项路径留空时随 SDK 根目录计算，配置输出会列出最终路径。

| 变量 | 默认值或用途 |
| --- | --- |
| `SNAPLENS_SDK_ROOT` | `${sourceDir}/sdk`，下列相对路径均以此为根目录 |
| `QT_ROOT` | 先使用显式路径，再读取同名环境变量，最后使用 `qt-6.11.2-static`。需要 WidgetsPrivate |
| `TESSERACT_SDK_DIR` | `tesseract`，含 `include`、`lib` 和 `tessdata` |
| `ELA_WIDGETTOOLS_DIR` | `ElaWidgetTools-upstream/ElaWidgetTools`，上一级包含许可证和 Git 仓库 |
| `SNAPLENS_SPDLOG_DIR` | `spdlog`，使用 1.17.0 |
| `SNAPLENS_QT_LINKAGE`、`SNAPLENS_OCR_LINKAGE` | 各自默认为 `STATIC`，也可分别设置为 `SHARED` |
| `SNAPLENS_PREPARE_ASSETS` | 默认关闭，开启后在配置阶段获取或校验源码和语言包 |
| `SNAPLENS_BUILD_DIAGNOSTICS` | 默认开启，包含命令行自检、界面快照和旧向导 |
| `SNAPLENS_BUILD_TESTS` | 共享预设开启，普通命令行配置默认关闭。开启测试时须同时开启自检 |
| `SNAPLENS_DIST_DIR` | 预设输出见上表。未指定时双静态构建默认用 `dist-static/`，其余组合用 `dist/` |

### 动态库与混合链接

在本机模板的 `local-sdk` 中按需修改对应字段。例如，使用动态 Qt 和动态 OCR 时，可以把以下内容合并到 `cacheVariables`。路径和文件名要与本机安装一致。

```json
{
  "SNAPLENS_QT_LINKAGE": "SHARED",
  "QT_ROOT": "D:/Qt/6.11.2/msvc2022_64",
  "SNAPLENS_OCR_LINKAGE": "SHARED",
  "TESSERACT_SDK_DIR": "D:/deps/tesseract",
  "SNAPLENS_TESSERACT_IMPORT_LIB": "D:/deps/tesseract/lib/tesseract.lib",
  "SNAPLENS_LEPTONICA_IMPORT_LIB": "D:/deps/tesseract/lib/leptonica.lib",
  "SNAPLENS_TESSERACT_DLL": "D:/deps/tesseract/bin/tesseract.dll",
  "SNAPLENS_LEPTONICA_DLL": "D:/deps/tesseract/bin/leptonica.dll",
  "SNAPLENS_OCR_DLL_DIR": "D:/deps/tesseract/bin"
}
```

仅 Qt 使用动态库时，改 `SNAPLENS_QT_LINKAGE` 和 `QT_ROOT` 即可。仅 OCR 使用动态库时，保留静态 Qt，填写 OCR 的链接方式、SDK、两份导入库、两份 DLL 和依赖目录。导入库、头文件和 DLL 须来自同一构建。静态 OCR 使用 [SnapLensOcr.cmake](../cmake/SnapLensOcr.cmake) 中列出的库。

[SnapLensDeploy.cmake](../cmake/SnapLensDeploy.cmake) 在共享 Qt 模式调用 `windeployqt`，共享 OCR 模式递归收集非系统 DLL。双静态只复制 EXE。所有模式均把四个默认语言包嵌入程序。[SnapLensTests.cmake](../cmake/SnapLensTests.cmake) 集中注册测试，只在测试进程内添加所选 SDK 的动态库路径。

## JPEG ABI 与 CRT

本机 Qt 6.11.2 静态 JPEG 插件使用 `JPEG_LIB_VERSION=80`，静态 OCR SDK 使用 `JPEG_LIB_VERSION=62`。两者提供重名 `jpeg_*` 符号，双静态链接时可能链接成功、读图时崩溃。`StaticJpeg.cmake` **仅在 Qt 和 OCR 同时静态**时生效：排除 Qt 原 JPEG 插件，使用同版本源码和 OCR SDK 的头文件重新编译插件，统一链接 OCR SDK 的 `jpeg.lib`。该适配器依赖 Qt 私有 API，升级静态 Qt 时须同步升级 `third_party/qtjpeg`。其余组合的 Qt 和 OCR JPEG 实现分别位于 EXE/DLL 中，不使用此适配器。详见[静态构建记录](static-build.md)。

本机静态库采用 `/MT`；只要其中一侧静态，应用也使用 `/MT`。两侧均动态时应用使用 `/MD`。自备 SDK 与 Qt 若使用不同架构、Debug/Release 或不兼容 CRT，需重编译相应依赖后再链接。发布动态版本前，请用实际的 DLL 和插件运行测试并确认部署目录完整。
