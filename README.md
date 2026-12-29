# SnapLens

[下载 Windows x64 程序](https://github.com/COLORREF/SnapLens/releases/latest/download/release-amdx64.zip) · [发行说明](https://github.com/COLORREF/SnapLens/releases/latest) · [OCR 开发包](https://github.com/COLORREF/SnapLens/releases/latest/download/tesseract.zip)

SnapLens 是一款 Windows x64 截图工具。按 `Ctrl+Shift+Z` 框选屏幕，可以复制、保存、取色、钉图、在本地识别文字，或将选区交给 AI 翻译。

解压 `release-amdx64.zip`，运行其中的 `SnapLens.exe` 即可，无需下载 SDK。程序内置 Qt、ElaWidgetTools、Tesseract 和简体中文、英文、日文、韩文四种语言包。截图与内置语言的 OCR 可离线使用。

## 快速上手

1. 运行 `SnapLens.exe`，从工具箱点击「开始截图」，或按 `Ctrl+Shift+Z`。悬停在截图按钮上可查看当前快捷键。
2. 拖动鼠标框选，或单击选中光标下的窗口。没有匹配窗口时，单击选中当前屏幕。
3. 双击或按 `Enter` 复制选区，按 `Ctrl+S` 保存到配置的目录。也可以从工具栏选择钉图、OCR 或 AI 翻译。
4. 需要取消时，按 `Esc` 或单击鼠标右键。全局快捷键可在「设置 → 操作」中修改。

**要截取 SnapLens 自身**，点击截图按钮右侧的下拉箭头，取消勾选「截图时隐藏主窗口」。首页、OCR、截图翻译和托盘右键菜单共用这一选项，切换后立即保存。升级时会沿用原来的偏好。默认隐藏主窗口，截图完成或取消时自动恢复。

在「OCR 文字识别」或「截图翻译」页面点击「截取屏幕」，按 Enter、双击或点击对勾即可把选区带回当前页面，剪贴板内容保持不变。在这两个页面处于前台且空闲时，截图快捷键也会把选区送回当前工具。在其他程序中使用快捷键则会打开普通截图工具栏。

## 截图、取色与钉图

| 操作 | 用法 |
| --- | --- |
| 多屏截图 | 每个屏幕有独立的覆盖层，选区尺寸显示实际像素数。单次选区限于一个屏幕 |
| 取色 | 框选前按 `Shift` 在 RGB 和 Hex 间切换，按 `C` 复制当前像素颜色。可在「坐标与颜色」中自定义快捷键和格式 |
| 微调与放大 | 用方向键或 WASD 微调准星，滚轮调整 4 至 20 倍放大倍率。可切换网格、十字线、坐标和颜色标签 |
| 保存 | 支持 PNG、JPG、BMP，可修改保存目录和默认格式 |
| 钉图 | 将选区置顶，可同时保留多张。拖动改变位置，滚轮缩放，右键复制、另存为或关闭 |

## OCR 与 AI 翻译

首页和左侧导航提供三个独立入口。

- **OCR 文字识别**　点击「选择图片」「截取屏幕」或把本地图片拖入预览区。程序在本机自动识别，无需配置 AI。可复制全文，也可以调整语言后重新识别。
- **截图翻译**　用同样的方式导入图片。核对图片、目标语言、模型和接收地址，选择发送 OCR 文字或完整图片。导入时不会联网翻译。
- **文本翻译**　直接输入或粘贴文字，按场景和目标语言翻译。

图片支持 PNG、JPG、BMP。滚轮缩放预览，按住鼠标拖动可查看细节。可在「设置 → OCR 识别」中勾选多种语言或下载扩展语言包。语言包目录留空时使用内置模型和默认扩展目录，指定其他目录后只加载该目录的模型。

### 连接 AI 服务

在「设置 → AI 服务」中选择 DeepSeek、OpenAI、通义千问、Kimi、智谱 GLM、腾讯混元、豆包或百度千帆，填写 API Key，获取模型列表或直接填写模型 ID，然后保存设置。

本地服务和代理可以选择「自定义 OpenAI 兼容服务」。填写接口根地址，例如 `http://127.0.0.1:5001/v1`。程序会追加 `/models` 和 `/chat/completions`。自定义服务允许留空 API Key。如果接口没有模型清单，可手动填写候选模型。详见[自定义服务配置](docs/custom-ai-and-home.md)。

### 选择发送的内容

| 翻译方式 | 发送给所选接口的内容 | 如何操作 |
| --- | --- | --- |
| 发送 OCR 文字（默认） | 识别出的文字和提示词 | 点击「识别并翻译」，可在「OCR 原文」中核对文字 |
| 直接发送图片 | 完整图片的 PNG 数据和提示词 | 点击「发送图片并翻译」，跳过本地 OCR |
| 文本翻译 | 输入的文字和场景提示词 | 在工具箱打开文本翻译，选择目标语言与场景，可手动调整提示词 |

**图片直传每次都需要点击确认。** 常用视觉模型时，可在「设置 → 翻译偏好」开启「截图翻译优先发送图片」。此模式跳过本地 OCR。模型清单明确声明只支持文字时，直传选项不可用。能力未知时，请先向服务商确认模型支持图片。发送失败后可手动切换到 OCR。

从普通截图工具栏打开翻译弹窗时，默认会自动识别并发送文字。在「设置 → 翻译偏好」开启「截图工具栏翻译前确认」可改为手动开始。独立的截图翻译页始终等你点击翻译。

首次从截图翻译页进入 AI 设置，保存可用配置后会返回原图。核对参数后点击翻译。深度思考和档位会直接显示当前配置，例如「开启（继承）」和「high（继承）」。此处的「继承」表示沿用该模型的已保存设置，包括高级 JSON 的覆盖值。

在翻译页面可临时切换模型、深度思考和推理档位，选择按模型保留，不改写全局偏好。接口没有可用的思考开关格式时，可使用模型支持的档位，或在「AI 服务 → 高级设置」指定「思考开关字段」。开启流式显示后，可逐步查看译文和模型返回的思考内容。点击停止或关闭独立结果弹窗会取消本地请求，服务商可能已收到请求并计费。

高级参数按接口地址和模型分别保存。自动模式省略未指定的可选字段。详见[AI 参数、图片输入和服务商文档](docs/ai-parameters.md)。

## 设置与本机数据

- 可选择启动时打开工具箱或在后台运行，关闭窗口时可询问、退出或隐藏到托盘。主题支持浅色、深色和跟随系统。
- `settings.json` 默认保存在程序旁。更改配置目录后，程序通过 `.config_location` 记录该位置。配置可能包含 API Key，分享程序时只需复制 `SnapLens.exe`。
- [运行日志](docs/logging.md)默认写入 `%LOCALAPPDATA%/SnapLens/logs/snaplens.log`。单文件上限为 5 MiB，最多保留 3 份历史文件。可在「设置 → 常规」中分别开关日志级别。

## 从源码构建

使用 Visual Studio x64 开发者终端、CMake 和 Ninja。先按[静态构建说明](docs/static-build.md)准备 Qt 6.11.2 和 Tesseract 静态 SDK。下列第一条命令准备 ElaWidgetTools、spdlog 和四种语言包，已有文件会进行版本或哈希校验。

```powershell
cmake -P cmake/PrepareAssets.cmake
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DSNAPLENS_BUILD_TESTS=ON -DSNAPLENS_DIST_DIR=dist
cmake --build build/release -j 8
ctest --test-dir build/release --output-on-failure
```

上述命令将程序输出到 `dist/SnapLens.exe`。若静态 Qt 位于其他目录，在配置命令中添加 `-DQT_ROOT=安装根目录`。切换 SDK 后请使用新的构建目录。

四组测试覆盖日志、功能回归、弹窗与界面快照。需要可交互的 Windows 桌面。AI 测试使用本机模拟服务，不需要真实密钥。回归报告和快照位于 `build/release/regression/` 与 `build/release/ui-snapshots/`。

## 开发与贡献

- [构建选项和依赖路径](docs/build-config.md)
- [模块职责和工具扩展](docs/toolbox-refactor.md)
- [复用 AI 客户端](docs/ai-reuse.md)
- [提交信息规范](commit-message.md)
