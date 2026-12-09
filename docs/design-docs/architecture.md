# 技术架构与通信协议

ControllerMeta 采用 C++/Win32 作为后端，WebView2 + Vue 3 作为前端的混合架构。这种架构既能利用 C++ 直接操作硬件的高性能，又能利用现代 Web 技术快速构建流畅、美观的 UI。

## 实例运行时隔离

- 默认启动时，应用仍按单实例模式运行。
- 当命令行传入 `--instance <id>` 时，启动流程会先将实例 ID 规整为安全标识，然后生成一组运行时实例配置：
  - 窗口类名
  - 窗口标题
  - 单实例互斥量名
  - AppData 根目录
  - WebView2 User Data 目录
  - 首次启动默认 Overlay 端口
- 同一实例的二次启动会在创建目录、日志和崩溃处理器之前先通过互斥量拦截，命中已有窗口并发送激活消息后立即退出；不同实例则互不影响，可以并行运行。
- `OverlayServer` 监听回环端口时启用 `SO_EXCLUSIVEADDRUSE`，确保端口冲突时可靠回退到系统分配的随机可用端口，避免 Windows 下 `SO_REUSEADDR` 导致的端口劫持。
- 应用内自动更新在拉起替换助手前会检测同路径下是否存在其他运行中的主实例（排除本实例及其 `--crash-handler` 子进程），存在并发实例时保留已校验更新包并拦截安装，待用户关闭其他实例后可直接重试安装。
- 面向用户的多开操作方法与限制见 [../product-specs/multi_instance.md](../product-specs/multi_instance.md)。
- 所有需要访问用户持久化文件的模块现在统一经由 `SettingsManager::Get().GetAppDataDir()` 取得当前实例根目录，而不是直接硬编码 `%LOCALAPPDATA%\ControllerMeta`。
- 当命令行传入 `--cleanup-appdata <path> --wait-pid <pid>` 时，程序会进入一次性清理辅助模式：等待目标 PID 退出后，重试删除整个实例 AppData 目录。这个模式专门用于“清除所有应用数据并退出”，避免在主进程仍持有 WebView2 / 日志文件句柄时直接删除失败。

## Steam 版存储隔离与 Cloud 同步

- Steam 构建会在创建 AppData 路径前先通过 `SteamService().RestartIfNecessary()` / `SteamService().Init()` 初始化 Steam，再通过 `SteamService().GetSteamId64()` 取得当前用户 ID。
- Steam 版默认实例使用 `%LOCALAPPDATA%\ControllerMetaSteam\users\<64BitSteamID>`，命名实例使用 `%LOCALAPPDATA%\ControllerMetaSteam\users\<64BitSteamID>\instances\<id>`；如果开发环境中 Steam API 不可用，则使用 `%LOCALAPPDATA%\ControllerMetaSteam\offline`，不会回退到非 Steam 版目录。
- Steam 版的互斥量和窗口类名也带有 Steam 用户后缀，避免 Steam 版与非 Steam 版、不同 Steam 用户的实例互相误激活。
- Steam Cloud 采用 Steamworks 后台 Auto-Cloud 配置同步本地文件。推荐同步 `settings.json`、`user_devices.json`、`bg_image.img`，并排除 `WebView2Data`、`logs`、`frontend` 等浏览器状态、日志和可再生成资源。
- 背景图继续以原文件保存到 `bg_image.img`，但后端会在复制前拒绝超过 `32MB` 的文件，避免 Cloud 同步和配额被异常大图拖慢。
- Steam 构建在加载 `settings.json` 后会调用 `SteamService().EnsureSteamInputVdfInstalled()`，将随包 `steaminputVDF` / `steam_input` 中的 Steam Input VDF 文件复制到 Steam 的 `controller_config` 与 Steam Input Configs app (`241100`) 目录。完成状态以 `AppID + AccountID32 + 源文件签名` 记录，既避免重复写入，又允许应用更新后刷新官方配置。

## 静默崩溃诊断

ControllerMeta 使用 Windows minidump（`.dmp`）记录宿主进程的未处理原生异常和 `std::terminate`。该能力完全在本地静默运行：崩溃时以及下次启动时都不会显示对话框、Toast 或前端提示；下次正常启动只会在现有文件日志中记录发现的最新 dump 路径，供排查时定位。

- 正常进程启动后会预先创建共享崩溃上下文、同步事件，并以同一个 `ControllerMeta.exe` 拉起 `--crash-handler` 辅助模式。辅助进程只等待崩溃通知，不初始化 Steam、Win32 主窗口、WebView2、手柄设备或 Overlay。
- `SetUnhandledExceptionFilter` 和 `std::set_terminate` 只负责一次性写入预分配上下文、通知辅助进程并进行有界等待；异常回调中不访问文件系统、日志、COM、WebView2、堆分配或互斥量。实际 `MiniDumpWriteDump` 由辅助进程调用，降低崩溃进程堆、栈或锁状态已经损坏时再次失败的概率。
- 该路径不轮询，也不进入 `WM_INPUT`、HID 报告解析、协议采集线程或 8ms 数据推送路径，因此不会给正常手柄采集增加逐报告开销。
- dump 先写入临时文件，成功完成后再改名为 `.dmp`；同名 JSON sidecar 使用 RapidJSON 保存应用版本、构建时间、Git commit、构建变体、UTC 时间、PID/TID、异常码和异常地址等定位信息。
- 默认 dump 仅包含异常、线程信息和模块信息，不包含完整进程内存、私有读写内存或间接引用内存。文件不会自动上传；即使是小型 dump，仍可能包含调用栈附近的用户路径或运行状态，分享前应按敏感诊断资料处理。

崩溃文件保存在当前实例 AppData 下的 `crashes` 子目录：

```text
%LOCALAPPDATA%\ControllerMeta\crashes
%LOCALAPPDATA%\ControllerMeta\instances\<id>\crashes
%LOCALAPPDATA%\ControllerMetaSteam\users\<64BitSteamID>\crashes
%LOCALAPPDATA%\ControllerMetaSteam\users\<64BitSteamID>\instances\<id>\crashes
%LOCALAPPDATA%\ControllerMetaSteam\offline\crashes
```

轮转只在下一次正常启动时执行，仅统计已经完成的 `.dmp`：最多保留最近 5 份，并将总大小限制为 200 MiB。崩溃发现信息写入该实例的现有文件日志，不向前端发送通知。

覆盖边界如下：

- 可覆盖宿主进程中到达未处理异常过滤器的原生异常，以及进入 `std::terminate` 的 C++ 终止路径。
- 无法保证捕获 Windows fail-fast、安全 cookie 失败、外部 `TerminateProcess`、任务管理器强制结束、断电或系统终止。
- 进程卡死不属于崩溃，不会自动生成 dump；需要使用 WinDbg、ProcDump 等外部 hang-dump 工具。
- WebView2 browser/renderer/GPU 是独立子进程，其崩溃不会进入宿主进程的异常处理器，应通过 WebView2 `ProcessFailed` 与日志另行诊断。
- WER LocalDumps 或 ProcDump 可作为 QA / 售后场景下对 fail-fast 和挂起问题的补充，但不是普通用户默认运行依赖。

## 🏗️ 架构概览

> [!TIP]
> 关于数据从底层硬件采集到前端推送的详细技术实现，请参阅：[数据采集与推送机制](data_acquisition.md)

```mermaid
graph TD
    subgraph "Native Backend (C++)"
        M[GamepadManager] -->|Discovery/Pairing| I[IGamepad Interface]
        M -->|WM_INPUT| HID[GamepadHID]
        M -->|Polling| XI[GamepadXInput]
        M -->|Polling| DI[GamepadDInput]

        DP[DataPipeline] -->|Route Input| I
        DP -->|Centralized Cmd| I
        DP -->|IMU Stream| WV

        HID & XI & DI -.->|Implement| I
        IR[IpcRouter] -->|Dispatch| DP
        IR -->|Dispatch| M
        OS[OverlayServer\nHTTP/SSE]
    end

    subgraph "Communication Bridge"
        WV[WebView2 Control]
        DP -->|JSON Batch| WV
        WV -->|JSON Commands| IR
        I -->|BroadcastGamepadData| OS
    end

    subgraph "Frontend UI (Vue 3)"
        App[App.vue] -->|Data Flow| SP[StickPlot.vue]
        App -->|Data Flow| DBV[Dashboard.vue]
        App -->|Data Flow| GV[Visualizer.vue]
        App -->|Command| RC[RumbleControl.vue]
        OV[OverlayView.vue]
    end

    subgraph "OBS Browser Source"
        OBS[CEF / Chromium]
    end

    OS -->|SSE stream| OBS
    OBS -->|renders| OV
```

### 组件职责

#### 后端 (C++20 / Win32)

- **`src/AppHost.cpp` / `src/ControllerMeta.cpp`**: 核心宿主。管理窗口生命周期、初始化 WebView2。Release 构建下会先把嵌入 EXE 的前端 `dist` 资源按版本释放到实例 AppData 目录，再通过 WebView2 virtual host folder mapping 加载 `index.html`。通过 `PostJson` 辅助函数统一向前端发送信息。
- **`include/GamepadManager.h` / `src/GamepadManager.cpp`**: 管理中心。负责设备发现、XInput 槽位分配和可证明的跨协议配对。初始枚举、热插拔和未知 `WM_INPUT` 触发的 HID 发现只在现有 `MonitorThread` 中串行执行，UI 线程仅排队；每个 Raw Input 句柄带 generation，设备拔出或句柄复用会使尚未完成的初始化结果失效。后台初始化期间提前到达的 Nintendo `0x21` SPI 回复会按句柄做有界缓存，并在逻辑设备发布前完整重放。对外读取当前设备或设备列表时返回 `shared_ptr` 所有权快照，因此 UI、监视器或输入处理在锁外操作期间，即使热插拔已从管理表移除设备也不会访问已析构对象。XInput 不暴露可用于静态物理绑定的公共身份；多手柄候选歧义时管理器临时发布各协议独立条目，避免猜配串流。
- **`include/GamepadGameInput.h` / `src/GamepadGameInput.cpp`**: GameInput 协议分离逻辑设备。它只保存 `GameInputHelper::DeviceSnapshot` 的值快照，不暴露 `IGameInputDevice*` 指针；在统一识别关闭或运行时歧义降级时进入设备列表。
- **`include/GamepadSteamInput.h` / `src/GamepadSteamInput.cpp`**: SteamInput-only 逻辑设备。它不直接包含 Steamworks SDK 头文件，只保存 `SteamControllerInfo` 快照和 Steam handle，并通过 `SteamService()` 与 `SteamInputDataProvider` 读取动作数据。
- **`include/DataPipeline.h` / `src/DataPipeline.cpp`**: **全量数据调度核心** (Singleton)。
  - **输入路由**：根据用户选择的模式（Auto/XInput/GameInput/SteamInput），从逻辑设备默认输出或对应 Provider（`XInputDataProvider`、`GameInputDataProvider`、`SteamInputDataProvider`）提取按键及 **IMU (传感器)** 数据。
  - **Auto 语义**：`Auto` 不是纯 HID。对 Xbox 类逻辑 HID 设备，它仍保留“以 HID 为主、按需混合 GameInput/XInput 补强”的默认混合模式；显式 `XInput` 才是强制切到完整 XInput provider 的模式。
  - **协议分离边界**：设备统一识别关闭时，`DataPipeline` 会从设备协议推导 effective data source，并让输入流、震动、灯光、IMU、延迟控制和 metadata 使用同一边界；旧的显式数据源选择不会跨协议泄漏。
  - **扩展输入设置**：设置页里的“轮询间隔”会继续复用于 `GameInputDataProvider` 与 `XInputDataProvider` 的后台轮询线程；但“采集模式”现在只切换 `GameInput`，`XInput` 已收敛为 polling-only。
  - **集中下发**：所有输出指令（震动强度、RGB 灯条、玩家 LED）的唯一入口。负责判定优先级（Steam API vs 原生驱动），确保控制逻辑的一致性；其中 SteamInput 路径会优先使用逻辑设备绑定的 Steam handle，把左右握把与左右 trigger 四路强度一起交给 `SteamService`，由实现层决定走 `TriggerVibration` 还是 `TriggerVibrationExtended`。
  - **数据推送**：统筹全局元数据（如 GameInput 辅助扳机、震动回显）后，定时（8ms）向 WebView2 和 SSE 服务器推送全量状态。
- **`include/IpcRouter.h` / `src/IpcRouter.cpp`**: **前端指令分发中心** (Singleton)。统一解析 WebMessage，并通过 RapidJSON 将指令路由至 `AppHost`、`GamepadManager`、`DataPipeline` 或 `SettingsManager`。
- **`include/GamepadHID.h` / `src/GamepadHID.cpp`**: HID 实现类。支持插件化处理器（DS4/DS5/Switch），集成 Madgwick AHRS 滤波器。支持 **Direct HID** 离线轮询线程实现微秒级抖动控制。新增 **Stats-Only** 极致轻量模式，完全跳过报告解析仅统计回报率/延迟/抖动。
- **`include/ISteamService.h`**: **Steam 服务抽象层**。通过接口隔离 Steamworks SDK，确保业务代码不直接依赖 SDK 头文件（详见下方核心组件解析）。
- **`src/protocols/`**: 包含具体协议的 DataProvider 实现：
  - `XInputDataProvider`: 基于已配对 XInput slot 的显式 XInput 采集源，当前固定为 polling-only；内部区分 `samplingRate`（API 调用频率）与基于 `dwPacketNumber` 的有效 `reportRate`，避免把高频轮询直接误显示为手柄实际输出频率。
  - `GameInputDataProvider`: 基于微软现代 GameInput API 的全量数据采集。`Callback` 模式下直接消费 `RegisterReadingCallback` 推送进来的 `IGameInputReading`，并通过 `GetNextReading()` 尝试排空 backlog；`Polling / Callback` 两条路径都按 `IGameInputReading` identity 判断“是否为新包”，避免重复统计同一条 reading。
  - `SteamInputDataProvider`: 基于 Steamworks Action API 的数据采集，用于评估 Steam 配置器开销。
- **`include/RapidJSON`**: 全局唯一的 JSON 序列化库。禁止使用字符串拼接或 `ostringstream` 构造 JSON。

#### 前端 (Vue 3 + Tailwind CSS v4)

- **`App.vue`**: 极简化的视图入口。主要负责布局组织和生命周期管理，业务逻辑已解耦至 composables。
- **Composables (`src/composables/`)**: 
  - **`useAppState.ts`**: 全局状态中心。管理 `state` 响应式对象、高频采样缓冲区（Stick Batches）及 QPC 延迟统计状态。
  - **`useIPC.ts`**: 通信适配层。集中处理 `postMessage` 消息流，分发后端数据并调用平滑处理算法；同时把统一 `buttons` 位掩码交给前端成就 bridge，按注册表触发后端解锁请求。
  - **`useButtonDetection.ts`**: 按键检测桥接层。仅在按键检测页面激活时接收 `useIPC.ts` 转交的原始 `gamepad_data`；记录状态开启后，它会在现有 RAF 合并之前比较统一按钮位图和 LT/RT 的数字按下状态，并把变化写入固定容量记录器。页面未激活时入口会在读取时钟、构造对象或写入响应式状态前直接返回，不给全局输入热路径增加持续开销。
  - **`useSettings.ts`**: 运动设置与覆盖层同步。管理姿态相关 `localStorage` 读取、自动保存监听器及覆盖层样式同步逻辑。

### 按键检测数据路径

```text
WebView2 gamepad_data
  -> useIPC.handleBackendMessage()
     -> processButtonDetectionMessage()  // 页面激活时，原始消息逐条比较
     -> queueGamepadData()
        -> requestAnimationFrame
           -> AppState / 实时页面显示
```

- 记录签名由统一 `buttons`、`triggerL > 0` 和 `triggerR > 0` 组成；摇杆位移不参与。
- 按键检测历史使用 2,000 条定长环形缓冲，只有状态变化时才分配事件并更新 Vue 版本号。
- 当前输入、扳机百分比和回报率仍使用共享 RAF 状态，避免新增高频页面 watch。
- 设备身份优先使用前端当前选择的设备 ID，并依次回退 Steam handle、GameInput device ID、XInput port 和协议元数据；设备变化会重置 partial 字段并暂停记录，避免同型号设备数据串联。
- 页面离开、断开或切换设备时记录自动暂停；inactive 消息和断开通知不会重建缓存。
- 经过时间使用前端 `performance.now()`，因此是 WebView 接收时间而不是硬件报告时间戳。
- **曲线工具远程库**: `CurveToolView.vue` 当前采用双源聚合。官方静态库继续通过用户可配置的远程 `curve_transfer` JSON 地址读取；社区投稿则写入 `Supabase curve_submissions`，主应用只读取 `approved` 记录并映射为统一的 `RemoteCurveLibraryItem`。本地 `CurveLibraryEntry` 额外携带 `submission` 元数据，用于标记条目是否已投稿以及投稿摘要。
- **独立曲线审核工具**: 社区曲线审核不放在主应用中实现，而是拆分到独立前端 `tools/curve-review-app/`。该工具通过 `Supabase Auth + GitHub OAuth` 登录 reviewer，并调用 `supabase/functions/curve-review-admin/` Edge Function 读取 `pending / approved / rejected` 投稿、预览曲线与写回审核结论。函数侧使用 `service_role` 访问 `curve_submissions`，浏览器侧不暴露 secret key，也不使用共享 reviewer apikey 充当身份。
- **本地审核快捷模式**: 为了降低个人本地审核的配置成本，审核工具额外提供 `Local API Mode`。此模式下前端直接调用 `tools/curve-review-app/server/local-review-proxy.mjs` 提供的本地 HTTP 代理，代理在本机环境变量中持有 `service_role key`，因此前端仍不直接暴露 secret key，但可以绕过 GitHub OAuth 与远端 reviewer 白名单。
- **`frontendAchievements.ts`**: 前端成就桥。提供成就注册表、按键序列 trigger、会话级去重和统一 `unlock_frontend_achievement` IPC 发送入口。后端仍通过白名单把前端成就 key 映射到 Steam API name，避免前端直接提交任意 Steam 成就 ID。
- **`frontendSettingsPersistence.ts`**: 主界面设置镜像层。主 WebView 启动前会先通过 `load_settings` 从 `SettingsManager` 已加载的内存镜像预热 `localStorage`，挂载后再把白名单内的前端设置键防抖镜像回 `save_settings`；旧版 `user-bg-image` base64 数据会在前后端入口同时剔除，背景图继续只使用独立的 `bg_image.img`。相同镜像不会重复落盘。
- **`StickPlot.vue`**: 高性能 Canvas 渲染。实时绘制摇杆轨迹散点图及连线。支持通过 Ctrl+滚轮 进行自由缩放，便于观察细微的回中抖动或轨迹畸变。
- **`FloatingPanel.vue`**: 通用可拖拽浮动面板组件。支持标题栏拖拽移动、右下角调整大小、z-index 自动管理。通过 `<Teleport to="body">` 渲染，避免父容器裁切。用于将任意子组件以独立面板形式展示。
- **`PopoutButton.vue`**: 复用的"弹出窗口"按钮组件。放置在组件标题栏右侧，点击触发 `popout` 事件，由父组件打开对应的 `FloatingPanel`。
- **`MotionOrientation.vue`**: Three.js (WebGL) 3D 姿态可视化组件。程序化构建手柄几何模型，通过四元数驱动实时旋转（Steam Input 使用 Valve 融合四元数，Raw HID 使用后端 Madgwick AHRS 融合四元数）。非响应式 Three.js 对象 + RAF 渲染循环，slerp 平滑插值。
- **前端资源嵌入清单**: Release 构建时由脚本扫描 `frontend/dist` 生成资源清单和 `.rc` include，所有前端静态文件以独立 `RCDATA` 项嵌入 EXE；运行时再按版本释放到 AppData 供主 WebView2 和 Overlay 共用。
- **曲线工具远程仓库读取**: 曲线工具的远程仓库能力完全在前端实现。它通过 `fetch + localStorage` 读取和缓存一个可配置的远程 `curve_transfer` JSON 地址，不引入新的后端 IPC，也不经由 C++ 代理网络请求。
- **曲线顺序合并**: `curveTool.ts` 在前端对两条曲线的生效折线（含内外死区）采样，生成 `C(x) = Second(First(x))` 的可编辑 polyline。它复用补偿曲线的死区与自适应折线压缩路径，但不执行反函数求解，也不影响 HID 实时数据路径。

---

## 核心组件解析 (In-depth Analysis)

### 1. GamepadHID & Direct HID: 极致轮询性能
作为系统的核心竞争力，`GamepadHID` 提供了超越标准 Win32 消息循环的采集能力。
- **Direct HID 模式**: 使用 `CreateFile(FILE_FLAG_OVERLAPPED)` 以异步 I/O 方式打开设备句柄。
- **独立后台线程**: 专用线程运行 `DirectPollThreadFunc`，通过 `SetThreadPriority(THREAD_PRIORITY_HIGHEST)` 确保调度稳定性。
- **内核缓冲区优化**: 通过 `HidD_SetNumInputBuffers(hRead, 512)` 将驱动层缓冲区从默认的 32 扩充至 512，即便 8000Hz 设备在极端负载下也能做到零丢包。
- **Stats-Only 模式**: 专用线程 `StatsOnlyPollThreadFunc` 仅记录 QPC 时间戳，完全跳过 `ParseHidReport()`（~400 行轴/按钮/IMU 解析），以最低 CPU 开销实现回报率/延迟/抖动统计。前端进入延迟分析视图时自动激活。

### 2. ISteamService: 强解耦服务模式
为了满足“业务逻辑不依赖 Steam SDK”的架构规则，项目采用了**接口抽象模式**。
- **`ISteamService` (Interface)**: 定义了从 Action 读取到成就解锁的所有纯虚接口。
- **`SteamServiceImpl` (Impl)**: 唯一包含 `steam_api.h` 的文件。仅在编译宏 `CM_STEAM_BUILD` 开启时有效。
- **`SteamServiceNull` (Stub)**: 默认实现的空桩，确保 GitHub 公开版在调用相关服务时不会崩溃。
- **Steam Input VDF 安装**: `EnsureSteamInputVdfInstalled()` 是启动期一次性任务。业务层只调用接口；Steam 根目录解析、`AccountID32`、`Steam Controller Configs` 路径和文件复制都封装在 `SteamServiceImpl.cpp` 内。

### 3. IMU & AHRS Pipeline: 姿态感知流程
数据流向：`Raw Sensor` -> `MadgwickAHRS Filter` -> `Quaternion` -> `Three.js Y-up conversion` -> `Frontend`。
- **Madgwick 滤波器**: 使用轻量化 AHRS 算法结合微秒级差分时间戳进行姿态融合。
- **坐标系转换**: 自动处理 DS5/Switch Pro 的 Z-up 物理系统到前端 WebGPU/Three.js 标准的 Y-up 系统变换。

### 4. 设备管理与配对 (Device Pairing)
- **Container ID 匹配**: 利用 Windows 物理容器 GUID 精确关联 HID 与 GameInput。XInput 公共 API 不提供 PnP 路径或 Container ID，不能把 HID Container ID 静态映射到 XInput user index。
- **XInput 单设备消元**: `IG_XX` 只用于识别 XInput 兼容 HID 接口，数字后缀不代表 XInput slot。仅当系统总共只有一个 XInput HID 候选和一个 live slot 时允许 1:1 消元；禁止按路径后缀、枚举顺序或多设备剩余候选配对。
- **歧义降级**: 多手柄下若 HID↔XInput 身份无法证明，运行时保持“统一识别”设置开启但临时关闭跨协议辅助，分别列出 HID、XInput、GameInput 和 Steam Input 设备。前端会提示 Auto 协议绑定不可用；热插拔恢复到可确认状态后自动退出降级。
- **Steam Input 歧义保护**: 数据路由只使用已经绑定到逻辑设备的准确 Steam handle；同类多手柄不会按 VID、家族或第一个候选取 handle。
- **双层数据库 (Two-tier DeviceDB)**:
  - **Tier 1 (Builtin)**: `DeviceDatabase.cpp` 中硬编码的知名设备列表。
  - **Tier 2 (User)**: `%APPDATA%\user_devices.json`。用户在 UI 中修改的名称和布局属性拥有最高优先级。

---

## 🔧 开发规范与关键决策

### JSON 序列化

- 后端所有 JSON 构建统一使用 **RapidJSON**（`include/rapidjson/`，header-only）。
- 禁止使用 `ostringstream`、字符串拼接或手写 JSON 字面量来构造动态数据。
- 向 WebView2 发送消息统一调用 `PostJson(const std::string&)`（定义于 `ControllerMeta.cpp`），该函数负责 UTF-8 → UTF-16 转换并调用 `PostWebMessageAsJson`。
- RapidJSON 头文件并非完整发行包，如遇 `error C1083: 无法打开包括文件`，从 [rapidjson GitHub](https://github.com/Tencent/rapidjson/tree/master/include/rapidjson) 补充对应 `.h` 文件到 `include/rapidjson/` 即可。已知需要手动补充的文件：`encodedstream.h`、`memorystream.h`。

### 性能优化记录

- `GamepadHID`：轴角色映射表（`m_axisRoleMap` / `m_axisIndexMap`）在 `Initialize()` 时构建一次，不在每次 `ParseHidReport()` 中重建。
- `GamepadHID`：`m_leftBuffer`、`m_rightBuffer`、`m_timestamps` 使用 `std::deque` 以获得 O(1) 的头部删除。
- `GamepadHID`：回报率/抖动统计增量更新（每 16 报告更新一次），`GetStateJSON()` 直接读取缓存值。
- `GamepadHID::GetStateJSON()`：在互斥锁内仅拷贝数据，锁外序列化 JSON，减少锁持有时间。
- `GamepadHID` Stats-Only 模式：使用独立 `m_soMutex` 避免与主数据路径争抢。锁内仅做时间戳 push + deque trim + intervals 拷出；`std::sort` 和方差计算在锁外完成，最后短锁写回三个 double 结果。
- `GamepadHID` Direct HID 模式：
  - 后台线程使用 `WaitForMultipleObjects` 等待 overlapped 事件或停止事件，无忙等待。
  - **线程优先级提升**：轮询线程设置为 `THREAD_PRIORITY_HIGHEST` 优先级，减少系统调度延迟，但不会压制音频、网络等关键服务。
  - **内核缓冲扩容**：调用 `HidD_SetNumInputBuffers(512)` 防止高频设备在系统繁忙时被丢包。
  - **一致性时间戳**：时间戳在 `ParseHidReport()` 内部获取，保证每个报告的采集点一致。系统性延迟会在计算回报率时被差分抵消（`interval = ts[i] - ts[i-1]`），获得更稳定的测量结果。
  - `m_mutex` 同时保护主线程和后台线程的状态访问。

- `StickPlot.vue`：静态背景（圆环、网格）渲染到离屏 Canvas，仅在 zoom/offset/主题变化时重绘；`props.points` 使用浅监听（`deep: false`）；`trailBuffer` 使用循环缓冲区。

### 🎮 HID ↔ XInput / GameInput 配对与映射机制

由于一个物理手柄往往同时暴露为多个系统接口，为了聚合各协议优势并避免 UI 重复，程序实施了以下策略：

1. **核心阶段（可验证身份）**:
   利用 `DEVPKEY_Device_ContainerId` 精确关联 HID 与 GameInput。XInput 公共 API 只提供运行时 user index，不返回 PnP 路径或 Container ID，因此 XInput slot 不参与 Container ID 比对。
   HID↔XInput 只在系统总共一个候选 HID 和一个 live slot 时做 1:1 消元；多候选保持协议分离。

2. **多层映射策略 (Mapping Strategy)**:
   在 `MappingMode::Auto`（默认模式）下，映射优先级如下：
   - **ProtocolHandler**: 专用协议（如 Switch Pro, DualSense）优先，支持 IMU 和高级特性。
   - **PlayStation HID**: 针对未识别为专用协议的 Sony 设备应用硬编码布局。
   - **GameInput**: **[优先尝试]** 利用现代系统的 Label 标签进行自动识别。
     - **Xbox 物理保护**: 针对识别为 `isXInputIG` 的设备，为了避开 GameInput 语义索引（如 A 按钮在语义层为索引 2，在硬件层为索引 0）与物理报告读取的冲突，强制应用**硬件物理布局**。
     - **方向轮自动校准**: 自动检测 GameInput 返回的 Hat Switch 基准（Xbox 通常为 One-Based，即北=1）。
   - **XInput IG**: 传统 Xbox HID 布局。
   - **Generic HID**: 最后通过 HID Usage 语义（0x30, 0x31 等）进行通用尝试。

**UI 表现**: 可确认配对时，`GetAllDevices()` 隐藏已合并的底层 XInput slot。多手柄身份歧义时，`device_list.unifiedRecognitionDegraded` 为 `true`，前端弹窗提示 Auto 绑定不可用并显示各协议独立条目；XInput 条目带 user index。设置本身不会被关闭，热插拔恢复到可确认状态后自动重新合并。

### 扳机联动震动

- 前端开关发送 `{ type: "trigger_linkage", enabled: true/false }` 消息。
- 后端 `FlushGamepadData()` 每帧读取扳机值，映射到震动强度（0-65535）并驱动马达：
  - **XInput 配对设备**（`xinputIndex != -1`）：读取 XInput 扳机值（0-255），调用 `g_rumble.SetVibration(left, right, xinputIndex)`。**必须传 `xinputIndex`**，否则默认发到 slot 0，多手柄场景下会震动错误设备。联动条件：`g_triggerVibrationLinkage && hasXInputTriggers`。
  - **纯 HID 设备**（`xinputIndex == -1`，如 Switch Pro Controller）：从 JSON 中读取 `triggerL`/`triggerR` 字段（0-255），归一化后调用 `device->SetVibration(tl, tr)`。Switch Pro 的 ZL/ZR 为数字按键，联动效果为全开/全关。
  - **SteamInput 数据源**：`DataPipeline::InternalSetVibration()` 会把过滤后的左右握把与左右 trigger 四路强度都传给 `SteamService().SetVibration(...)`；`SteamServiceImpl` 在 trigger 通道有值时会调用 `ISteamInput::TriggerVibrationExtended(...)`，否则继续使用 `TriggerVibration(...)`。

### Sony DS4 / DS5 震动支持

DualShock 4（VID `0x054C` / PID `0x05C4` v1、`0x09CC` v2）和 DualSense（VID `0x054C` / PID `0x0CE6` 标准、`0x0DF2` Edge）通过 HID 输出报告驱动震动，无需握手序列。

**初始化**（`InitSonyHid()`）：仅通过 `CreateFileW` 打开可写 HID 句柄，无需任何握手。

**DS4 输入报告解析（私有协议）**：

DS4 使用私有 HID 报告格式，无法通过通用 `HidP_GetUsageValue` 解析。`HidProtocolDS4::ParseReport()` 直接解析原始字节：

- **USB Report ID `0x01`（64 字节）**：
  ```
  [0]=0x01  Report ID
  [1]=LX    左摇杆 X (0=左, 128=中, 255=右)
  [2]=LY    左摇杆 Y (0=上, 128=中, 255=下)
  [3]=RX    右摇杆 X
  [4]=RY    右摇杆 Y
  [5]       D-PAD (低4位, Hat Switch 0-8) + 面部按钮 (高4位: Square/Cross/Circle/Triangle)
  [6]       肩键 (L1/R1/L2/R2) + L3/R3 + Share/Options
  [7]       PS按钮 (bit0) + 触摸板点击 (bit1) + 计数器 (bit[7:2])
  [8]=L2    左扳机模拟量 (0-255)
  [9]=R2    右扳机模拟量 (0-255)
  [10-11]   时间戳 (uint16, 每报告+188, 周期1.25ms)
  [12]      温度
  [13-18]   陀螺仪 X,Y,Z (int16 each, ±2000°/s, scale 16.4)
  [19-24]   加速度计 X,Y,Z (int16 each, ±8g, scale 8192)
  [30]      电池电量 (低4位: 0-11) + 充电状态 (bit4)
  [34-42]   触摸板数据 (双指, 12位坐标, active-low ID)
  ```

- **蓝牙 Report ID `0x11`（78 字节）**：
  ```
  [0]=0x11  Report ID
  [1]=0xC0  Flags/sequence
  [2]=0x00  Tag
  [3]=LX    左摇杆 X (数据从这里开始，与USB布局相同)
  [4]=LY    左摇杆 Y
  [5]=RX    右摇杆 X
  [6]=RY    右摇杆 Y
  [7]       D-PAD + 面部按钮
  [8]       肩键 + L3/R3 + Share/Options
  [9]       PS按钮 + 触摸板点击 + 计数器
  [10]=L2   左扳机模拟量
  [11]=R2   右扳机模拟量
  [12-13]   时间戳
  [14]      温度
  [15-20]   陀螺仪 X,Y,Z
  [21-26]   加速度计 X,Y,Z
  [32]      电池电量 + 充电状态
  [36-44]   触摸板数据
  [75-78]   CRC-32 (over bytes [0-74])
  ```

**协议解析约束**：
- IMU 陀螺仪轴顺序遵循 psdevwiki 的 X,Y,Z；不要采用 controllers.fandom.com 的旧 X,Z,Y 顺序。
- 蓝牙报告有 2 字节头（`[1]=0xC0, [2]=0x00`），数据从 `[3]` 开始，相对 USB 偏移 +2。
- 触摸板使用双指 12 位坐标，范围 X: 0-1919、Y: 0-942。
- USB 与蓝牙的电池电量格式统一解析。

**DS4 输出报告（震动/LED）**：

- **USB Report ID `0x05`（32 字节）**：
  ```
  [0]=0x05  Report ID
  [1]=0xFF  valid_flag0（启用震动 + LED）
  [2]=0x00  reserved
  [3]=0x00  reserved
  [4]       右马达（弱/小，0-255）
  [5]       左马达（强/大，0-255）
  [6-8]     LED RGB
  ```

- **蓝牙 Report ID `0x11`（78 字节）**：
  ```
  [0]=0x11  Report ID
  [1]=0xC0  Flags
  [2]=0x20  Tag (output)
  [3]=0xFF  Rumble enable mask
  [4-5]     Reserved
  [6]       右马达 (weak)
  [7]       左马达 (strong)
  [8-10]    LED RGB
  [75-78]   CRC-32 (over bytes [0-74])
  ```

**DS5 输出报告（Report ID `0x02`，48 字节，USB）**：

```
[0]=0x02          Report ID
[1]=0xFF          valid_flag0（启用所有功能）
[2]=0xF7          valid_flag1（灯条 + 玩家 LED + 静音 LED）
[3]               右马达（0-255）
[4]               左马达（0-255）
...
[40]=0x02         valid_flag2 (LIGHTBAR_SETUP_CONTROL_ENABLE)
[42]=0x02         lightbar_setup (enable LEDs)
[44]              玩家指示灯 (5-bit mask)
[45]              灯条 R (0-255)
[46]              灯条 G (0-255)
[47]              灯条 B (0-255)
```

**DS5 蓝牙输出报告（Report ID `0x31`，78 字节）**：

与 USB 相同的 47 字节 common 区域，但包裹在 BT 帧中：

```
[0]=0x31          Report ID
[1]               序列号标签 (upper nibble: seq counter 0-15)
[2]=0x10          DS_OUTPUT_TAG
[3..49]           common 47 字节（同 USB [1..47]）
[50..73]          padding
[74..77]          CRC32 校验和
```

**CRC32 计算**：seed 字节 `0xA2`（BT 输出 HID header），计算范围为 `[0xA2, buf[0..73]]` 共 75 字节。

**关键陷阱**：

- **必须用 `WriteFile`（中断传输），禁止用 `HidD_SetOutputReport`（控制传输）**。后者会触发 DS4 固件重置，导致设备断连。
- **DS4 马达从 `buf[4]` 开始，不是 `buf[3]`**。`buf[3]` 是 reserved 字节，写入马达值会被静默忽略，`WriteFile` 仍返回成功。
- `WriteFile` 返回成功只代表数据进入 USB 驱动缓冲区，不代表设备固件正确响应，调试时必须验证物理震动。

### Switch Pro Controller 专项支持

Nintendo Switch Pro Controller（VID `0x057E` / PID `0x2009`）的 HID 描述符与实际报告数据不匹配，`HidP_GetUsageValue` 返回垃圾数据。实现上完全绕过通用 HID 解析路径，采用专用原始字节解析器。

**初始化流程**（`HidProtocolSwitchPro::OnInitialize()`）：

1. 通过 `CreateFileW` 打开可写 HID 句柄（`m_hidWriteHandle`）；USB 初始化另外打开一个临时 overlapped 只读句柄，在第一条命令发送前挂起 `ReadFile`，初始化结束后立即关闭。
2. USB 连接按 Nintendo 标准顺序发送 `0x80 0x01` 连接状态/MAC 请求、`0x02` 握手、`0x03` 3M 波特率、`0x02` 握手确认与 `0x04` no-timeout 命令。每一步只在收到匹配的 `0x81` ACK 后推进；因固件可能不回复 `0x04`，随后用无副作用且会回复的 `0x33` 子命令确认 UART 通道已就绪。
3. USB / Bluetooth 都发送子命令 `0x03 0x30`，切换到全量输入模式（Report ID `0x30`）；USB 路径等待匹配的 `0x21` ACK。
4. 发送子命令 `0x40 0x01` 启用 IMU，再通过 `0x10` 逐项读取摇杆和 IMU 校准数据。USB 路径按 SPI 地址等待并直接解析对应 `0x21` 回复；摇杆使用 `0x603D` 工厂校准，并在 `0x8010/0x801B` magic 有效时应用 `0x8012/0x801D` 用户校准；IMU 使用 `0x6020` 工厂校准，并在 `0x8026` 的 `B2 A1` magic 有效时用用户加速度计原点和陀螺仪零偏覆盖工厂值。
5. 写命令成功只表示初始化请求已提交；USB 初始化由 ACK 驱动并带有限超时/重试，只有目标摇杆校准已应用且收到真正的 `0x30` 状态报告后，处理器才会标记为 fully initialized。临时读取只存在于一次性初始化，不进入稳态高频采集路径。

**报告路由**（`ParseHidReport()` 早返回）：

- Report `0x3F`（默认低频）→ `ParseSwitchProReport0x3F()`
- Report `0x30`（全量，初始化后）→ `ParseReport0x30()`
- Report `0x21`（子命令回复）→ 先按 SPI 地址解析摇杆/IMU 校准 ACK，再按标准状态偏移解析摇杆/按键；不送入 IMU 三采样解析器
- Report `0x31` / `0x32` / `0x33` → 按标准状态/IMU 报告处理，不作为 SPI 子命令回复
- Report `0x81`（USB 握手 ACK）→ 作为无状态协议回复消费，不写入摇杆样本，也不记录为未知报告

**摇杆字节布局**（Report `0x30`，12-bit 打包）：

- 左摇杆：字节 6-8；右摇杆：字节 9-11
- 解包：`lx = report[6] | ((report[7] & 0x0F) << 8)`，`ly = (report[7] >> 4) | (report[8] << 4)`
- 归一化使用用户校准或工厂校准的中心点与中心上下偏移；`0x30` 的 12-bit Y 轴不在后端额外取反，前端绘图层负责将逻辑 Y 正方向显示到屏幕上方。

**IMU 校准与修正**：

- 工厂区 `0x6020..0x6037` 提供三轴加速度计原点/灵敏度和陀螺仪零偏/灵敏度；用户区 `0x8026..0x8039` 只覆盖加速度计原点与陀螺仪零偏，灵敏度仍来自工厂区。
- 加速度计按轴使用 `4 / (sensitivity - origin)` 换算为 G；陀螺仪先减硬件零偏，再按 `936 / (sensitivity - offset)` 换算为 °/s。工厂数据缺失或无效时保持原有 `0.000244 G/count` 与 `0.070 °/s/count` 回退值。
- 硬件校准在 Joy-Con / Pro 坐标重排之前完成；随后 `GamepadHID` 的 Madgwick AHRS 仍叠加已有的启动或手动陀螺仪零偏修正，不改变用户保存的工具侧校准流程。

**震动**：`SetVibration()` 通过 Report ID `0x10` 发送 HD Rumble 数据包，编码高频带（~320Hz）和低频带（~160Hz）。

**回报率**：受 Nintendo 固件限制，约 60Hz，无法通过软件提升。

---

## 📡 通信协议

### 后端推送 (gamepad_data)

后端默认每 8ms（约 125fps）推送一次当前积累的数据，设置页可切换 1/2/4/8ms。实时模式由活动 HID 报告触发，最高 8000Hz。若手柄回报率为 1000Hz，8ms 消息可包含约 8 个采样点。

```json
{
  "type": "gamepad_data",
  "connected": true,
  "dataSource": "hid",
  "protocol": "DualSense (HID)",
  "reportRate": 1000.0,
  "latency": 1.0,
  "jitter": 0.05,
  "buttons": 4096,
  "triggerL": 0,   // 0-255
  "triggerR": 0,
  "axes": [0.0, 0.0, 0.0, 0.0], // 当前轴归一化值 [LX, LY, RX, RY]
  "leftStick": [
    {"x": 0.0012, "y": -0.0034, "t": 1708012345678},
    ...
  ],
  "rightStick": [ ... ],
  "gameInputActive": true,
  "vibrationLeft": 32768,
  "vibrationRight": 0,
  "hasIMU": true
}
```

### 前端指令 ( rumble )

前端控制手柄震动强度。

```json
{
  "type": "rumble",
  "left": 32768, // 0-65535
  "right": 0
}
```

### 后端日志推送 ( log )

后端推送实时的调试信息或错误日志。

```json
{
  "type": "log",
  "level": "info", // "info" | "warn" | "error" | "debug"
  "message": "[GamepadManager] Discovered HID Device: ..."
}
```

---

## 📋 完整 IPC 消息参考

### 前端 → 后端

| `type`                    | 触发场景                     | 关键字段                                |
| ------------------------- | ---------------------------- | --------------------------------------- |
| `frontend_ready`          | 前端 Vue 挂载完成            | —                                       |
| `rumble`                  | 用户操作震动滑块 / 测试套件  | `left: 0-65535`, `right: 0-65535`       |
| `trigger_linkage`         | 用户切换扳机联动震动开关     | `enabled: boolean`                      |
| `open_url`                | 用户点击外部链接             | `url: string`                           |
| `select_device`           | 用户在顶栏切换手柄           | `id: string`（设备路径）                |
| `get_device_detail`       | 用户打开设备检测面板         | —                                       |
| `get_debug_report`        | 用户请求调试报告             | —                                       |
| `set_hid_monitor_enabled` | 进入/离开 HID Monitor 页面   | `enabled: boolean`                      |
| `get_hid_monitor_snapshot`| 手动刷新 HID 监视快照        | —                                       |
| `probe_hid_feature_reports` | 手动探测 feature report    | —                                       |
| `save_settings`           | 主 WebView 设置镜像自动保存 / 需要显式保存前端设置时 | `data: string`（JSON 序列化的设置对象） |
| `load_settings`           | 主 WebView 启动预热前端设置时 | —                                       |
| `save_bg_image`           | 用户上传背景图               | `data: string`（base64 data URL）       |
| `load_bg_image`           | 应用启动时                   | —                                       |
| `get_overlay_info`        | 设置页面加载时               | —                                       |
| `set_overlay_server`      | 设置页面开关切换；启动时     | `enabled: boolean`                      |
| `update_overlay_theme`    | 用户切换主题；启动时         | `theme: "dark" \| "light"`              |
| `set_theme`               | 前端应用深浅主题模式时       | `theme: "dark" \| "light"`              |
| `update_overlay_settings` | maxSamples 变化时；启动时    | `maxPoints: number`                     |
| `create_desktop_overlay`  | 用户在 Overlay 设置页新建桌面浮窗 | `templateId: "sticks" \| "gamepad" \| "motion"` |
| `update_desktop_overlay`  | 用户切换桌面浮窗模板        | `id: string`, `templateId?`             |
| `delete_desktop_overlay`  | 用户删除桌面浮窗保存项       | `id: string`                            |
| `list_desktop_overlays`   | Overlay 设置页加载时         | —                                       |
| `desktop_overlay_scale_step`   | 用户在设置页点击 `-10% / +10%` | `id: string`, `direction` |
| `desktop_overlay_apply_scale`  | 用户在设置页输入比例值 | `id: string`, `scale` |
| `clear_app_data`          | 用户点击"清除数据"并确认     | —；后端会先安排正常退出，再由辅助清理模式按 `.cm-instance` 标记限定范围删除当前实例数据，默认实例保留 `instances` 子树 |
| `check_update`            | 用户在设置中手动触发更新检测 | —                                       |
| `start_download_update`   | 更新弹窗启动自动下载         | `useMirror: boolean`；不接受 URL        |
| `cancel_download_update`  | 用户取消当前下载             | —                                       |
| `apply_update`            | 用户应用已完成校验的更新     | —                                       |
| `set_steaminput_mode`     | 用户在设置中切换 Steam 源模式 | `enabled: boolean`                      |
| `unlock_frontend_achievement` | 前端观察到已注册成就条件达成 | `achievement: string`；后端白名单映射后调用 `SteamService().UnlockAchievement(...)` |
| `set_lightbar`            | 用户设置 DualSense 灯条颜色 | `r: 0-255`, `g: 0-255`, `b: 0-255`     |
| `set_player_led`          | 用户设置 DualSense 玩家灯   | `mask: 0-31`（5-bit LED 掩码）          |
| `set_imu_streaming`      | 开启或关闭 IMU 数据推送     | `enabled: boolean`                      |
| `set_polling_mode`        | 切换输入采集模式             | `mode: "wm_input" \| "direct_hid" \| "stats_only"` |

### 后端 → 前端

| `type`                | 触发场景                                                | 关键字段                                                                                                                                                                                        |
| --------------------- | ------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `gamepad_data`        | 默认每 8ms 定时刷新；可配置 1/2/4/8ms，实时模式按活动 HID 报告触发 | `connected`, `deviceName`, `reportRate`, `latency`, `jitter`, `buttons`, `triggerL`, `triggerR`, `leftStick[]`, `rightStick[]`, `dataSource`, `protocol`, `vibrationLeft`, `vibrationRight`, `touchpad[]`, `batteryPercent`, `batteryCharging`, `steamInputType` |
| `gamepad_data` (stats_only) | 默认每 8ms 定时刷新；可配置 1/2/4/8ms       | `type`, `statsOnlyMode: true`, `deviceName`, `reportRate`, `latency`, `jitter`, `pollingWindow`, `useMedianCalculation` |
| `imu_state`           | IMU Streaming 开启时推送                                | `quaternion: [x,y,z,w]`, `accelerometer: [x,y,z]`, `gyroscope: [x,y,z]`                                                                                                                          |
| `steam_status`        | 响应 `frontend_ready`、`load_settings` 或 Steam 状态刷新   | `available: boolean`, `isSteamBuild: boolean`, `steamInputDataMode: boolean`, `steamInputActive: boolean`, `controllerCount: number`, `controllers: [{handle, type}]`                         |
| `log`                 | 后端日志事件                                            | `level: "info"\|"warn"\|"error"\|"debug"`, `message: string`                                                                                                                                    |
| `device_list`         | 设备插拔时；`select_device` 响应时；`frontend_ready` 时 | `devices: [{name, id, dataSource, steamType}]`, `selectedId: string`                                                                                                                            |
| `device_detail`       | 响应 `get_device_detail`                                | `data: []`（设备详情数组）                                                                                                                                                                      |
| `debug_report`        | 响应 `get_debug_report`                                 | `data: {}`（原始调试 JSON）                                                                                                                                                                     |
| `hid_monitor_data`    | HID Monitor 开启后按需/节流推送                         | `data: { device, runtime, rawInputReport, buttons, axes, descriptors, protocolNotes }`                                                                                                         |
| `hid_monitor_probe_result` | 响应 `probe_hid_feature_reports`                    | `data: { featureReports[], errors[], timestampUs }`                                                                                                                                             |
| `settings_data`       | 响应 `load_settings`                                    | `data: string`（JSON 序列化的设置对象，可能为空）                                                                                                                                               |
| `update_check_result` | 响应 `check_update` ；启动时自动检测完成                | `status: "idle"\|"available"\|"up_to_date"\|"error"`, `currentVersion`, `latestVersion`, `releaseUrl`, `releaseNotes`, `downloadUrl`, `autoUpdateAvailable` |
| `update_download_progress` | 已校验元数据的后台下载进行中 | `downloaded`, `total`, `progress` |
| `update_download_complete` | 文件长度、SHA-256 与 PE 校验全部通过 | —；临时文件路径不暴露给前端 |
| `update_download_cancelled` | 下载线程确认取消并清理临时文件 | — |
| `update_download_error` | 下载、校验或更新助手准备失败 | `error: string` |
| `desktop_overlay_list` | 响应 `list_desktop_overlays`                           | `items: [{ id, templateId, route, x, y, width, height, alwaysOnTop }]`                                                                                                                          |
| `desktop_overlay_state_changed` | 响应桌面浮窗创建 / 更新 / 删除 / 缩放结束 | 与 `desktop_overlay_list` 相同                                                                                                                                                                   |

### 自动更新安全边界

- `UpdateChecker` 只从 `api.github.com` 获取 Release 元数据，并只选取名称精确为 `ControllerMeta.exe` 的资源。
- GitHub 返回的 `size` 与 `digest` 是自动安装的信任条件；缺少任一字段时仅保留手动下载。
- 下载器仅允许 HTTPS GitHub 资源主机，以及用户明确选择镜像时的 `ghfast.top`。所有重定向都会重新校验协议和主机。
- `UpdateDownloadState` 按 `idle → downloading → ready → applying` 管理，候选元数据、取消令牌、generation 和已校验路径由同一互斥量保护。
- `UpdateInstaller` 先把已校验包从系统临时目录复制到目标 EXE 旁的唯一暂存路径，保证后续替换发生在同一卷；随后当前 EXE 的临时可信副本在应用初始化和单实例检查之前进入内部 `--apply-update` 模式，等待旧 PID 退出，再通过 `MoveFileExW` 替换和重启。失败路径会清理同卷暂存文件，并将 Win32 错误码写入 `%TEMP%\ControllerMeta_updater.log`。

### Desktop Overlay 窗口管理

- 新增 `DesktopOverlayWindowManager`，统一管理多个原生 Win32/WebView2 桌面浮窗实例。
- 每个 `DesktopOverlayWindow` 都直接导航到本地 overlay URL（例如 `http://localhost:<port>/?desktop-overlay=1&overlay-id=desktop_overlay_1#overlay`），因此运行时数据继续复用 `OverlayServer` 的 SSE 广播。
- 桌面浮窗宿主会为 WebView2 开启 `IsNonClientRegionSupportEnabled`，前端再用页面内 `app-region: drag` 区域承担窗口拖拽，而不是靠宿主留白边框。
- 桌面浮窗配置由 `SettingsManager` 持久化到 `desktop_overlays`，在应用启动后自动恢复。
- 桌面浮窗缩放不再依赖 `WS_THICKFRAME`；浮窗自身只保留拖拽条，尺寸控制统一收敛到设置页的比例输入框和 `-10% / +10%` 按钮，原生层负责按模板默认比例应用尺寸。
- 运行态管理已收敛为“存在即显示”：不再保存锁定、隐藏、聚焦等额外状态，删除配置项时才会真正关闭对应浮窗。

### HID Monitor 隔离设计

- 新增 `HidMonitorService` 单例，职责仅限 HID 监视页面的数据收集、节流推送和手动探测请求处理。
- 服务默认关闭；只有前端切到 `HID Monitor` 页面时才通过 `set_hid_monitor_enabled` 启动。
- `GamepadHID` 只负责维护“最新一帧”的监视原料（raw input report、按钮 usage、Consumer Control、Hat、轴快照、caps 缓存），不把这些大对象塞进常规 `GetStateJSON()`。
- `HidMonitorService` 在独立线程中对最新快照做节流序列化，并通过专用 IPC 发给前端；因此原有 `WM_INPUT -> ParseHidReport -> gamepad_data` 热路径保持不变。
