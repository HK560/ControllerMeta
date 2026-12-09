# System Architecture

ControllerMeta 是一个专为 Windows 平台打造的高性能游戏手柄诊断与配置工具。系统采用 **C++20/Win32 原生后端 + 嵌入式 WebView2 + Vue 3 SPA 前端** 的混合架构。

---

## 1. 宏观模块拓扑

```mermaid
graph TD
    subgraph "Native Backend (C++20 / Win32)"
        GM[GamepadManager] -->|Enumeration & Monitor| I[IGamepad Interface]
        GM -->|WM_INPUT Hot Path| HID[GamepadHID]
        GM -->|Polling Thread| XI[GamepadXInput]
        GM -->|Direct HID Poll| DHID[Direct HID Thread]

        DP[DataPipeline] -->|Snapshot Fetch| GM
        DP -->|8ms Scheduled Flush / Realtime HID Flush| WV[WebView2 Control]

        IR[IpcRouter] -->|JSON Commands| DP
        IR -->|Control Flow| GM
        IR -->|Settings IO| SM[SettingsManager]

        OS[OverlayServer<br/>HTTP / SSE] -->|Realtime Stream| OBS[OBS Browser Source]
        DP -->|Broadcast| OS
    end

    subgraph "Frontend SPA (Vue 3 + Vite + Tailwind CSS v4)"
        WV -->|IPC postMessage| App[App.vue]
        App -->|Props / State| Views[Dashboard / Latency / Resolution]
        Views -->|Canvas / Buffer| SP[StickPlot.vue]
        App -->|IPC send| IR
    end
```

---

## 2. 核心源码目录拓扑

```text
src/                      # C++20 Win32 后端源码
  ControllerMeta.cpp      # WinMain、WebView2 宿主环境、Win32 窗口生命周期
  GamepadManager.cpp      # 手柄设备生命周期管理、设备枚举与多协议协调
  GamepadHID.cpp          # 原始 HID 协议采集与自定义报文解析
  GamepadXInput.cpp       # XInput 协议轮询采集
  GamepadDInput.cpp       # DirectInput 回退支持
  DataPipeline.cpp        # 手柄数据推送流水线（定时推送与实时批处理）
  IpcRouter.cpp           # 前后端 IPC 消息解析与分发中心
  SettingsManager.cpp     # 配置与用户持久化状态管理
  OverlayServer.cpp       # OBS Browser Source 专用的嵌入式 HTTP / SSE 服务器
  UpdateChecker.cpp       # 安全自动更新检测（GitHub Releases）
  SteamServiceImpl.cpp    # Steamworks SDK 适配实现（仅在 CM_STEAM_BUILD 生效）
include/                  # C++ 头文件与接口定义
  IGamepad.h              # 手柄设备抽象接口
  GamepadHID.h / XInput.h # 各协议设备实现接口
  ISteamService.h         # Steam 门面接口定义
  SteamServiceNull.h      # Steam 安全空实现（非 Steam 版使用）
  Logger.h                # 本地多级别文件日志
  rapidjson/              # Vendored RapidJSON 头文件（只读，勿修改）
frontend/src/             # Vue 3 + Vite + Tailwind CSS v4 单页应用源码
  App.vue                 # 根组件、WebView2 IPC 消息监听与路由分发
  main.ts                 # 前端应用入口
  style.css               # 全局样式与 CSS 变量系统
  views/                  # 业务主视图（Dashboard, Latency, Settings, Overlay 等）
  components/             # 界面组件（StickPlot 摇杆绘制、TriggerBar 扳机条等）
  composables/            # 组合式函数（IPC 桥接、手柄状态管理）
  types/ipc.ts            # 与 C++ 后端严格对齐的 IPC TypeScript 类型定义
```

---

## 3. 核心设计要点与更深层次文档

- **数据采集流水线与零延迟**：详情参阅 [`docs/design-docs/data_acquisition.md`](docs/design-docs/data_acquisition.md)
- **回报率与抖动计算法**：详情参阅 [`docs/design-docs/polling_rate_calculation.md`](docs/design-docs/polling_rate_calculation.md)
- **多实例隔离与崩溃转储**：详情参阅 [`docs/design-docs/architecture.md`](docs/design-docs/architecture.md)
- **Steam 接口抽象规范**：详情参阅 [`docs/design-docs/steam_service_design.md`](docs/design-docs/steam_service_design.md)
- **安全边界与信任模型**：详情参阅 [`docs/design-docs/security_boundaries.md`](docs/design-docs/security_boundaries.md)
- **OBS / 桌面 Overlay 系统**：详情参阅 [`docs/design-docs/overlay.md`](docs/design-docs/overlay.md)
- **完整构建指南**：详情参阅 [`docs/build.md`](docs/build.md)
