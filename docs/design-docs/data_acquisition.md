# 手柄数据采集与推送机制

本文档详细介绍了 ControllerMeta 后端如何从硬件采集数据，并将其实时推送至前端（WebView2）及第三方应用（SSE）的技术实现。

---

## 🛠️ 数据采集层 (Data Acquisition)

系统采用 **多源输入 (Multi-source Input)** 策略，通过融合不同 API 的优势来换取最高的性能和精度。

### 1. HID (原始输入 / 高频采样)

这是系统的**核心性能来源**。系统支持两种 HID 采集子模式，可在设置界面切换：

#### 设备发现与启动隔离

- `GamepadManager::Register()` 只注册 Raw Input 并标记初始扫描；`GetRawInputDeviceList`、SetupAPI 以及 DS/Switch 协议初始化均由现有 `MonitorThread` 串行执行。
- `WM_INPUT` 遇到未知句柄、`GIDC_ARRIVAL` 收到热插拔事件时只提交去重后的发现请求，不在 UI 消息处理器内访问可能阻塞的设备驱动。
- 未知句柄在后台执行 Switch 初始化时，`WM_INPUT` 会逐条检查批量报告，仅把 Nintendo `0x21` SPI 校准回复复制到每句柄/generation 最多 16 条的临时队列；设备发布前在管理器锁外重放全部回复。旧 generation 的失败清理不会删除重连 generation 的回复，队列在发布失败、拔出或 generation 变化时清理，正常已发布设备路径不经过该缓存。
- 每个 HID 句柄维护 generation。拔出事件先递增 generation；后台初始化仅在发布前再次校验，防止拔出重连或句柄复用产生幽灵设备。
- 管理器在锁外执行报告解析、数据序列化和 HID 监视时持有设备 `shared_ptr` 快照。拔出只会先撤销设备的可发现性；已开始的工作保有对象直至完成，避免热插拔期间的悬空指针访问。
- Consumer Control 页不再展开描述符给出的 usage 范围，而使用 `HidP_MaxUsageListLength` 获取容量并限制为 64，避免 `USAGE` 在 `0xFFFF` 回绕或恶意描述符触发超大分配。
- 后台发现产生的日志/IPC 通过窗口消息回到 UI 线程，再访问 WebView2 STA 对象。

#### 1a. WM_INPUT 模式（默认）

- **采集方式**: 通过 Win32 `WM_INPUT` 消息订阅手柄设备的原始输入报告。
- **关键函数**: `GetRawInputData` 获取 `RAWHID` 结构。
- **处理逻辑**:
  - 接收原始报文 (Raw Report) 后，由 `GamepadHID` 类调用 `HidP_GetUsageValue` 或 `HidP_GetButtonCaps` 解析。
  - **高频采样**: 直接监听内核级的输入事件，支持高达 8000Hz 的采样率探测。
- **批量投递优化**: Windows 可能一次投递多个 HID 报告（`dwCount > 1`），尤其是高频设备（4kHz/8kHz）。为避免所有报告被打上相同的时间戳（导致虚假的高回报率如 19000Hz），系统会：
  1. 获取当前时间戳（最后一个报告到达的时刻）
  2. 使用设备的缓存回报率估算报告间隔
  3. 为每个报告反向分配估算的时间戳（最旧的报告时间戳 = 当前时间 - 剩余报告数 × 间隔）
  4. 保持时间戳的单调性和合理间隔，确保回报率计算准确
- **数据类型**: 摇杆坐标 (X/Y)、按键位掩码 (Buttons)、拨轮/陀螺仪等原始数据。
- **Switch IMU 校准**: Nintendo `0x6020` 工厂 IMU 校准和有效 `0x8026` 用户原点/零偏会在每个样本进入坐标重排前按轴应用；之后继续进入现有 Madgwick AHRS 启动/手动零偏修正。SPI `0x21` 回复只参与校准解析，不生成伪 IMU 样本；校准缺失或无效时使用原有固定比例回退。
- **延迟来源**: Windows 消息队列调度引入约 1–3ms 额外抖动。

#### 1b. Direct HID 模式（低延迟）

- **采集方式**: `CreateFile(FILE_FLAG_OVERLAPPED)` + `ReadFile` 在独立后台线程上直接读取 HID 报告。
- **核心类**: `GamepadHID::StartDirectPoll()` / `StopDirectPoll()` / `DirectPollThreadFunc()`。
- **线程优化**: 轮询线程通过 `SetThreadPriority(THREAD_PRIORITY_HIGHEST)` 提升至高优先级（实时级别，但不会压制系统关键服务），减少调度延迟。
- **内核层缓冲**: 调用 `HidD_SetNumInputBuffers(512)` 将驱动层 input buffer 深度扩展至 **512**。这为 8000Hz (每毫秒 8 个包) 的极速设备提供了约 64ms 的系统阻塞容错余量，在大负载下不丢失原始报告。
- **时间戳策略**: 时间戳在 `ParseHidReport()` 内部通过 `QueryPerformanceCounter()` 获取。虽然由于系统调度存在微小打点延迟，但因为每个报告都经历相同的处理链路，计算回报率时使用的时间间隔差分（`ts[i] - ts[i-1]`）会自动抵消这一系统性延迟。
- **自动回退机制 (Focus Fallback)**: 
  - **问题**: Xbox One/Series 在蓝牙模式下会将 HID 报告锁定在当前焦点窗口。如果 WebView2 获得焦点，后台 ReadFile 句柄将停止输出。
  - **对策**: `GamepadManager::ProcessInput` 会实时监测 Direct HID 线程的活跃度。如果 500ms 内无数据推送，系统将自动切回 `WM_INPUT` 链路。这一过程对用户完全透明，确保在点击界面或切换窗口时采集不中断。
- **适用场景**: 超高回报率（1000Hz / 4000Hz / 8000Hz）手柄的延迟测量与回报率稳定性分析。

#### 1c. Stats-Only 模式（极致轻量回报率检测）

- **采集方式**: 与 Direct HID 共用 `CreateFile(FILE_FLAG_OVERLAPPED)` + `ReadFile` 基础设施，但完全**跳过报告内容解析**。
- **核心线程**: `GamepadHID::StatsOnlyPollThreadFunc()`。每次 ReadFile 完成后仅调用 `QueryPerformanceCounter()` 记录微秒级时间戳，不调用 `ParseHidReport()`。
- **统计计算**: 每 16 个报告增量更新一次。锁内仅做时间戳 push + deque trim + intervals 拷出；`std::sort` 和方差计算在锁外完成，短锁写回最终结果。
- **独立数据成员**: 使用 `m_so*` 前缀的专用成员和独立 `m_soMutex`，与正常模式的统计数据完全隔离，零互相干扰。
- **JSON 输出**: `GetStatsOnlyJSON()` 仅返回 `reportRate`、`latency`、`jitter` 等统计字段，不包含按键/摇杆/IMU 数据。`DataPipeline` 中以 Route 0 短路路径处理，跳过所有 metadata injection。
- **前端集成**: `LatencyView.vue` 进入时会按当前数据源自动切换采样口径：`auto` 走 `set_acquisition_mode: stats_only`，`gameinput` 走 `set_gameinput_stats_only_mode`，显式 `xinput` 则继续使用自己的 provider 统计链路而不伪装成 HID stats-only；退出时恢复用户之前的模式。
- **适用场景**: 前端延迟分析视图中的高精度回报率检测，以最低 CPU 开销获取纯统计数据。

#### 模式对比

| 对比项     | WM_INPUT（传统）             | Direct HID（推荐 / 低延迟）  | Stats-Only（极致轻量） |
| ---------- | ---------------------------- | ---------------------------- | ---------------------- |
| 额外延迟   | 1–3ms（消息队列调度）        | < 0.1ms（硬件限制为主）      | < 0.1ms                |
| 兼容性     | 较佳（作为兼容性回退）       | HID 设备（需可打开文件句柄） | 同 Direct HID          |
| 时间戳精度 | 受消息队列影响               | 报告到达即时打点             | 报告到达即时打点       |
| 报告解析   | 完整（轴/按钮/IMU）          | 完整（轴/按钮/IMU）          | **无**（仅记录时间戳） |
| CPU 开销   | 中                           | 中                           | **极低**               |
| 适用场景   | 兼容回退、日常使用           | 推荐日常使用、高精度测试     | 纯回报率统计检测       |
| 切换方式   | 设置 → 输入与采样 → 模式切换 | 设置 → 输入与采样 → 模式切换 | 进入延迟分析视图自动激活 |

### 2. XInput (稳定性 / 马达反馈)

- **采集方式**: 显式 `XInput` 数据源现在固定为 `Polling`，由 `XInputDataProvider` 使用独立高频线程主动调用 `XInputGetState`。
- **关键函数**: `XInputGetState`。
- **作用**:
  - 为 Xbox 系列手柄提供最稳定的标准协议支持。
  - 负责驱动马达震动 (`XInputSetState`)。
- **显式数据源**: 当用户把逻辑 HID 手柄切到 `XInput` 数据源时，后端会通过 `XInputDataProvider` 读取已配对的真实 XInput slot，并独立输出按钮、摇杆、LT/RT、回报率、抖动和延迟样本。
- **统计口径**: `XInputDataProvider` 会分开记录两类频率：
  - `samplingRate`: 线程/刷新链路实际调用 `XInputGetState` 的频率。
  - `reportRate`: 仅在 `dwPacketNumber` 变化时推进的“有效状态更新频率”，用于尽量逼近 XInput 层真正产生新状态的节奏。
- **限制说明**: `dwPacketNumber` 只在状态变化时递增，因此 `reportRate` 仍不是底层物理 USB/HID 回报率，只是比“纯 API 调用频率”更接近 XInput 可观测到的新状态输出。
- **数据类型**: 核心 A/B/X/Y 按键、标准化的摇杆值、震动状态。

### 3. Microsoft GameInput (高精度扳机 / IMU)

- **方式**: 显式 `GameInput` 数据源支持两种采集模式：
  - `Polling`: 独立高频线程主动采样。
  - `Callback`: 使用 `RegisterReadingCallback` 的系统事件驱动，直接消费 callback 传入的 `IGameInputReading` 与其微秒级 timestamp，并通过 `GetNextReading()` 按需排空 backlog。
- **关键函数**: `IGameInputReading::GetGamepadState` / `GetSensorsState`。
- **统计口径**: `Polling / Callback` 两条路径都按 `IGameInputReading` identity 判断“是否为新包”。重复读到同一条 reading 时只更新当前状态快照，不再推进 `reportRate / jitter / latency / stick samples`。
- **作用**:
  - **独立扳机**: 获取 LT/RT 的 0.0 - 1.0 精确浮点值。
  - **全量运动传感器**: 通过 `v3` 接口直接获取高精度的加速度、角速度及姿态四元数状态。
- **数据类型**: LT/RT 线性数据、加速度计、陀螺仪、姿态四元数。

### 4. Steam Input (测试流与高级行为)
 
- **采集方式**: 基于 Action 机制的动作拉取。
- **核心类**: `SteamServiceImpl` 实现接口，`SteamInputDataProvider` 负责适配。
- **作用**:
  - 深度分析手柄在开启“Steam 配置器”后的响应特性。
  - 绕过原始 HID 解析逻辑，直接读取经过 Steam 转换后的逻辑数据。
- **SteamInput-only 设备**: 若 Steam Input 能枚举到控制器 handle，但系统没有可用的 HID/XInput/GameInput 逻辑设备与之匹配，`GamepadManager` 会创建 `SteamInput\<handle>` 逻辑设备，专门用于 Steam Controller 等特殊设备。
- **状态告警**: `DataPipeline::PostSteamStatus()` 会把 `steamInputActive` 与 `controllerCount` 推给前端。主界面收到非零控制器数量时会弹出一次告警，说明 Steam Input 可能拦截原生 HID / XInput / GameInput，并影响 HID 震动、扳机合轴等检测项目；若 `SINPUT` 数据源不可用但用户点击该按钮，则提示需要先在 Steam 中开启 Steam Input 并重启程序。
- **采样节奏**: 由 UI 线程的全局刷新定时器驱动 `RunFrame()`（默认 8ms，约 125Hz；可配置 1/2/4/8ms）。该频率不代表物理硬件回报率，Steam Action 状态的实际更新节奏仍由 Steam 决定。

---

## 🔄 同步与分发层 (Syncing & Data Pipeline)

由于同一个物理手柄会同时出现在多种 API 中，系统通过 **DataPipeline** 单例进行全局调度。

### 1. 多层级配对 (Matching)

- **Container ID**: 对于支持 GameInput 的 Xbox 和通用控制器，使用真实容器 ID 精确关联 HID 与 GameInput。XInput slot 本身不伪造 Container ID。
- **IG_XX 标记**: `IG_` 仅表示 XInput 兼容接口；后缀数字属于驱动接口标记，不是 XInput user index，不能用于静态绑定。
- **单设备消元**: 仅当系统中总共一个 XInput HID 候选、一个 live XInput slot 时允许 1:1 消元。两个或更多候选时不做路径、顺序或“剩余一对”猜测。
- **临时协议分离**: 多手柄 XInput 身份歧义时，运行时关闭 Auto 跨协议按钮、扳机采样和 Steam handle 辅助，并像关闭统一识别一样分别发布各协议设备。该状态不修改持久化设置，身份重新变得可确认后自动恢复。震动输出按真实非空 Container ID 精确查找 GameInput，不依赖有歧义的 XInput 配对，因此用户仍可测试目标设备的四个马达；用户主动关闭统一识别时，HID 条目继续遵守协议分离边界。
- **Steam handle 匹配**: 读取和输出只认逻辑设备上已经准确绑定的 handle；不存在准确 handle 时保持独立 SteamInput 设备，不使用 VID/家族兜底路由。

### 2. 路由分发 (Routing & Delivery)

在每帧 `FlushGamepadData()` 和 `FlushIMUData()` 中，DataPipeline 根据当前模式路由数据：

- **输入流路由**:
  - **Auto 路径**: 默认路径。读取逻辑设备自身的默认输出；对 Xbox 类 HID 设备，继续保留 HID 主路径 + `GameInput / XInput` 扳机/能力补强。
  - **协议分离路径**: 当“设备统一识别”关闭时，HID、XInput、GameInput 与 Steam Input 条目各自走自己的采集路径。HID 条目不会读取 GameInput 扳机补强，也不会通过 XInput resolved slot 兜底；Steam VID/PID 匹配、GameInput rumble 和 active-source latency 控制同样会被锁在当前协议边界内。
  - **XInput 路径**: 路由至 `XInputDataProvider`，并复用设置页里的扩展输入轮询间隔。
  - **GameInput 路径**: 路由至 `GameInputDataProvider`，使用自己的 `Polling / Callback` 采集模式，以及同一张轮询间隔卡片里的间隔配置。
  - **SteamInput 路径**: 路由至 `SteamInputDataProvider`，优先使用逻辑设备自带的 Steam handle；旧的 VID/PID 匹配只作为兼容兜底。
- **IMU 传感器路由**: 自动判定关联的数据源。如果是 GameInput 设备则调用 `GetSensorsState`，若是 Steam 设备则调用 `GetMotionData`。
- **集中式指令下发**: 震动、灯光、LED 统一由 Pipeline 处理。它会自动判断当前是否需要优先路由至 Steam API，或是直接写入 HID/GameInput 端口；当当前走 SteamInput 时，Pipeline 会把左右握把与左右 trigger 四路震动强度完整传给 Steam 服务。

#### 震动输出与热插拔会话

- `GameInputHelper` 在同一容器内选择能力更完整的唯一震动端点；评分相同的多个端点拒绝猜测，不按枚举顺序、VID/PID 或 XInput 槽位选另一只设备。每次 GameInput 连接产生新代次，旧代次的强度和停止包都不能写入新连接。
- 四通道指令保留独立的握把和扳机值。发送前按 `supportedRumbleMotors` 逐路清零不支持的扳机通道，避免 GameInput 将缺失的扳机马达模拟为握把震动；不限定微软 VID，能力漏报时也不试探发送扳机强度。无马达能力的设备仍允许双通道协议回退，已提交的输出保留停止包。`SetRumbleState` 返回 `void`，提交成功不能当作实体马达已执行的确认。
- 原生 GameInput 条目在协议分离模式下也使用完整四通道；不会退回把握把镜像到扳机的双参兼容接口。普通滑杆的镜像联动也进入同一四通道变更检测，确保从纯扳机回放切回停止时立即发送零值。
- `DataPipeline` 把强度缓存、输出端点代次和 `rumbleSession` 绑定到当前连接实例。设备、端点或路由变化时停止旧输出并清空缓存；停止仅作用于旧会话，选择手柄时不再向所有已连接手柄广播归零。保活沿用 16ms 最小间隔，全零后停止；端点代次检查同样限制为 16ms，避免进入高频采样路径。
- 后端通过 `rumble_session` 和 `device_list.rumbleSession` 同步会话字符串。前端收到会话变化时同步取消基本/高级回放并清零显示；`rumble`、`trigger_linkage` 命令必须携带当前 `rumbleSession`。排队的旧会话指令会被拒绝，热插拔后不自动续播。设备切换的前端 reset 只清理 UI，不向新设备补发停止指令。
- 没有可精确匹配的四通道端点时，首次非零扳机请求会记录一次诊断，不在保活循环中重复刷屏。XInput 双通道回退仍不具备扳机输出能力。
- 运行库缺失或过旧（`GameInputCreate` 返回 `E_NOINTERFACE`、`0x80070002` `ERROR_FILE_NOT_FOUND`、`0x8007007E` `ERROR_MOD_NOT_FOUND` 或 `REGDB_E_CLASSNOTREG`）时，`GameInputHelper` 将其归类为不可通过重建恢复的运行库异常并短路后台恢复重试；能力判定在显式 `GameInput` 路径（数据源为 GameInput 或设备本身是 GameInput 条目）以及统一识别默认 `Auto` 模式下的 Xbox 布局手柄上输出 `gameinput_runtime_unsupported`，非 Xbox 普通手柄在 `Auto` 下仍不误报。

参考实现：

- [SDL GameInput 输出](https://github.com/libsdl-org/SDL/blob/main/src/joystick/gdk/SDL_gameinputjoystick.cpp)：`GAMEINPUT_JoystickRumble` / `GAMEINPUT_JoystickRumbleTriggers` 复用完整四通道状态。
- [Microsoft SetRumbleState](https://learn.microsoft.com/en-us/gaming/gdk/docs/reference/input/gameinput/interfaces/igameinputdevice/methods/igameinputdevice_setrumblestate)：缺失马达的强度会被模拟到其他马达；输出由系统焦点策略约束，后台输入权限不等于后台震动权限。人工测试时应保持 ControllerMeta 在前台。

验证入口：`python scripts/test_rumble_output.py` 使用 MSVC、模拟端点和从生产源码提取的真实函数验证输出行为，不访问实体硬件；前端契约与会话测试位于 `frontend/src/utils/__tests__/rumbleOutputContract.test.ts`。最终硬件验收应覆盖同型号双手柄、不同品牌混接、A 震动时拔出 A、快速重插同端口、A/B 来回切换、独立 LT/RT 和两个通道开关；新目标必须等待用户重新发起测试。

#### 客户环境中的扳机输出诊断

- 协议分离模式下，HID/XInput 条目不跨协议调用 GameInput，恢复检查也会跳过；原生 GameInput 条目仍允许输出和恢复。`currentTarget.gameInputOutputAllowed` 与 `lastTriggerFailure.gameInputOutputAllowed` 分别记录当前及故障时的策略资格，不代表端点可用或已提交。故障日志以 `reason=protocol_split` 明确提示启用设备统一识别或选择原生 GameInput；该提示沿用自动诊断的全局 5 秒节流。所选后端为 GameInput 不能被解释为实际调用已发生。
- `get_debug_report` 为所有协议附加 `rumbleDiagnostics`，设备检查器的复制报告会保留完整 JSON。记录构建提交、变体、时间、当前输出会话、数据源、统一识别状态、通道开关、缓存强度及最近一次扳机提交失败时的身份与强度。`lastTriggerFailure` 保留事件会话和发生时间；`currentTarget`、端点与环境属于导出时的快照，不能把之后的热插拔状态当作失败发生时的状态。
- GameInput 快照列出全部已枚举端点的 VID/PID、原始 PnP 路径、设备家族、非空容器匹配结果、连接代次、能力位、状态和设备信息查询 HRESULT。`resolution` 区分 `not_initialized`、`selected_container_missing`、`no_matching_container`、`ambiguous_endpoints` 与 `unique_endpoint`。`submissionCount` 和 `lastSubmitted` 保存本连接的提交次数及最近四通道参数；`rumbleSubmitted` 仅代表本程序最近提交的状态非零，不代表硬件已执行。`runtimeGeneration` 标识当前 `IGameInput` 实例，`recovery` 记录缺失目标端点触发的运行库重建次数、成功次数、连续失败和冷却剩余时间。
- 环境快照通过只读 Windows API 收集 OS build、当前进程实际加载的 GameInput / XInput / Steam overlay 模块路径和文件版本，以及所有名称含 GameInput 的服务状态、启动类型、进程、可执行路径和退出码。`error` / `configError` 保留原始 Win32 错误；空列表但查询失败不能解释为组件没有安装。服务 `state=4` 为运行中，`state=1` 为停止；`startType=4` 为禁用。`stateName`、`checkPoint`、`waitHintMs`、`observationCount`、`observedNoProgressMs` 和 `suspectedStalled` 提供内置服务进度观测：同一进程及挂起状态至少观测两次，检查点持续不变超过 `max(waitHintMs, 5000)` 才标记疑似停滞；进程、状态、检查点变化或观测间隔超过 30 秒时重新计时，最多保存 16 个服务。单次快照或未标记疑似停滞均不证明服务健康。不会自动启动、停止、修复或重装服务。
- 手动报告中的同容器设备节点另外记录驱动版本、提供商和 INF 文件名，便于对比客户与本机的实体 GIP 驱动和兼容 HID 驱动。
- 每个输出会话首次非零扳机提交失败只保存固定字段，系统枚举和 JSON 序列化延迟到 UI 刷新定时器执行。自动诊断全局最多每 5 秒一次；首次快照后自动追加两次观测，便于客户直接复制日志检查服务进度，无需执行命令。新故障保留最新事件并重新设置两次后续观测，沿用全局节流；完成后停止扫描。手动报告由用户按需触发。`SessionRejected` 统计缺失或过期的会话指令，日志同样最多每 5 秒一条。
- `scripts/test_rumble_output.py` 同时验证故障快照、自动诊断节流、静音不误报、会话拒绝计数，并编译真实 GameInput / 环境诊断实现，模拟初始化失败和检查本机模块版本及服务快照；不会向实体手柄发送测试输出。

本机独立进程探针已复现 GameInput 首次异步枚举漏设备：同一只已连接 Xbox 兼容手柄约一半进程得到 `GAMEINPUT_E_READING_NOT_FOUND (0x838A0003)`，设备回调数为 0；等待、手动拉动扳机、同步/异步枚举、GameInput/Controller 两种 Kind、STA/MTA COM、`CreateDispatcher()` 和先调用 XInput 都不能稳定消除。失败发生在同一台机器的 inbox 与 Redist 运行库上，两个 DLL 的结果高度相关，因此不是单个运行库版本或采集线程问题。单进程释放并重建 `IGameInput` 后，8/8 次都在 1–4 次重建内恢复端点和读取。生产实现因此在“HID/XInput 已提供真实目标容器、当前有效后端是 GameInput、但对应容器尚无 GameInput 端点”时，由 UI 定时器以 100ms 检查节流并调度后台重建：每次启动前至少间隔 750ms，单次等待 2.5 秒，连续 6 次失败后冷却 15 秒；重建不进入输入采集热路径。端点恢复产生新连接代次，现有 `rumbleSession` 会结束旧回放，用户需要重新发起测试。

2026-10-30 客户复测已确认：Steam 与独立版本都无法枚举实体端点，GameInput Redist 服务长期停在 `STOP_PENDING`（同一 PID，检查点无进展）；重启 Windows 后服务恢复，扳机测试正常。应用内重建运行库不能解除系统服务挂起。恢复工作线程会先只读查询实际加载运行库对应的服务；服务处于启动、停止、暂停或继续挂起状态时不重建，仅每 15 秒复查服务，状态变化时记录日志。查询失败保留原始错误并沿用有界重试，不将无权限误判为服务异常。`recovery.blockedServiceState/serviceQueryError` 导出当前阻断状态和查询错误。

初始化、回调注册、设备停止和运行库释放都在共享设备锁外执行；生命周期单独串行化，退出时才等待恢复任务完成。关闭先撤下旧端点并更新运行库代次，晚到的设备回调直接丢弃。UI 调度通过 future 的零等待就绪检查回收任务，不会因工作线程日志尚未收尾而同步 join。旧版持共享锁执行 GameInput 创建和释放，在客户环境中每次可等待约 8 秒，导致 UI 定时器同步等待，是周期性卡顿的明确软件风险。

读取回调由独立的生命周期屏障保护：注册用非阻塞共享锁，关闭用独占锁，撤下旧实例后注销它持有的所有读取及设备令牌；屏障在慢速设备/运行库释放前解除。Provider 丢弃旧代次前先跨过注销屏障，确保旧回调上下文不再执行。重建或等待端点时的临时注册失败不改变用户选择的 Callback 采集模式。`python scripts/test_gameinput_lifecycle.py` 提取生产函数并用阻塞 fake 验证创建、注册、释放、晚到回调、日志收尾和服务挂起门控；`--baseline` 可验证旧实现确实失败。此测试不加载真实运行库或操作系统服务，也不能替代异常服务下的实机复验。

### 3. 数据增强 (Augmentation)

在输出最终 JSON 前，DataPipeline 会注入额外的全局信息：

- **扳机辅助**: 如果 HID 器件没有协议处理器（如普通 PC 手柄），会优先叠加通过 GameInput 获取的独立 LT/RT 采样值；若 GameInput 不可用且该设备已与 XInput 槽位配对，则自动回退到 XInput 扳机读取，避免退回 HID 合轴结果。
- **数据源边界**: 上述扳机辅助仅属于 `Auto` 混合模式；显式 `XInput` 模式不再叠加 HID 主路径或 HID 扳机覆盖补丁。
- **震动反馈**: 反馈当前马达的逻辑强度，用于 UI 显示。
- **Steam 类型**: 若设备被 Steam 识别，注入 Steam 定义的设备类型名称（如 "PlayStation 5"）。

### 4. HID Monitor 隔离链路

- `HID Monitor` 不复用 `gamepad_data`；它走独立的 `HidMonitorService`。
- `GamepadHID::ParseHidReport()` 在监视器开启时仅额外缓存“最新一帧”原料：
  - 原始 input report 字节
  - 当前按钮 usage / Consumer Control usage
  - Hat 当前值
  - 当前轴 raw / signed / normalized 快照
- `HidMonitorService` 在独立线程中对这些只读快照做节流序列化，并通过 `hid_monitor_data` 专用 IPC 推送给前端。
- 手动 feature report 探测同样由该服务调度，结果通过 `hid_monitor_probe_result` 返回；默认不会在正常采集路径上主动读取 feature report。
- 这样可以保证 HID 专业诊断页面获得足够详细的数据，同时不影响常规回报率统计、Dashboard 可视化和 Overlay 数据链。

---

## 🔄 同步与处理 (Syncing & Processing)

### 多协议配对 (Device Matching)

由于同一个物理手柄会同时出现在 HID、XInput 和 GameInput 中，系统只使用可验证的共同身份进行配对：

- 系统为每个设备分配一个 UUID（Container ID）。
- Container ID 用于精确关联 HID 与 GameInput；XInput 公共 API 不提供对应物理身份。
- 系统总共只有一个 XInput HID 候选和一个 live slot 时可做 1:1 消元；多候选时临时输出分协议设备，禁止猜配。

### 性能指标计算

在 `GamepadHID` 类中，系统记录每条报告的到达时间戳：

- **实时回报率 (Polling Rate)**: 基于最近 16/64 条数据的到达间隔计算。
- **抖动 (Jitter)**: 计算间隔时间的标准差，反映连接的稳定性。

---

## 🚀 数据推送层 (Data Delivery)

采集到的数据通过 UI 线程的全局刷新定时器推送到两个通道：默认为 8ms（约 125fps），设置页可切换 1/2/4/8ms；实时模式由当前活动 HID 报告触发，最高 8000Hz。

### 1. WebView2 IPC (主界面)

- **机制**: 使用 WebView2 的 `PostWebMessageAsJson` 接口。
- **流程**:
  1. 后端将 `GamepadState` 序列化为 JSON 字符串（使用 RapidJSON）。
  2. 调用 `PostJson` 辅助函数。
  3. 前端 `App.vue` 通过 `window.chrome.webview.addEventListener('message', ...)` 接收。
- **优势**: 零网络延迟，跨进程内存快速传递。
- **多设备实时模式**: 当推送间隔设置为 `0ms`（实时）时，`WM_INPUT` 只会在事件来源是当前活动 HID 设备时触发立即推送。其他已连接手柄仍会被采集/解析，但不会让活动手柄的 `gamepad_data` 被重复序列化和发送，避免多手柄回报率相加导致 WebView2 与 Overlay 过载。
- **Direct HID 兼容**: Direct HID 线程正常解析报告时，活动设备的 `WM_INPUT` 仍可作为实时推送节拍；非活动设备事件不会触发活动设备推送。

### 2. SSE (Server-Sent Events / 覆盖层)

- **机制**: 内置的 HTTP 服务器 (`OverlayServer`)。
- **流程**:
  1. `OverlayServer` 维护一个活跃的 TCP 连接池。
  2. 后端广播数据时，向所有连接发送符合 SSE 协议的 `data: {JSON}\n\n` 报文。
- **优势**: 允许 OBS 浏览器源、其他内网设备通过标准 HTTP 协议订阅实时数据。

---

## 📊 数据协议格式 (JSON Protocol)

推送的 JSON 结构示例如下：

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
  "triggerL": 0,
  "triggerR": 0,
  "triggerBatchL": [12, 13, 14, 14, 20],
  "triggerBatchR": [0, 0],
  "axes": [0.0, 0.0, 0.0, 0.0],
  "leftStick": [
    {"x": 0.0, "y": 0.0, "t": 123456789},
    ...
  ],
  "gameInputActive": true,
  "vibrationLeft": 0,
  "vibrationRight": 0,
  "hasIMU": true,
  "batteryPercent": 80,
  "batteryCharging": false,
  "triggerStopL": 0,
  "triggerStopR": 0
}
```

> **注**：
> - `batteryPercent`（0-100，未知为负或缺省）和 `batteryCharging`（布尔值）由支持原生电量上报的协议处理器（如 DualSense、DualSense Edge、DualShock 4）在解析 HID 输入报告时填充。
> - `triggerStopL` / `triggerStopR`（0=全行程/Full，1=中行程/Medium，2=短行程/Short）由 DualSense Edge 等支持物理扳机锁状态上报的设备填充。
> - `triggerBatchL` / `triggerBatchR`：本推送周期内数据源观测到的**全部**扳机值（0-255，最旧在前），用于逐报文记录。字段存在即代表该数据源支持批次；空数组表示本周期没有新样本（**不得**退回读取 `triggerL`，否则同一值会被重复计数）。只有一个值的兼容路径（旧数据源或早期客户端）仍读取 `triggerL` / `triggerR`。
> - `triggerBatchDropped`：仅在环形缓冲被写满、最旧样本被覆盖时出现，表示这段时间有中间值没记全。
> - `triggerAssisted`：`triggerL` / `triggerR` 被 XInput / GameInput 补强快照覆盖（仅 Auto 数据源、无协议处理器的 HID 设备）。此时批次仍取自 HID 报告，两者来源不同；合轴设备同时按两侧会互相抵消。
> - `inputPending`：占位包标记（数据源尚未产出首帧，或 Steam Input 无可用 Action）。消费方不得把它当成一次真实输入采样。

## HID 发布关键路径

HID 发现线程读取 Raw Input 元数据和 HID caps 后直接构建映射并发布设备。已弃用的 SDL 诊断和 GameControllerDB 探测已移除，设备发布不再等待可选第三方设备枚举；随后统一识别按真实 Container ID 合并 GameInput，并只在全局单候选时消元关联 XInput。`IG_XX` 后缀不参与 slot 推断。

## 低回报率 HID 的独立扳机状态刷新

统一设备识别开启且使用 Auto 数据源时，普通 HID 设备的独立 LT/RT 由 GameInput 优先提供，失败时回退到已配对的 XInput。定时数据刷新会先读取该独立状态，再决定 HID 是否有状态需要序列化。

HID 状态通常只在摇杆样本缓冲区非空时生成 JSON。为避免低回报率设备在松开扳机后因没有新摇杆样本而保留旧值，独立扳机覆盖值变化会设置一次性 dirty 标记；`GetStateJSON()` 消费该标记并允许生成一个摇杆数组为空的最新状态包。相同扳机值不会重复设置标记，因此不会把固定 8ms 刷新转换为无条件 JSON 推送。

## 扳机 256 分度检测的采样边界

前端“高级扳机分度检测”面板按 0-255 共 256 格统计扳机命中分布，用于核对扳机是否存在跳档、死区或线性异常。

仪表盘扳机卡片上的“唯一值”与面板里的“唯一值 / 已捕获输入”是**同一份统计**：命中表由 `useTriggerInspection` 独占持有，全局常开记录（不依赖面板是否打开），卡片数字直接取命中表的派生值。因此两处不可能各算一套，也不会因为统计窗口不同而对不上；暂停检测与重置同时作用在两处。

**记录链路分两段，缺一不可：**

1. **后端逐报文累积**（`include/TriggerSampleRing.h`）：各数据源在采集点把每次观测到的扳机值压入定长环形缓冲（`std::array` + 读写游标，不分配内存、不额外加锁），推送时一次性取走并以 `triggerBatchL` / `triggerBatchR` 数组下发。接入点如下：

   | 数据源 | 计入一个样本的条件 | 位置 |
   | :--- | :--- | :--- |
   | HID / Direct HID | 每个成功解析的输入报告 | `GamepadHID::ParseHidReport` 两条解析路径末尾 |
   | XInput | `dwPacketNumber` 变化一次 | `XInputDataProvider::PollCurrentState` |
   | GameInput | 每个新的 `IGameInputReading`（轮询与回调两种模式） | `GameInputPoller::Poll` / `GameInputDataProvider::ConsumeReading` |
   | SteamInput | 扳机值发生变化（Steam 无报文序号） | `SteamInputPoller::Poll` |

2. **前端逐元素记录**（`frontend/src/composables/useTriggerInspection.ts`）：记录点在 IPC 入站（`queueGamepadData`），同一渲染帧内到达的多个推送包、以及一个包里的全部批次元素都会被累加，不会被 `requestAnimationFrame` 合并。`triggerBatchL/R` 存在时只读数组；空数组表示本周期无新样本；字段缺失时才回退记录单值。

**仍然存在的已知边界**（不掩盖，UI 会如实提示）：

| 边界 | 行为 | 处理 |
| :--- | :--- | :--- |
| 未由 Direct HID 接管时，一条 `WM_INPUT` 携带多条报告 | 只解析最新一条（避免批量投递污染时间戳），旧报告丢弃 | 面板显示实测采样率与设备回报率，欠采样时提示改用更快的推送频率 |
| Direct HID 线程抢锁失败 | 整条报告跳过 | 概率极低，不做补偿 |
| Auto 下已有精确配对的 XInput 槽位且无专用 HID 协议处理器 | 启动 `XInputDataProvider` 的后台采集，扳机实时值与全部批次从同一锁内快照提取 | 替换 HID 扳机及批次，保留 HID 摇杆、回报率；空批次也下发，禁止退回按 UI 推送计数。前端显示的采样率表示观测到的 XInput 状态更新率，不是物理 HID 回报率 |
| Auto 补强可用但 XInput 批次不可用 | 兼容 GameInput / XInput 最新快照 | 移除 HID 合轴批次、按推送包记录；此回退仍受 UI 推送节奏限制，不能承诺逐报文覆盖 |
| 单独 HID 数据源下的合轴设备（`triggerCombinedAxis: true` 且未走补强） | LT 与 RT 在原生 HID 中共享一根轴，同时按下相互抵消 | 逐报文批次仍下发，面板明确提示：**“当前为单独的 HID 数据源，合轴手柄只能同时测试单个扳机”** |
| 推送积压（窗口挂起、长时间不开推） | 环形缓冲写满后覆盖最旧样本 | 以 `triggerBatchDropped` 上报丢弃数量，面板显示提示 |
| Steam Input | 只提供轮询快照，没有报文身份 | 按值变化计数，不虚构报文 |

**数字扳机例外**：Nintendo 原生手柄（`layoutType === 'nintendo'`，如 Switch Pro、Joy-Con）的 ZL / ZR 是数字开关，上报值只有 0 与 1（界面即 0 与 255），不存在线性行程。面板会显示对应提示，此时“256 格只命中 2 格”属于正常结果，不代表硬件缺陷。
