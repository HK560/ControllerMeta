# 外部覆盖层开发文档

> 本文档介绍 外部覆盖层功能的实现原理，以及如何在此基础上扩展新的覆盖层面板。

---

## 概述

外部覆盖层功能允许 OBS Studio 等录播软件通过 **Browser Source** 采集摇杆轨迹的实时可视化画面，背景完全透明，且即使主程序窗口最小化也能正常工作。

> 2026-03 新增“最小化到系统托盘”后，主窗口可在最小化/关闭时隐藏到托盘，覆盖层与采集流程继续运行，更适合长时间后台监控。
>
> 2026-04 新增“桌面 Overlay 浮窗”后，设置页除了继续提供 Browser Source URL，也可以直接创建独立的桌面顶置窗口。该窗口仍然复用同一套 overlay 页面和 `OverlayServer` SSE 通路，但承载方式从外部浏览器扩展到了原生 Win32/WebView2 浮窗。
>
> 如果目标是“新增一个新的 overlay 组件/模板”，请优先阅读 [新增 Overlay 组件开发指南](./overlay_component_development.md)。

### 方案选型：内嵌 HTTP/SSE 服务器

选用内嵌 HTTP/SSE 服务器（`OverlayServer`）而非创建第二个 Win32/WebView2 窗口的原因：

| 方案                          | 问题                                                                                                        |
| ----------------------------- | ----------------------------------------------------------------------------------------------------------- |
| 第二个 WebView2 窗口          | 主窗口最小化后，第二个窗口同样可能不被 OBS 窗口采集；额外 ~100 MB 内存；透明度在不同 DPI/GPU 驱动下兼容性差 |
| HTTP/SSE + OBS Browser Source | OBS Browser Source 在独立 CEF 进程中运行，不受主窗口状态影响；渲染完全由 OBS 负责，不占用主程序 GPU         |

对于新的桌面浮窗场景，这个取舍并不冲突：

- OBS / Browser Source 仍优先使用 `OverlayServer`
- 桌面浮窗则新增 `DesktopOverlayWindowManager + DesktopOverlayWindow` 作为另一种承载层
- 两者共享同一套前端 overlay hash 路由和同一个 SSE 数据源

---

## 架构

### 组件职责

```
src/OverlayServer.cpp
  ├── GET /            → 返回释放到 AppData 的 Vue SPA 入口（Release）或调试说明页（Debug）
  ├── GET /assets/*    → 返回释放到 AppData 的静态资源（JS/CSS/图片/模型等）
  ├── GET /events      → SSE 长连接流，推送 gamepad_data / theme_update / settings_update
  └── GET /theme       → 返回当前主题 JSON，供覆盖层初次加载时同步

frontend/src/App.vue
  ├── 正常模式  → window.chrome.webview IPC ← C++ WebView2
  └── 覆盖层模式 → EventSource('/events') ← OverlayServer SSE
                   （通过 URL hash 和 window.chrome.webview 缺失双重检测）

frontend/src/views/*OverlayView.vue
  ├── OverlayView.vue          → 摇杆轨迹覆盖层 (#overlay)，内含 StickOverlay 组件
  ├── StickWaveOverlayView.vue → 摇杆输出双轴实时波形覆盖层 (#stick-wave-overlay)
  ├── StickStepOverlayView.vue → 摇杆最近区间步进值占比统计覆盖层 (#stick-step-overlay)
  ├── GamepadOverlayView.vue   → 完整手柄外壳与按键/摇杆/扳机动效 (#gamepad-overlay)
  ├── MotionOverlayView.vue    → 3D 姿态可视化覆盖层 (#motion-overlay)
  ├── StatsOverlayView.vue     → 延迟/回报率/抖动实时仪表 (#stats-overlay)
  ├── GyroOverlayView.vue      → 陀螺仪与加速度计波形覆盖层 (#gyro-overlay)
  └── ButtonOverlayView.vue    → 按键与扳机触发检测覆盖层 (#button-overlay)

src/DesktopOverlayWindowManager.cpp
  ├── 管理多个桌面浮窗实例
  ├── 恢复 / 持久化 `desktop_overlays`
  └── 保证桌面浮窗运行时 `OverlayServer` 处于可用状态

src/DesktopOverlayWindow.cpp
  ├── Win32 置顶透明窗口
  ├── 内部承载 WebView2
  ├── 导航到 `http://localhost:<port>/?desktop-overlay=1&overlay-id=...#<route>`
  ├── 为 WebView2 开启 non-client region support
  └── 负责透明热区命中、前端驱动缩放与窗口几何持久化
```

### 数据流

```
C++ WM_TIMER (8ms ≈ 125fps)
  └── FlushGamepadData()
        ├── g_overlayServer.BroadcastGamepadData(json)   ← 始终执行（OBS 持续更新）
        └── PostJson(json)                                ← 仅在 g_windowActive 时执行
              ↓
        SSE 帧 "data: {...}\n\n" 推送至所有 SSE 客户端
              ↓
        EventSource.onmessage → handleBackendMessage(data)
              ↓
        overlayMaxPoints / overlayResetSignal / 传感器状态更新
              ↓
        对应的 *OverlayView.vue → Canvas / DOM / Three.js rAF 渲染
```

### 覆盖层模式检测（`App.vue`）

```javascript
const isDesktopOverlayHost =
  new URL(window.location.href).searchParams.get("desktop-overlay") === "1";

const isOverlayServerClient =
  !window.chrome?.webview || window !== window.parent || isDesktopOverlayHost;

const isOverlayMode =
  isOverlayServerClient && window.location.hash.startsWith("#");
```

满足以下任一来源时都会进入覆盖层客户端模式：

1. Browser Source / 普通浏览器访问（`window.chrome.webview` 不存在）
2. iframe 预览（如 `ObsSettingsView.vue` 内部预览）
3. 桌面浮窗 WebView2 宿主显式带 `?desktop-overlay=1`

随后再根据 URL hash 判断具体模板（`#overlay`, `#stick-wave-overlay`, `#stick-step-overlay`, `#gamepad-overlay`, `#motion-overlay`, `#stats-overlay`, `#gyro-overlay`, `#button-overlay`）。

### 预设模板对照矩阵

| 模板 ID | 对应路由 | 前端视图组件 | 默认尺寸 | 核心渲染技术 |
| :--- | :--- | :--- | :--- | :--- |
| `gamepad` | `#gamepad-overlay` | `GamepadOverlayView.vue` | 960 × 540 | SVG 矢量手柄外壳 + CSS 状态驱动 |
| `sticks` | `#overlay` | `OverlayView.vue` | 720 × 420 | `StickOverlay.vue` Canvas 轨迹渲染 |
| `stick-wave` | `#stick-wave-overlay` | `StickWaveOverlayView.vue` | 640 × 240 | Canvas 双轴实时示波器波形（自适应降采样兼容 8K+ 手柄） |
| `stick-step` | `#stick-step-overlay` | `StickStepOverlayView.vue` | 320 × 184 | 增量滑动窗口步进统计 + 100% 堆叠占比带 + 去面板化极简水平进度条 |
| `motion` | `#motion-overlay` | `MotionOverlayView.vue` | 520 × 520 | Three.js (WebGL) 3D 手柄旋转模型 |
| `stats` | `#stats-overlay` | `StatsOverlayView.vue` | 560 × 320 | 等宽数值 HUD + SVG 延迟波动条 |
| `gyro` | `#gyro-overlay` | `GyroOverlayView.vue` | 360 × 480 | 三轴传感器角速度实时仪表盘 |
| `buttons` | `#button-overlay` | `ButtonOverlayView.vue` | 640 × 180 | 按键与扳机触发检测紧凑指示条 |

覆盖层模式下，`onMounted` 会：

1. 添加 `overlay-mode` CSS class（确保 html/body 背景透明）
2. 先 `fetch('/theme')` 同步主题（避免短暂显示错误主题）
3. 建立 `EventSource(sseUrl)` 长连接
4. 跳过所有 WebView2 IPC 注册逻辑

---

## HTTP 服务端点

| 端点      | 方法 | 说明                                                                                                            |
| --------- | ---- | --------------------------------------------------------------------------------------------------------------- |
| `/`       | GET  | 返回 Vue SPA 入口。Release 从当前实例 AppData 中已释放的前端目录读取；Debug 返回含跳转链接的说明页                  |
| `/assets` | GET  | 返回同一前端目录中的静态文件（JS / CSS / 图片 / 3D 模型等），并做基础 MIME 识别与路径规范化                         |
| `/events` | GET  | SSE 长连接。响应头 `Content-Type: text/event-stream`，连接后立即发送当前 `theme_update` 和 `settings_update` 帧 |
| `/theme`  | GET  | 返回当前主题 JSON：`{"type":"theme_update","theme":"dark"}`，用于初次加载的主题同步                             |

### 监听、并发与 CORS

- 服务只绑定 `127.0.0.1`，不会把手柄实时状态暴露到局域网；需要跨机器采集时应另行设计带认证的转发层。
- CORS 只对 `localhost` / `127.0.0.1` / `[::1]` 来源或 `file://`、`null` 回显 `Access-Control-Allow-Origin`；其他网页无法直接读取 SSE 或主题数据。
- 并发连接上限为 24，请求头阶段 250 毫秒收包超时、16 KB 大小上限；超限或慢速读取会被断开，由客户端自动重连。
- 采集热路径只负责把帧写入有界队列（上限 240 帧，溢出丢弃最旧帧），网络发送由独立 sender 线程串行执行，因此不会阻塞 `WM_INPUT` 或 UI 线程。
- `OverlayServer::Stop()` 会关闭监听套接字、`shutdown` 所有客户端连接，并 join accept / sender / 客户端工作线程后才返回。

---

## SSE 事件格式

所有事件均为标准 SSE 帧：`data: {json}\n\n`

| `type`            | 触发时机                              | 关键字段                                                                              |
| ----------------- | ------------------------------------- | ------------------------------------------------------------------------------------- |
| `gamepad_data`    | 每 8ms，设备状态更新                  | `connected`, `deviceName`, `leftStick[]`, `rightStick[]`, `reportRate`, `latency` 等 |
| `theme_update`    | 主题切换时；新 SSE 客户端连接时       | `theme: "dark" \| "light"`                                                            |
| `settings_update` | maxPoints 变更时；新 SSE 客户端连接时 | `maxPoints: number`                                                                   |

新客户端连接到 `/events` 时，服务器会立即顺序发送 `theme_update` 和 `settings_update`，确保覆盖层初始状态与主应用一致。

---

## IPC 消息（WebView2 主应用 ↔ C++ 后端）

以下为覆盖层相关的 IPC 消息，完整 IPC 表见 [architecture.md](./architecture.md)。

### 前端 → 后端

| `type`                    | 触发时机                              | 字段                       | 说明                                                    |
| ------------------------- | ------------------------------------- | -------------------------- | ------------------------------------------------------- |
| `set_overlay_server`      | 设置页面开关切换；应用启动时          | `enabled: boolean`         | 启动或停止 `OverlayServer`，后端始终回传 `overlay_info` |
| `update_overlay_theme`    | 用户切换主题；应用启动时              | `theme: "dark" \| "light"` | 将主题广播给所有 SSE 客户端                             |
| `update_overlay_settings` | `state.maxSamples` 变化时；应用启动时 | `maxPoints: number`        | 将 maxPoints 广播给所有 SSE 客户端                      |
| `get_overlay_info`        | 设置页面加载时                        | —                          | 查询服务器端口和运行状态                                |
| `create_desktop_overlay`  | 用户在 Overlay 设置页新建桌面浮窗     | `templateId: string`       | 创建一个新的桌面浮窗实例并自动持久化                    |
| `update_desktop_overlay`  | 预留给后续管理扩展                    | `id: string`, `templateId?` | 当前设置页不再暴露模板切换，现阶段主要保留给后续扩展 |
| `delete_desktop_overlay`  | 用户删除桌面浮窗保存项                | `id: string`               | 删除配置项，不再自动恢复                                |
| `list_desktop_overlays`   | 设置页加载时                          | —                          | 获取桌面浮窗列表                                        |
| `desktop_overlay_scale_step`   | 用户在设置页点击 `-10% / +10%` | `id: string`, `direction` | 以 10% 固定步进按模板默认比例缩放 |
| `desktop_overlay_apply_scale`  | 用户在设置页输入比例值        | `id: string`, `scale`      | 直接套用一个绝对缩放比例并保持中心点 |

### 后端 → 前端

| `type`         | 触发时机                                       | 字段                               | 说明                          |
| -------------- | ---------------------------------------------- | ---------------------------------- | ----------------------------- |
| `overlay_info` | 响应 `set_overlay_server` / `get_overlay_info` | `port: number`, `running: boolean` | 用于 ObsSettingsView 显示 URL |
| `desktop_overlay_list` | 响应 `list_desktop_overlays` | `items: [...]` | 用于设置页展示全部桌面浮窗配置 |
| `desktop_overlay_state_changed` | 响应桌面浮窗创建 / 更新 / 删除 / 缩放 | `items: [...]` | 用于设置页实时刷新桌面浮窗列表 |

## 桌面浮窗行为

## 现有模板

- `#overlay`：摇杆轨迹
- `#gamepad-overlay`：完整手柄布局；默认跟随主界面 `GamepadVisualizer` 的手动布局切换（经由 `update_overlay_visualizer_layout` → SSE `visualizer_layout` 同步），也支持在 URL 中通过 `?layout=auto|xbox|xbox-sym|switch|ds4|ds5|dse` 强制指定布局
- `#motion-overlay`：姿态预览
- `#stats-overlay`：显示回报率、抖动、数据包延迟和连接时间的紧凑统计面板
- `#gyro-overlay`：紧凑 `3:4` 陀螺仪广播 overlay，背景双层 IMU 波形，前景显示 Gyro XYZ、Accel XYZ 与采样率；在 hash 路由后追加 `?s` 可只显示底部状态栏，例如 `http://localhost:24560/#gyro-overlay?s`
- `#button-overlay`：实时按键显示 overlay，仅显示当前被按下的按键 Token，无按键被按下时完全透明。

- 窗口保持 topmost
- WebView2 内容区保持整窗透明铺满
- 通过页面顶部的 `app-region: drag` 拖拽条移动窗口
- 桌面浮窗自身不再显示可见缩放控件
- Overlay 设置页通过“新建浮窗”对话框统一选择模板，避免为每种模板单独铺一排创建按钮
- 已创建浮窗的模板类型在当前版本中固定，不再在列表里提供二次切换入口
- Overlay 设置页提供 `10% ~ 200%` 的比例输入框，以及 `-10% / +10%` 快速调整按钮
- `sticks / gamepad / motion / stats / gyro` 都会按各自模板默认宽高比等比缩放
- 该比例控制现在会同时驱动原生窗口尺寸和 WebView 内容 `ZoomFactor`，因此缩小时是整体等比缩放，而不是仅把同一套前端布局硬塞进更小窗口

### 持久化

- 所有桌面浮窗配置保存在 `settings.json -> desktop_overlays`
- 启动时自动恢复全部已保存窗口
- 若原坐标掉到屏幕外，恢复逻辑会回退到主显示器可见区域

---

## 状态同步机制

### 可视化布局同步

```
主界面切换布局（GamepadVisualizer.vue）
  → localStorage('cs_visualizer_layout_override')
  → IPC update_overlay_visualizer_layout { layout }
    → IpcRouter.cpp → g_overlayServer.SetVisualizerLayout(layout)
      → SSE "data: {\"type\":\"visualizer_layout\",\"layout\":\"...\"}\n\n"
        → App.vue 派发 CustomEvent('visualizer_layout')
          → GamepadVisualizer.vue (若无 URL ?layout= 强制覆盖则实时切换)
```

### 主题同步

```
用户切换主题
  → SettingsView.setTheme()
    → IPC update_overlay_theme { theme }
      → ControllerMeta.cpp: g_overlayServer.SetTheme(theme)
        → SSE 广播 theme_update 给所有活跃客户端
          → App.vue handleBackendMessage: document.documentElement.setAttribute('data-theme', ...)
            → StickPlot MutationObserver 监听 data-theme 变化 → updateThemeColors()
```

新客户端连接时，`HandleClient()` 在锁外立即发送当前 `themeFrame`，保证初始状态正确。

### maxPoints 同步

```
用户调整采集数上限
  → state.maxSamples 变化
    → watch(() => state.maxSamples, ...) → IPC update_overlay_settings { maxPoints }
      → g_overlayServer.SetMaxPoints(maxPoints)
        → SSE 广播 settings_update
          → 覆盖层 handleBackendMessage: overlayMaxPoints.value = data.maxPoints
            → <OverlayView :maxPoints="overlayMaxPoints"> → <StickPlot :maxPoints="...">
              → StickPlot watch maxPoints → 重建循环缓冲区
```

### Stats Overlay 连接时间

`#stats-overlay` 是一个纯模板型 overlay：

- 回报率、抖动、数据包延迟直接复用现有 `gamepad_data`
- 不新增后端 IPC 或 SSE 状态
- 连接时间由前端本地计时
- 面板样式使用独立的固定 `80%` 透明卡片，但颜色仍复用现有主题变量与 `ui_sync` 链路，因此会自动跟随设置里的深浅模式与语言

计时规则：

- 收到 `connected: true` 且当前没有计时中的设备时开始计时
- `deviceName` 变化时清零并重新开始
- 收到 `connected: false` 时重置为 `00:00`

### Stats Overlay 手柄名称与自适应滚动

在 4 张指标卡片上方提供独立的设备名称卡片，宽度与下方 400px 网格对齐：

- **名称优先级**：优先显示用户本地保存的自定义名称（`customName`，来源于 `user_devices.json`）；无自定义名称时智能去除 `(VID:XXXX PID:XXXX)` 等硬件底层后缀展示友好设备名；未连接时显示占位文案。
- **自动溢出滚动**：利用 `ResizeObserver` 动态检测文字渲染宽度与卡片容器宽度。仅当文本超出组件宽度时激活 GPU 硬件加速的无缝跑马灯（Marquee）动画，左右两侧辅以渐隐遮罩（`mask-image`）；未超出时静止对齐，不产生额外动效。

因此它可以继续复用 Browser Source、主应用预览 iframe 和桌面浮窗三种承载方式，而不需要额外的数据通路。

### Gyro Overlay

`#gyro-overlay` 也是一个纯模板型 overlay：

- 直接复用现有 `imu_data / imu_state` 事件流
- 不新增后端 IPC 或 SSE 状态
- 背景使用两层 `MotionWaveform`：
  - 上层显示 `gx / gy / gz`
  - 下层显示 `ax / ay / az`
- 底部单条 HUD 常驻显示：
  - `Gyro X / Y / Z`
  - `Accel X / Y / Z`
  - `Sample Rate`
- 当 URL 使用 `#gyro-overlay?s` 这种 hash 路由参数形式时：
  - 仍继续消费 IMU 数据
  - 背景图表隐藏
  - 只保留底部 HUD 状态栏

状态规则：

- 收到 IMU 样本后，用最新一帧刷新 HUD 当前值
- 采样率直接复用波形组件的 `getSampleRate()`
- 当设备断开、设备不支持 IMU，或尚未收到任何有效 IMU 样本时：
  - 两层波形清空
  - HUD 数值显示 `--`
  - 状态文本显示 `No IMU data`

因此它可以继续复用 Browser Source、主应用预览 iframe 和桌面浮窗三种承载方式，而不需要新的后端数据通路。

### 设备切换 / 断开时清除轨迹

`App.vue` 中 `handleBackendMessage` 的逻辑：

```javascript
// 断开时清除
if (data.connected === false && isOverlayMode) {
  overlayResetSignal.value++;
  overlayLastDeviceName = "";
}

// 设备切换时清除
if (isOverlayMode && data.deviceName) {
  if (overlayLastDeviceName && data.deviceName !== overlayLastDeviceName) {
    overlayResetSignal.value++;
  }
  overlayLastDeviceName = data.deviceName;
}
```

`StickPlot` 监听 `resetSignal` prop 变化并调用 `clearTrail()`：

```javascript
watch(
  () => props.resetSignal,
  () => {
    clearTrail();
  },
);
```

### 窗口焦点优化

`WM_ACTIVATE` → `g_windowActive` 布尔值：

```cpp
case WM_ACTIVATE:
    g_windowActive = (LOWORD(wParam) != WA_INACTIVE);
    return 0;
```

`FlushGamepadData()` 中：

```cpp
g_overlayServer.BroadcastGamepadData(json);   // 始终执行，OBS 不中断

if (g_webview && g_windowActive)
    PostJson(json);                             // 失去焦点时跳过，省 GPU/CPU
```

---

## 添加新覆盖层面板

以下以新增"按键可视化"面板（hash `#button-overlay`）为例，展示完整扩展流程。

### 步骤 1：创建 Vue 视图组件

新建 `frontend/src/views/ButtonOverlayView.vue`，参考 `OverlayView.vue` 的结构：

- 根容器 `background: transparent`，`width/height: 100vw/vh`
- 渲染 `GamepadVisualizer` 组件并传入 `:hideControls="true"`（若支持）

### 步骤 2：在 App.vue 中路由

```javascript
// 在 isOverlayMode 之后新增：
const isButtonOverlay =
  !window.chrome?.webview && window.location.hash === "#button-overlay";
```

```vue
<!-- template 中 -->
<ButtonOverlayView v-if="isButtonOverlay" :state="state" />
<OverlayView
  v-else-if="isOverlayMode"
  :leftStickBatch="leftStickBatch"
  :rightStickBatch="rightStickBatch"
  :maxPoints="overlayMaxPoints"
  :resetSignal="overlayResetSignal"
/>
```

**注意**：`isButtonOverlay` 的检测条件要比 `isOverlayMode` 更具体（`===` vs `startsWith`），避免冲突。

### 步骤 3：在 ObsSettingsView 中注册模板

`frontend/src/views/ObsSettingsView.vue` 的 `overlayTemplates` 数组：

```javascript
const overlayTemplates = [
  {
    id: "gamepad",
    path: "#gamepad-overlay",
  },
  {
    id: "sticks",
    path: "#overlay",
  },
  {
    id: "buttons",
    path: "#button-overlay", // 新增
  },
];
```

UI 会自动渲染新选项卡，并提供实时预览，无需修改模板。

### 步骤 4：添加 i18n 翻译

`frontend/src/i18n/locales/en.json`（在 `overlay` 节点内）：

```json
"panel_buttons_title": "Button Visualizer",
"panel_buttons_desc":  "Real-time button and trigger state display"
```

`frontend/src/i18n/locales/zh.json`（在 `overlay` 节点内）：

```json
"panel_buttons_title": "按键可视化",
"panel_buttons_desc":  "实时按键与扳机状态显示"
```

**命名规则**：i18n key 为 `panel_${panel.id}_title` / `panel_${panel.id}_desc`，`id` 与 `overlayPanels` 数组中的 `id` 字段一致。

### 步骤 5：重新构建

```bash
cd frontend && npm run build
```

然后在 Visual Studio 中切换到 Release | x64 并重新编译，将新 HTML 嵌入 EXE 资源。

---

## C++ OverlayServer API

```cpp
class OverlayServer {
public:
    // 启动 HTTP 服务器，返回实际绑定的端口，失败返回 -1
    int Start(int preferredPort = 24560);

    void Stop();

    // 向所有活跃 SSE 客户端广播 gamepad JSON（线程安全）
    void BroadcastGamepadData(const std::string& json);

    // 广播 theme_update 事件并持久化当前主题（新客户端连接时会发送）
    void SetTheme(const std::string& theme);  // "dark" | "light"

    // 广播 settings_update 事件并持久化 maxPoints（新客户端连接时会发送）
    void SetMaxPoints(int maxPoints);

    int  GetPort()      const;
    bool IsRunning()    const;
};
```

`BroadcastFrame()`（私有）：持有 `m_clientsMutex` 时调用，向所有客户端发送帧并自动清理断开连接。

---

## Debug 模式调试

Debug 构建下，`GET /` 返回说明页而非真实 SPA。可通过以下方式调试覆盖层：

1. 启动前端 Vite dev server：`cd frontend && pnpm dev`
2. 在浏览器 Console 中设置 SSE URL 覆盖（使 dev overlay 连接 C++ SSE 端点）：
   ```javascript
   localStorage.setItem("cm_sse_url", "http://localhost:24560/events");
   ```
3. 访问 `http://localhost:5173/#overlay`

此方式支持前端热重载，同时接收真实的 C++ 后端数据。

---

## OBS 配置步骤

1. OBS → 来源 → 浏览器（Browser Source）
2. URL：设置页面中显示的 URL（如 `http://localhost:24560/#overlay`）
3. 宽/高：按需设置（摇杆图推荐 600×300）
4. **取消勾选** "不可见时关闭源（Shutdown source when not visible）"
5. **勾选** "允许透明度（Allow transparency）"
6. 点击"刷新（Refresh）"

### 摇杆轨迹常用自定义 CSS 变量（`#overlay` / `.cm-overlay--sticks`）

- `--cm-sticks-size` / `--cm-sticks-single-size` / `--cm-sticks-gap`：控制双摇杆/单摇杆圆盘尺寸与间距。
- `--cm-stick-trail-size`：轨迹光点最新端的最大直径（逻辑 px，默认 `7px`，最旧端按比例渐细至 `0.32×`）。
- `--cm-stick-dot-size`：当前摇杆位置中心实心点直径（逻辑 px，默认 `12px`，外/中光晕按 `2.8×` / `1.8×` 半径等比缩放）。

### 摇杆输出实时曲线图（`#stick-wave-overlay` / `.cm-overlay--stick-wave`）

- 直接复用现有 `gamepad_data` 的 `leftStickBatch` / `rightStickBatch` 与 `overlayResetSignal`，无需新增后端 IPC。
- 按时间窗口动态降采样（`minSampleIntervalMs = max(2, windowMs / 640)`）并采用无 `shadowBlur` 双层描边与预分配 TypedArray，兼容 8K+ 高回报率手柄且保持极低 OBS CEF 渲染开销。
- 支持 URL 参数：`?r` / `?stick=r|l`、`?axes=xy|x|y`、`?window=3`、`?range=1`、`?hud=1|0`、`?grid=1|0`、`?fill=1|0`、`?glow=1|0`、`?bg=0`、`?lineWidth=2.2`、`?xColor`、`?yColor`。
- 支持 CSS 变量定制颜色、线条粗细、缩进与量程（`--cm-stick-wave-range` / `--cm-stick-wave-inset-x` / `--cm-stick-wave-inset-y`）以及 `LS/RS` 徽章和数值大小（`--cm-stick-wave-badge-size` / `--cm-stick-wave-badge-height` / `--cm-stick-wave-readout-size` 等）。

### 摇杆步进值分布统计（`#stick-step-overlay` / `.cm-overlay--stick-step`）

- 直接复用现有 `gamepad_data` 的 `leftStickBatch` / `rightStickBatch`、`state.debugAxes` 与 `overlayResetSignal`，无需新增后端 IPC。
- 内部采用零对象分配的双 `Float64Array` 环形缓冲增量滑动窗口计数器（共享自 `resolutionStepStats.ts`），同时维护 `raw`（原始 HID/XInput 整数步进）与 `norm`（归一化浮点步进）两套统计，并在 ~10Hz 节拍下更新视图，兼容 8K+ 高回报率手柄且保持极低 OBS 渲染开销。
- 支持 URL 参数：`?l`/`?r`、`?lx`/`?ly`/`?rx`/`?ry`、`?axis=xy|x|y`、`?window=5`、`?top=3`、`?source=auto|raw|norm`、`?bits=1|0`、`?count=1|0`、`?bar=1|0`、`?header=1|0`、`?footer=1|0`、`?hold=1|0`、`?bg=0`、`?decimals=1`，以及可选算法/过滤参数 `?gcd=1`（稳健 GCD 估算）、`?merge=1`（合并 ±1 LSB 映射桶）、`?clip=1`（过滤边界饱和残差）、`?dejitter=1`（过滤往复微抖）。
- 支持 CSS 变量（`--cm-stick-step-*`）定制底板、圆角、模糊、Top 1~5 与其余步进颜色、进度条不透明度与字号。
- 完整 OBS 自定义 CSS 变量清单见 `website/src/docs/zh/overlay-guide.md` 与 `website/src/docs/en/overlay-guide.md`。
