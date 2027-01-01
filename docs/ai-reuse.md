# AI 模块复用

## 依赖与边界

`src/translate/CMakeLists.txt` 提供静态库 `SnapLens::Ai`，要求 C++17 和 Qt 6.3+ 的 Core、Network 模块。网络层不依赖 Widgets、OCR、应用设置或 SnapLens 日志库。

| 模块 | 职责 |
| --- | --- |
| ai_client | 构建 Chat Completions 文本和多模态消息请求，解析 JSON、SSE 和模型列表 |
| reply_waiter | 连接/发送、响应空闲、总时限与跨线程原子取消；不读取或拥有响应 |
| model_capabilities | 从原始模型条目提取明确能力；带来源的展示候选与请求参数分开 |
| providers | 接口地址、字段形式预设及端点/模型身份；不代表整家服务的模型能力 |
| ai_catalog | 保存供应商实例、场景默认模型和各账号的模型资料，迁移历史配置 |
| ai_request_options | 按实例和模型生成请求快照，读写翻译偏好 |
| ai_model_selector | 管理跨供应商搜索、收藏、场景选择、思考和档位，发送前重新核对配置 |
| translation_draft | 管理文字、图片、OCR 校订、任务编号和发送顺序，只依赖 Qt Core / Gui |
| translation_composer | 编排输入位置、预览、图片卡片和串行 OCR 任务 |
| translation_image_card | 显示图片、校订和识别状态，发出移动、删除、重试和编辑信号 |
| translator | 根据 TranslationRequest 生成纯文字、OCR 或图文消息，管理后台请求、取消和进度 |

前三个模块和 providers.h 可以随目标单独引入其他 Qt 项目。其余模块可根据目标项目的设置结构、UI 库、任务调度方式替换。

## CMake 接入

在消费方工程中：

```cmake
find_package(Qt6 6.3 REQUIRED COMPONENTS Core Network)
add_subdirectory(path/to/SnapLens/src/translate snaplens-ai)
target_link_libraries(my_app PRIVATE SnapLens::Ai)
```

使用静态 Qt/MSVC 时，消费方需要为所有目标选择一致的 MSVC runtime。SnapLens 主工程会为此库设置相同的 runtime；其他工程可使用 CMAKE_MSVC_RUNTIME_LIBRARY 统一配置。

## 离线构建请求与在线执行

```cpp
#include <ai_client.h>

ApiClient::ChatParams request;
request.apiBase = "https://example.com/v1";
request.model = "your-model-id";
request.provider = "custom";
request.messages = QJsonArray{
    QJsonObject{{"role", "user"}, {"content", "待处理文本"}}
};
request.timeoutSecs = 30;             // 连接与发送阶段
request.responseIdleTimeoutSecs = 0; // 不限制连续静默等待
// 从安全配置中赋值 apiKey，不将密钥写进日志或请求正文。
// enabledParameters 默认空，temperature 等细致参数不发送。

QString error;
const auto body = ApiClient::buildRequestBody(request, true, &error);
// 到这里没有网络请求；可用于预览与校验。
```

确认需要在线调用时，在有 Qt 事件分发器的工作线程中创建 ApiClient，再调用 chatCreate 或 chatCreateStream。两者会等待请求结束并处理该线程的事件，不应在 GUI 线程等待生成。模型发现的 listModelsAsync 可直接用于 GUI 线程，回调在客户端所属线程执行。客户端与 QNetworkAccessManager 不得跨线程共享。

chatCreateStream 的回调接收累计正文、累计思考文本、final、错误码与错误信息；每次请求恰好一次 final，调用方不要再依据返回码重复通知。传入 cancelFlag 时，其生命周期必须覆盖整个调用；取消或超时会 abort 当前网络响应。停止本地连接不保证供应商立即停止已接收的服务端任务。

## 图文草稿和请求

`TranslationDraft` 中第 i 张图位于文本 i 与 i+1 之间。插图时按光标拆分文本，移除后合并，前后移动时先跨越相邻段落。识别任务使用独立编号，移动不改变归属。清空、删除、更换发送方式后，已经失效的识别结果不会填入其他图片。

原文预览和提交共用 `parts()`。OCR 路径只产生文字片段，原图路径才包含像素。实际消息由 `TranslationRequest::messages()` 生成。普通设置刷新会保留仍有效的临时模型。切换模式、清空草稿或修改当前场景的固定默认模型时重新选择。原图提交前仍需核对实际接收方。

## 资料与请求配置

应用层用 `AiModelRef` 保存供应商实例 ID 和模型 ID。`AiCatalog::forMode` 解析当前输入方式的默认选择，`AiRequestOptions::forModel` 在 GUI 线程把该账号的连接、参数、能力和思考偏好合并成请求快照。固定模型不可用时结果为空。库本身不访问目录或应用配置。

模型列表接口只在明确的 GET 路径上发现资料，不通过试发会话推测能力。parseModels 保留原始条目，ModelCapabilities::fromMetadata 解析明确声明；未声明与空列表区分。suggestions 才会加入带来源的文档候选，它只用于展示，不用于启用参数或自动填写输出预算。

调用方负责向 ChatParams.modelMetadata 传入当前端点/模型的原始条目。参数默认值由上游决定；只有显式配置的字段才进入请求。extraBody 的顶层 null 是本地删除标记，model/messages/stream 受保护，详见 [AI 参数说明](ai-parameters.md)。

新增协议时应实现相应的请求、响应与发现接口。目前此库使用 Chat Completions 格式；原生 Gemini、Anthropic、Responses 需要各自协议实现。
