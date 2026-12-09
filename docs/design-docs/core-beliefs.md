# Core Beliefs & Engineering Philosophy

本项目（ControllerMeta）的核心定位是 **Windows 平台高精度、低延迟的游戏手柄诊断与配置工具**。为了保障手柄数据的极速采集与应用的绝对稳定，所有架构设计与代码实现必须坚守以下核心工程信念：

---

## 1. 采集性能与零延迟退化（Latency & Zero-Regression）

- **数据流水线是绝对热路径**：手柄采集数据流水线（WM_INPUT / Direct HID 轮询 -> 报告解析 -> 数据批处理 -> 前端推送）是整个应用的生命线。
- **严禁热路径分配与耗时调用**：
  - 轴映射表（Axis Mapping Table）在 `Initialize()` 时一次性预计算生成，严禁在 `ParseHidReport()` 逐包循环中重新构造。
  - 回报率（Polling Rate）与抖动（Jitter）统计采用增量更新（例如每 16 个报文计算一次），禁止每次报文到来都做昂贵的浮点或数组重算。
  - 互斥锁（Mutex）持有时间必须压缩到微秒级：仅在拷贝手柄瞬时状态快照时持有锁，JSON 序列化与格式转换必须在锁外完成。
- **后台高频线程无阻塞/无繁忙轮询**：Direct HID 轮询线程使用 `WaitForMultipleObjects` 或精确等待，严禁 `while(true)` 空转浪费 CPU。

---

## 2. 进程与硬件通信隔离（Boundary Isolation）

- **双端严格分工**：
  - **C++20 后端**：负责直接与 OS 内核驱动打交道（Raw Input、Direct HID、XInput、DirectInput、GameInput、Win32 窗口宿主），专注性能、硬件通信与本地系统 API。
  - **Vue 3 前端**：负责交互呈现、可视化图表渲染、国际化（i18n）与用户体验，通过 WebView2 异步 JSON 消息桥接通信。
- **Steam 接口完全门面化（ISteamService）**：
  - 严禁在业务逻辑中直接书写 `#ifdef CM_STEAM_BUILD` 或直接包含 Steamworks SDK 头文件。
  - 所有 Steam 能力通过 `SteamService()` 抽象接口访问；非 Steam 构建统一路由至 `SteamServiceNull` 安全空实现。
  - `SteamService().Update()` 仅允许在 UI 线程的全局数据刷新定时器中调用（默认 8ms），严禁进入 `WM_INPUT`、HID 报告解析或采集热路径。

---

## 3. 现代化 C++ 稳健性（Modern & Safe C++）

- **现代 C++20 规范**：优先使用现代 C++ 特性（RAII、`std::span`、结构化绑定、智能指针）。禁止裸 `new`/`delete`。
- **确定性资源管理（RAII）**：所有 Win32 句柄、COM 引用、内存映射均由 RAII 封装，保障异常安全。
- **JSON 构建安全性**：统一使用 RapidJSON 的 `Document`/`Writer`/`StringBuffer`，严禁使用字符串拼接或 `std::ostringstream` 构建 JSON 消息。

---

## 4. 前端渲染性能与直观设计

- **Canvas 离屏缓冲与非响应式设计**：
  - 摇杆轨迹绘制必须使用离屏 Canvas（Offscreen Canvas）绘制静态背景网格。
  - 轨迹采样点使用环形缓冲区（Circular Buffer），严禁将高频采样点放入 Vue 的深层响应式（`reactive`）系统，避免过度触发 Vue 渲染机制。
- **简约、克制、去面板化**：
  - 坚持 Tailwind CSS v4 工具优先，多利用留白与字阶划分层级，严禁无意义嵌套边框和多层阴影卡片。
  - 动效必须克制流畅，服务于数据可视化与操作反馈。
