# 小工具合集抽屉与独立工具窗口框架设计（Toolbox Architecture & Spec）

> **状态**：已实现（Phase 1–3 核心框架与 `ds-info` 工具已落地）  
> **目标模块**：前端 `frontend/src/tools/` + `ToolsDrawerView.vue` / 后端 `src/tools/` + `include/tools/`  
> **关联文档**：[ARCHITECTURE.md](../../ARCHITECTURE.md)、[DESIGN.md](../../DESIGN.md)、[安全边界与信任模型](./security_boundaries.md)、[外部覆盖层开发文档](./overlay.md)、[DS5 协议解析入门](../product-specs/ds5_protocol_beginner_guide.md)

---

## 0. 能力模块地图（Capability Map）与已确认决策

本项目拆分为三个边界清晰、可独立验证的模块，严格按单向依赖顺序推进：

| Module ID | 职责边界 | 依赖模块 |
| :--- | :--- | :--- |
| `toolbox-drawer` | 左侧导航「其他工具」入口、`ToolsDrawerView.vue` 纯图标网格、前端 `ToolManifest` 注册表、`ToolHostShell.vue` 独立窗口壳与 `useToolIpc.ts` | — |
| `tool-window-host` | 后端 `ToolRegistry`、`ToolWindow`（原生 Win32 标题栏 + DWM 深浅色 + 共享 `ICoreWebView2Environment`）、`ToolWindowManager`、`IpcRouter::Surface::ToolWindow` 与按需订阅分发 | `toolbox-drawer`（前端路由与 IPC 契约对齐） |
| `ds-info-tool` | 首个实战工具：DS5 / DualSense Edge 手柄信息与诊断工具（参考 `daidr/dualsense-tester`），包含硬件/固件 Feature Report 异步读取与实时按键/触控板/电量/状态展示 | `toolbox-drawer`, `tool-window-host` |

**构建顺序**：`toolbox-drawer` → `tool-window-host` → `ds-info-tool`

### 已确认设计决策

1. **窗口标题栏**：采用 **原生 Windows 标题栏**（`WS_OVERLAPPEDWINDOW` + `DWMWA_USE_IMMERSIVE_DARK_MODE` 跟随主应用深浅色主题），确保系统级缩放、分屏、拖拽与高 DPI 稳定性。
2. **生命周期策略**：主窗口最小化到系统托盘时，已打开的独立工具窗口保持运行；主窗口彻底退出时，由 `ToolWindowManager::Shutdown()` 统一安全关闭全部工具窗口。
3. **抽屉界面 MVP**：第一版仅做简洁的响应式图标网格（纯图标 + 名称 + 运行状态绿点 + 上下滚动），**暂不添加顶部搜索栏与分类筛选**，待后续工具数量增多再按需开启。
4. **首个落地工具**：以 **DS 手柄信息数据（`ds-info`）** 作为端到端验证工具，参考开源项目 `daidr/dualsense-tester` 的能力范围。

---

## 1. 背景与设计目标

ControllerMeta 后续将持续扩展大量垂直领域的独立小工具（例如：**DS4/DS5 手柄硬件信息与固件读取**、特殊协议调试器、校准/测试小工具等）。如果将所有工具都塞入左侧主导航栏，会导致侧栏臃肿、主界面状态耦合且难以并行维护。

因此需要构建一套**“应用抽屉（Tools Drawer）+ 独立工具窗口（Tool Window）”**的解耦扩展框架，核心目标如下：

1. **统一的入口与抽屉体验**：左侧导航栏新增「其他工具（Tools）」菜单；右侧主视图切换为类手机应用抽屉（App Drawer）的图标网格，支持上下滚动、图标 + 名称展示、运行状态指示与手柄/键盘导航。
2. **独立窗口运行**：点击任意工具后，弹出独立的原生 Win32 + WebView2 桌面窗口，可自由移动、缩放、最小化与独立交互；主窗口最小化到托盘时，已打开的工具窗口不受影响。
3. **高内聚、零侵入扩展**：新增一个小工具只需在独立目录中编写自身的前端视图与（可选的）后端处理器，并在注册表登记元数据，**无需修改 `App.vue`、`ControllerMeta.cpp` 或在 `IpcRouter.cpp` 中堆砌条件分支**。
4. **性能红线（Zero Latency Regression）**：严禁向无需高频数据的静态工具窗口广播 125Hz~1000Hz 的手柄采集流；所有耗时硬件操作（如读取 HID Feature Report）必须在工作线程异步执行，绝不阻塞 `WM_INPUT` 采集热路径与 UI 主线程。
5. **清晰的安全边界**：独立工具窗口拥有独立的 `IpcRouter::Surface::ToolWindow` 信任边界与按工具隔离的权限控制。

### 与现有 `DesktopOverlayWindow` 的本质区别

项目已存在 `DesktopOverlayWindow`（桌面透明浮窗），但两者定位完全不同，**不应混用**：

| 对比维度 | DesktopOverlayWindow（桌面浮窗） | ToolWindow（独立工具窗口） |
| :--- | :--- | :--- |
| **窗口形态** | 无边框透明置顶（`WS_POPUP` + `WS_EX_LAYERED` + 穿透） | 标准可交互桌面窗口（`WS_OVERLAPPEDWINDOW`，支持缩放/最小化/跟随深浅色标题栏） |
| **页面加载源** | 依赖 `OverlayServer`（`http://localhost:<port>`） | 与主窗口一致：Release 走 `https://app.assets/` 虚拟映射，Debug 走 Vite Dev Server |
| **WebView2 环境** | 独立 `UserDataDir`（隔离浮窗进程） | **共享主窗口 `ICoreWebView2Environment`**（共享进程池与缓存，单窗口内存开销极低且秒开） |
| **通信模式** | 单向只读 SSE（`Surface::DesktopOverlay` 拒绝全部 IPC） | **双向原生 IPC**（`Surface::ToolWindow` + 统一 `tool_request` / `tool_response` / `tool_event`） |
| **高频数据流** | 始终全量广播 | **按需订阅制（Subscription Bitmask）**，默认不推送高频流 |

---

## 2. 总体架构拓扑

```mermaid
graph TD
    subgraph "Main Window (主窗口)"
        Nav[左侧导航栏: 其他工具] --> Drawer[ToolsDrawerView.vue<br/>应用抽屉网格]
        Drawer -->|IPC: tool_open| Router
    end

    subgraph "Native Backend (C++20 / Win32)"
        Router[IpcRouter<br/>Surface: MainWindow / ToolWindow] --> TWM[ToolWindowManager<br/>窗口生命周期 / 主题广播 / 订阅分发]
        TWM --> TR[ToolRegistry<br/>工具白名单与元数据注册表]
        TWM --> TW1[ToolWindow #1<br/>HWND + WebView2 Controller]
        TWM --> TW2[ToolWindow #2<br/>HWND + WebView2 Controller]

        TR --> B1[DsInfoToolBackend<br/>IToolBackend 实现]
        TR --> B2[FutureToolBackend<br/>IToolBackend 实现]

        B1 -->|异步工作线程| GM[GamepadManager / HID]
        DP[DataPipeline] -.->|仅在有窗口订阅时转发| TWM
    end

    subgraph "Independent Tool Window (独立工具窗口 SPA 壳)"
        TW1 <-->|WebView2 IPC| Shell[ToolHostShell.vue<br/>主题 / i18n / IPC 桥 / 错误边界]
        Shell -->|动态懒加载| TUI[DsInfoTool.vue<br/>工具业务组件]
    end
```

---

## 3. 前端模块化设计

### 3.1 目录结构

```text
frontend/src/
  views/
    ToolsDrawerView.vue        # 「其他工具」主视图（手机应用抽屉风格网格）
  tools/
    types.ts                   # ToolManifest、ToolRuntimeState、IPC 契约类型
    registry.ts                # 前端工具注册表（所有工具的唯一 UI 清单）
    ToolHostShell.vue          # 独立工具窗口的统一宿主壳组件
    useToolIpc.ts              # Promise 化的 tool_request / tool_event Composable
    items/                     # 每个小工具独占一个目录，完全解耦
      ds-info/                 # 示例工具：DS 手柄信息数据
        manifest.ts            # 工具名称(i18n key)、图标、分类、描述、默认尺寸
        icon.svg               # 工具自定义图标/封面图
        DsInfoTool.vue         # 工具主页面（按需懒加载）
        components/            # 该工具私有子组件（不污染全局 components/）
```

### 3.2 工具清单契约（`ToolManifest`）

每个小工具通过 `manifest.ts` 声明自身元数据，并统一汇总至 `frontend/src/tools/registry.ts`：

```ts
export type ToolCategory = 'diagnostics' | 'hardware' | 'calibration' | 'utilities'

export type ToolSubscription = 'device_list' | 'gamepad_stream' | 'hid_raw'

export interface ToolManifest {
  /** 全局唯一 ID（小写短横线，需与后端 ToolRegistry 一致，如 'ds-info'） */
  id: string
  /** 标题 i18n key（如 'tools.items.ds_info.title'） */
  titleKey: string
  /** 简短副标题/悬停描述 i18n key */
  descriptionKey: string
  /** 工具分类（用于未来抽屉分组或筛选） */
  category: ToolCategory
  /** 工具图标组件（强制规范：使用 Lucide 图标或基于 currentColor 的纯矢量 SVG Vue 组件） */
  icon: Component
  /** 工具主组件懒加载函数（代码分割，不影响主界面首屏加载） */
  component: () => Promise<{ default: Component }>
  /** 窗口建议尺寸（实际创建时由后端白名单校验并兜底） */
  window: {
    defaultWidth: number
    defaultHeight: number
    minWidth: number
    minHeight: number
    singleton?: boolean // 默认 true：再次点击时激活已有窗口
  }
  /** 需要的后端数据订阅类型（默认仅 ['device_list']） */
  subscriptions?: ToolSubscription[]
}
```

### 3.3 抽屉界面设计规范（`ToolsDrawerView.vue`）

严格遵循 [DESIGN.md](../../DESIGN.md) 的**去面板化**、**深色桌面工作台**与**玻璃拟态兼容**原则：

- **整体布局**：
  - 顶部轻量标题区（标题 + 简短副标题；MVP 阶段不放搜索框与分类筛选，保持视野纯净）。
  - 主体为垂直滚动容器（`overflow-y-auto`），采用响应式网格：`grid-template-columns: repeat(auto-fill, minmax(112px, 1fr))`，间距 `20px~24px`。
- **单个工具入口（App Tile）**：
  - 上方为圆角方形图标容器（`72x72`，圆角 `18px`，模拟手机应用图标的 Squircle 观感，背景适配 `--cs-bg-card` 及玻璃态 `[data-glass="true"]`）。
  - **图标主题自适应强制规范（Theme-Adaptive Icon Contract）**：
    - 以后所有小工具图标 **必须** 为纯矢量 SVG Vue 组件（或 `lucide-vue-next` 图标），内部一律使用 `fill="currentColor"` / `stroke="currentColor"`（不写死颜色值、不自带彩色渐变底块、不使用不透明 PNG/JPG 位图）。
    - 颜色由 `ToolsDrawerView` 统一托管：常态继承 `--cs-text-primary`，悬停时平滑过渡至 `--cs-accent-blue`，确保深色模式、浅色模式与玻璃拟态背景图模式下风格完全统一。
  - 下方居中显示工具名称（最多 2 行截断，`text-xs font-medium`），悬停时通过标题提示展示简短描述。
  - **运行状态指示器**：若该工具窗口当前已打开，图标右上角显示一个柔和的绿色圆点（`--cs-accent-green`），点击直接将其激活置前。
  - **手柄与键盘导航**：每个 Tile 标注 `data-gp-focusable`，天然融入现有空间导航与 `.gp-focused` 焦点环体系。

### 3.4 独立窗口宿主壳（`ToolHostShell.vue`）

`App.vue` 入口处检测 URL 参数：

```ts
const urlParams = new URLSearchParams(window.location.search)
const isToolWindowMode = urlParams.get('tool-window') === '1'
const activeToolId = urlParams.get('tool-id') ?? ''
```

当 `isToolWindowMode === true` 时，`App.vue` 直接渲染 `<ToolHostShell :tool-id="activeToolId" />`，跳过主界面顶栏、侧边栏、Steam 成就桥与新手引导：

- **壳层统一职责**：
  1. 根据 `toolId` 从 `TOOL_REGISTRY` 解析 `manifest`，异步加载对应 Vue 组件（带加载态与错误兜底）。
  2. 发送 `tool_window_ready` 给后端，接收并应用初始主题（深/浅色）、背景玻璃配置与语言（`zh` / `en` / `ja`），并持续监听主程序下发的同步更新。
  3. 维护当前连接设备列表上下文（如工具订阅了 `device_list`），通过 `provide` 或 Props 注入工具内部。
  4. 捕获子组件异常（`onErrorCaptured`），单个工具崩溃只显示局部错误与重载按钮，绝不拖垮主窗口或其他工具。

---

## 4. 后端模块化设计（C++20 / Win32）

### 4.1 目录结构

```text
include/tools/
  ToolDescriptor.h          # 工具描述符结构体（ID、默认/最小尺寸、单实例、权限与订阅标志）
  IToolBackend.h            # 后端工具处理器抽象接口
  ToolRegistry.h            # 后端工具注册表（单例/容器）
  ToolWindow.h              # 单个独立工具窗口（Win32 HWND + WebView2 Controller）
  ToolWindowManager.h       # 统一管理全部工具窗口实例与消息路由
  ds_info/                  # 每个有后端的工具独占一个子目录（与前端 items/<id>/ 对称）
    DsInfoProtocolParser.h  # 纯协议报文解析（无平台/HID 依赖）
    DsHidSession.h          # Win32 HID Feature Report 会话与设备发现

src/tools/
  ToolRegistry.cpp          # 注册内置工具描述符与后端实例
  ToolWindow.cpp            # Win32 窗口过程、DWM 深色标题栏、WebView2 初始化与来源校验
  ToolWindowManager.cpp     # 窗口创建/激活/关闭、主题广播、按需数据分发、IPC 转发
  handlers/                 # 各工具专属后端实现目录（一工具一子目录，纯前端工具无需添加）
    ds_info/
      DsInfoProtocolParser.cpp
      DsHidSession.cpp
      DsInfoToolBackend.cpp # 仅负责异步编排与 JSON 组装
```

### 4.2 关键核心类职责

#### 1. `ToolDescriptor`（后端白名单元数据）

```cpp
enum ToolSubscriptionFlags : uint32_t {
    kToolSubNone          = 0,
    kToolSubDeviceList    = 1 << 0, // 设备列表与当前选中设备变化
    kToolSubGamepadStream = 1 << 1, // 高频手柄输入流（按需开启）
    kToolSubHidRaw        = 1 << 2, // 原始 HID 报文流（按需开启）
};

struct ToolDescriptor {
    std::string id;
    std::wstring defaultTitle;
    int defaultWidth = 720;
    int defaultHeight = 520;
    int minWidth = 480;
    int minHeight = 360;
    bool singleton = true;
    uint32_t allowedSubscriptions = kToolSubDeviceList;
};
```

#### 2. `IToolBackend`（工具专属后端处理器抽象接口）

需要访问原生硬件/系统能力的工具（如 DS 手柄信息读取、校准写入等）只需实现此接口并注册到 `ToolRegistry`：

```cpp
struct ToolRequestContext {
    std::string windowId;
    std::string toolId;
    std::string requestId;
    std::string action;
    // 异步回包回调（线程安全，内部投递回 UI 线程再 PostWebMessageAsJson）
    std::function<void(bool ok, const std::string& dataJson, const std::string& error)> reply;
};

class IToolBackend {
public:
    virtual ~IToolBackend() = default;
    virtual const char* GetToolId() const = 0;

    // 处理来自该工具前端的 tool_request；耗时硬件 IO 应派发至工作线程并调用 ctx.reply
    virtual void HandleRequest(const ToolRequestContext& ctx, const rapidjson::Value& payload) = 0;

    // 生命周期钩子（可选重写）
    virtual void OnWindowOpened(const std::string& windowId) {}
    virtual void OnWindowClosed(const std::string& windowId) {}
    virtual void OnDeviceListChanged() {}
};
```

> **纯前端工具（如换算器、按键参考图等）无需实现 `IToolBackend`**，只需在 `ToolRegistry` 注册一条 `ToolDescriptor` 即可开箱运行。

#### 3. 共享 `ICoreWebView2Environment`（性能优化关键）

在 `ControllerMeta.cpp` 主窗口初始化 WebView2 时，将创建好的 `ComPtr<ICoreWebView2Environment>` 缓存在 `AppHost`（或传入 `ToolWindowManager::Initialize`）。

当 `ToolWindow` 创建时：
- 直接复用主窗口的 `ICoreWebView2Environment::CreateCoreWebView2Controller(m_hwnd, ...)`；
- Release 模式下同样对该 WebView 调用 `SetVirtualHostNameToFolderMapping(L"app.assets", frontendAssetsDir, DENY_CORS)`，导航至 `https://app.assets/index.html?tool-window=1&tool-id=<id>&window-id=<winId>`；
- Debug 模式下导航至 `<devServerUrl>/?tool-window=1&tool-id=<id>&window-id=<winId>`。

**收益**：
- 无需为每个工具启动新的浏览器主进程树，打开延迟从秒级降至百毫秒级；
- 多开 2~3 个工具窗口内存增量极低；
- 与主窗口共享 `https://app.assets` origin 下的字体/静态资源缓存。

#### 4. `ToolWindowManager` 生命周期管理

- **打开工具 (`OpenTool(toolId)`)**：
  1. 校验 `toolId` 是否存在于 `ToolRegistry` 白名单；不存在则拒绝并记日志。
  2. 若 `descriptor.singleton == true` 且已有同 `toolId` 的活动窗口：若已最小化则 `ShowWindow(hwnd, SW_RESTORE)`，并 `SetForegroundWindow(hwnd)` 置前返回。
  3. 否则创建新的 `ToolWindow` 实例，初始位置相对主窗口居中并做错位偏移（防止多窗口完全重叠），注册到活动表。
  4. 向主窗口推送 `tool_windows_changed`（包含当前运行中的 `toolId` 列表），更新抽屉图标的绿色运行圆点。
- **关闭工具**：
  - 用户点击窗口关闭按钮（`WM_CLOSE` -> `WM_DESTROY`）时，`ToolWindow` 通知 `ToolWindowManager` 将自身安全移除（注意延迟释放避免在 `WndProc` 内自毁），触发 `IToolBackend::OnWindowClosed`，并通知主窗口更新运行状态。
- **主程序退出**：
  - `RequestAppExit()` / `WM_DESTROY` 时调用 `ToolWindowManager::Shutdown()` 统一关闭所有工具窗口。
- **主程序最小化到托盘**：
  - 工具窗口使用独立的顶层窗口（`hwndParent = nullptr`，拥有独立任务栏图标），主窗口隐藏到托盘后，工具窗口继续正常显示与交互。
- **全局状态同步**：
  - 主程序切换深/浅色主题时，调用 `ToolWindowManager::BroadcastTheme(...)` 同步所有工具窗口的 Win32 DWM 标题栏暗色属性与前端 `theme_update`；
  - 切换语言或设备列表变更时，同步广播给已打开且订阅了对应事件的工具窗口。

---

## 5. 双向 IPC 协议与按需订阅机制

### 5.1 控制面消息（主窗口 ↔ 后端）

| 方向 | `type` | 说明与载荷示例 |
| :--- | :--- | :--- |
| 主窗口 → 后端 | `tool_open` | `{ "type": "tool_open", "toolId": "ds-info" }` |
| 主窗口 → 后端 | `tool_close` | `{ "type": "tool_close", "toolId": "ds-info" }`（可选，支持从抽屉右键关闭） |
| 主窗口 → 后端 | `tool_list_open` | 查询当前已打开的工具窗口列表（用于刷新状态） |
| 后端 → 主窗口 | `tool_windows_changed` | `{ "type": "tool_windows_changed", "openToolIds": ["ds-info"] }` |

### 5.2 工具窗口专属信封（工具窗口 ↔ 后端）

为了防止每加一个工具就膨胀全局 IPC 类型表，所有工具内部业务通信统一走**请求-响应信封**与**事件推送信封**：

```jsonc
// 1. 工具窗口初始化完成（由 ToolHostShell 自动发送）
{
  "type": "tool_window_ready",
  "windowId": "tw-1",
  "toolId": "ds-info",
  "subscriptions": ["device_list"]
}

// 2. 前端发起工具专属请求（useToolIpc().request('get_hardware_info', { deviceId })）
{
  "type": "tool_request",
  "windowId": "tw-1",
  "toolId": "ds-info",
  "requestId": "req-1001",
  "action": "get_hardware_info",
  "payload": { "deviceId": "hid://..." }
}

// 3. 后端返回响应（由 ToolRequestContext::reply 自动封装并投递到对应 windowId）
{
  "type": "tool_response",
  "toolId": "ds-info",
  "requestId": "req-1001",
  "ok": true,
  "data": {
    "model": "DualSense",
    "serial": "E412...",
    "firmwareVersion": "0x0456",
    "batteryPercent": 85
  },
  "error": ""
}

// 4. 后端主动推送工具事件（如后台读取进度、异步回调）
{
  "type": "tool_event",
  "toolId": "ds-info",
  "event": "hardware_info_updated",
  "payload": { ... }
}
```

### 5.3 交互时序图（以 DS 手柄信息数据为例）

```mermaid
sequenceDiagram
    participant U as 用户
    participant Drawer as 主窗口 (ToolsDrawerView)
    participant TWM as ToolWindowManager
    participant TW as 独立窗口 (DsInfoTool)
    participant BE as DsInfoToolBackend
    participant HID as HID 工作线程

    U->>Drawer: 点击「DS 手柄信息」图标
    Drawer->>TWM: IPC: tool_open { toolId: "ds-info" }
    TWM->>TW: 创建/激活 Win32 + WebView2 窗口
    TWM-->>Drawer: IPC: tool_windows_changed { openToolIds: ["ds-info"] }
    TW->>TWM: IPC: tool_window_ready { subscriptions: ["device_list"] }
    TWM-->>TW: 推送初始主题、语言、设备列表

    TW->>TWM: IPC: tool_request { action: "read_ds_info", deviceId }
    TWM->>BE: HandleRequest(ctx, payload)
    BE->>HID: 异步读取 Feature Report (0x20/0x09 等)
    HID-->>BE: 返回固件/序列号/主板版本/校准数据
    BE-->>TWM: ctx.reply(true, dataJson)
    TWM-->>TW: IPC: tool_response { requestId, ok: true, data }
    TW-->>U: 渲染 DS 手柄详细硬件信息
```

### 5.4 高频数据订阅与零延迟红线

- `ToolWindowManager` 维护一个聚合的 `std::atomic<uint32_t> m_activeSubscriptionMask`。
- 当没有任何工具窗口订阅 `kToolSubGamepadStream` 时，`DataPipeline::FlushGamepadData()` 仅做一次原子位测试（`if (HasGamepadStreamSubscribers())`）即直接跳过，**零额外开销**。
- 当有工具窗口订阅 `kToolSubGamepadStream` 时，`DataPipeline` 直接复用已序列化好的 `gamepad_data` JSON 字符串转发给对应订阅窗口，**绝不二次序列化**，且严禁在采集线程内持锁发送。

---

## 6. 安全边界与工程规范对齐

本框架严格遵守 [安全边界与信任模型](./security_boundaries.md) 与 [核心红线](../../AGENTS.md)：

1. **来源与导航白名单**：
   - `ToolWindow` 复用与主窗口完全一致的 origin 校验（Release 仅允许 `https://app.assets/`，Debug 仅允许 `CONTROLLER_META_DEV_URL`）。
   - `NavigationStarting` 取消任何离开白名单的导航；`NewWindowRequested` 一律拦截；Release 禁用 DevTools、默认右键菜单与 Host Objects。
2. **IPC 权限隔离（`IpcRouter::Surface::ToolWindow`）**：
   - 工具窗口**不能**调用主窗口专属的全局控制命令（如退出应用、清理 AppData、触发自动更新、修改全局底层采集设置等）。
   - `IpcRouter` 对 `Surface::ToolWindow` 仅放行白名单消息：`tool_window_ready`、`tool_request`、`tool_update_subscriptions`、`open_url`（经受控 URL 校验）。
   - `tool_request` 的 `toolId` 必须与发送消息的 `ToolWindow` 绑定的 `m_toolId` 严格一致，防止跨工具越权调用其他工具的 `IToolBackend`。
3. **双语国际化（i18n）**：
   - 左侧导航菜单、抽屉标题、每个工具的名称与描述、以及工具内部 UI 均需在 `frontend/src/locales/` 提供 `zh` 与 `en`（以及既有 `ja`）翻译键。

---

## 7. 开发者指南：新增一个小工具的标准步骤

### 场景 A：纯前端小工具（3 步完成）

1. 在 `frontend/src/tools/items/<my-tool>/` 下创建 `<MyTool>Icon.vue`（纯矢量 SVG，使用 `currentColor` 适配主题色，或直接选用 `lucide-vue-next` 图标）、`manifest.ts` 和 `<MyTool>.vue`。
2. 在 `frontend/src/tools/registry.ts` 中注册该 `manifest`，并在 `frontend/src/i18n/locales/` 补充名称与描述文案。
3. 在后端 `src/tools/ToolRegistry.cpp` 中追加一条 `ToolDescriptor` 白名单项（ID 与默认尺寸）。

### 场景 B：需要硬件/原生能力的工具（额外 2 步）

4. 在 `src/tools/handlers/<MyTool>Backend.cpp` 实现 `IToolBackend`，将耗时操作放入工作线程并通过 `ctx.reply(...)` 回传结果。
5. 在 `src/tools/ToolRegistry.cpp` 中将该 `IToolBackend` 绑定到对应的 `toolId`。

> 整个过程中，**不需要改动** `App.vue`、`ToolsDrawerView.vue`、`ToolWindow.cpp`、`ToolWindowManager.cpp` 或 `IpcRouter.cpp`。

---

## 8. 首个落地工具规格：`ds-info`（参考 `daidr/dualsense-tester`）

作为框架的第一个实战工具，定位为 **DualSense / DualSense Edge 专属硬件诊断与信息面板**：

### 8.1 能力范围（MVP vs 后续迭代）

- **Phase 3A（只读硬件信息 + 实时状态总览，优先落地）**：
  - **设备与连接识别**：型号识别（DualSense / DualSense Edge）、连接方式（USB / 蓝牙）、PID/VID、当前选中的 DS5 设备切换。
  - **硬件与固件出厂信息（工作线程异步读取 HID Feature Report）**：
    - Feature Report `0x20`：固件版本号、主/硬件版本、固件编译日期与时间。
    - Feature Report `0x09`：蓝牙 MAC 地址（手柄端 & 宿主端）。
    - Feature Report `0x80` / `0x81`（按需查询，仅在 USB 或受支持固件下读取并做好超时/失败降级）：主板型号（如 `BDM-010` ~ `BDM-050`）、序列号、外壳配色代码等。
  - **实时输入与外设状态（复用按需订阅流 `gamepad_stream`）**：
    - 全按键状态高亮（含 PS、Create、Options、Touchpad Click、Mute、DualSense Edge 的 Fn Left/Right 与背键 Paddle 1/2）。
    - 左右摇杆原始数值与 L2/R2 扳机模拟量（0–255）。
    - 触控板双指坐标实时预览。
    - 电池电量百分比、充电状态（充电中/已充满/放电中）与音频外设状态（耳机/麦克风插入）。
    - IMU 陀螺仪 / 加速度计实时三轴数值。
- **Phase 3B（控制与交互测试，后续扩展）**：
  - 灯条 RGB 颜色测试、玩家指示灯（Player LEDs）切换、Mute 指示灯控制。
  - 自适应扳机（Adaptive Triggers）阻力模式测试与双马达震动测试。
  - DualSense Edge 自定义配置档位读取。

> **工程边界**：`ds-info` 的所有 Feature Report 读取均在 `DsInfoToolBackend` 的异步工作线程中通过既有 HID 通道完成，绝不阻塞 `WM_INPUT` 采集热路径，也绝不主动向手柄写入 NVS 校准区（保持只读安全）。

---

## 9. 工程约束、命令与验证策略

### 9.1 构建与测试命令

```powershell
# 前端单元测试
pnpm -C frontend run test

# 前端构建（Release 嵌入产物必需）
pnpm -C frontend run build

# 后端快速验证（Debug 构建，不依赖 frontend/dist）
pwsh -NoProfile -File scripts\verify.ps1 -Scope Backend -Configuration Debug

# 全栈一键验证（前端测试/构建 + 后端测试/Release 构建）
pwsh -NoProfile -File scripts\verify.ps1
```

### 9.2 测试策略

- **前端契约与单元测试（Vitest）**：
  - `ToolRegistry` 元数据校验（ID 唯一性、i18n key 完整性、懒加载声明）。
  - `useToolIpc` 请求/响应匹配、超时处理、错误回传与事件订阅清理。
  - `ToolsDrawerView` 渲染、点击派发 `tool_open`、运行状态绿点联动。
- **后端契约与协议单元测试**：
  - `ToolRegistry` 白名单查询与 `IpcRouter::Surface::ToolWindow` 权限拦截（验证工具窗口无法调用主窗口特权 IPC，且无法跨 `toolId` 调用其他后端）。
  - `DsInfoToolBackend` 对 `0x20` / `0x09` / `0x80` / `0x81` 原始报文解析的纯函数单元测试（使用真实字节样本，无需物理手柄即可回归）。
- **运行时人工/集成验证**：
  - 打开/激活单实例工具窗口、关闭后绿点消失、切换深浅色主题与语言实时同步、主窗口最小化到托盘后工具窗口仍可操作、主窗口退出后工具窗口无残留进程。

### 9.3 行为边界（Boundaries）

- **Always（必须遵守）**：
  - 标识符与 UI 原生文案使用英文，开发注释与设计文档使用中文；所有界面文本提供 `zh` / `en` / `ja` i18n 键。
  - 工具窗口严格复用 `security_boundaries.md` 的同源白名单与 `Surface::ToolWindow` 权限白名单。
  - 新增工具必须做到对 `App.vue`、`ControllerMeta.cpp`、`IpcRouter.cpp` 零侵入修改。
- **Ask First（改动前需确认）**：
  - 为 `ds-info` 引入任何向手柄 NVS/EEPROM 写入的功能（如摇杆校准写入）。
  - 修改现有 `GamepadHID` 热路径或破坏既有 `OverlayServer` 行为。
- **Never（严禁触碰）**：
  - 严禁在 `WM_INPUT` / HID 采集热路径内执行 Feature Report 同步阻塞调用或 JSON 序列化。
  - 严禁修改 `include/rapidjson/` 等 vendored 只读依赖。
  - 严禁未经用户要求自动执行 `git commit` 或 `git push`。

---

## 10. 验收标准（Success Criteria）

1. **模块 1（`toolbox-drawer`）**：左侧导航新增「其他工具」菜单；点击切换至响应式图标网格（无搜索栏、支持上下滚动与手柄焦点导航）；`App.vue` 支持 `?tool-window=1&tool-id=<id>` 独立挂载 `ToolHostShell.vue`；前端单测全部通过。
2. **模块 2（`tool-window-host`）**：点击抽屉图标弹出带原生 Windows 标题栏（跟随 DWM 深浅色）的独立 WebView2 窗口（共享主窗口 `ICoreWebView2Environment`）；再次点击激活已有窗口；主窗口最小化到托盘不影响工具窗口，退出时全部安全关闭；`Surface::ToolWindow` 权限隔离与按需订阅单测全部通过。
3. **模块 3（`ds-info-tool`）**：连接 DualSense / DualSense Edge 手柄后，打开「DS 手柄信息」独立窗口可正确展示硬件/固件信息与实时按键、摇杆、扳机、触控板、电量、IMU 状态；未连接 DS 手柄时有清晰空状态提示；无手柄采集延迟回归。

---

## 11. 分阶段落地路线图

| 阶段 | 对应模块 | 交付物 |
| :--- | :--- | :--- |
| **Phase 1：抽屉与前端框架** | `toolbox-drawer` | 左侧导航入口 + `ToolsDrawerView.vue` + 前端注册表 + `ToolHostShell.vue` + `useToolIpc.ts` + 单测 |
| **Phase 2：原生多窗口宿主与 IPC** | `tool-window-host` | 后端 `ToolRegistry` + `ToolWindow` + `ToolWindowManager` + `Surface::ToolWindow` 路由与主题/设备同步 + 单测 |
| **Phase 3：DS 手柄信息工具** | `ds-info-tool` | `DsInfoToolBackend`（Feature Report 异步读取与报文解析）+ `DsInfoTool.vue` 诊断面板 + 报文解析单测 |
| **Phase 4：体验增强（按需）** | 通用框架 | 窗口位置/尺寸记忆、工具增多后的搜索与分类筛选、DS5 控制测试（灯条/自适应扳机） |
