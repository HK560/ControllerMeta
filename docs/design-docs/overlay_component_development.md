# 新增 Overlay 组件开发指南

本文档面向维护者和 AI agent，说明 ControllerMeta 里“新增一个新的 overlay 组件/模板”到底要改哪些层、哪些情况需要加 IPC、哪些情况只改前端模板即可。

## 先记住的结论

- 现有 overlay 有三种承载方式，但复用同一套前端 hash 路由：
  - Browser Source / 浏览器：`OverlayServer` 提供 HTTP + SSE。
  - 桌面浮窗：`DesktopOverlayWindow` 承载 WebView2，但页面仍然走本地 `http://localhost:<port>/...`。
  - 主应用设置页预览：`ObsSettingsView.vue` 中的 iframe 直接预览同一个本地 URL。
- “新增模板”至少要同步两份注册表：
  - 前端：`frontend/src/utils/overlayTemplates.ts`
  - 后端：`src/OverlayTemplateRegistry.cpp`
- 如果新 overlay 只消费已有 `gamepad_data` / `theme_update` / `ui_sync` / `settings_update`，通常不需要新增后端 IPC。
- 如果新 overlay 需要独有状态或控制项，才需要继续扩 `IpcRouter.cpp`、`OverlayServer.cpp`、`frontend/src/types/ipc.ts` 等链路。

## 架构地图

### 1. 前端运行时识别

- `frontend/src/utils/overlayContext.ts`
  - 判断当前页面是不是 overlay client。
  - 区分普通主应用 WebView2、Browser Source、桌面浮窗 WebView2。
- `frontend/src/composables/useSettings.ts`
  - 导出 `isOverlayMode`、`isGamepadOverlayMode`、`isMotionOverlayMode`、`isDesktopOverlayHost` 等标志。
- `frontend/src/App.vue`
  - 按这些标志挂载对应的 overlay 视图。
  - overlay 模式下跳过主应用 IPC 初始化，改为连接 `EventSource('/events')`。

### 2. 模板注册与设置页

- `frontend/src/types/desktopOverlay.ts`
  - `DesktopOverlayTemplateId` 是前端模板 ID 的类型边界。
- `frontend/src/utils/overlayTemplates.ts`
  - 前端模板真相源：`id`、`route`、i18n key、默认宽高。
- `frontend/src/views/ObsSettingsView.vue`
  - Browser Source 预览下拉、复制 URL、新建桌面浮窗对话框，都来自 `overlayTemplates.ts`。

### 3. HTTP/SSE 服务

- `src/OverlayServer.cpp`
  - `/`、`/assets/*`：提供 overlay 页面及静态资源。
  - `/events`：推送 `gamepad_data`、`theme_update`、`settings_update`、`ui_sync`、`motion_settings`。
  - `/theme`：给新页面首次加载时同步主题和样式，避免闪主题。

### 4. 桌面浮窗

- `src/OverlayTemplateRegistry.cpp`
  - 后端模板真相源：`id`、`route`、默认宽高。
- `src/DesktopOverlayWindowManager.cpp`
  - 创建/恢复/删除桌面浮窗。
  - 把模板 ID 转成 `http://localhost:<port>/?desktop-overlay=1&overlay-id=...#route`。
- `src/DesktopOverlayWindow.cpp`
  - 创建透明顶置 Win32 窗口。
  - 在窗口里承载 WebView2。
  - 开启 `IsNonClientRegionSupportEnabled`，配合前端拖拽条实现拖动。
- `src/SettingsManager.cpp`
  - 持久化 `desktop_overlays`，启动时恢复。

### 5. 主应用 IPC

- `src/IpcRouter.cpp`
  - 处理 `set_overlay_server`、`update_overlay_theme`、`update_overlay_settings`、`update_overlay_styles`。
  - 处理 `create_desktop_overlay`、`list_desktop_overlays`、`delete_desktop_overlay`、缩放 IPC。
- `src/ControllerMeta.cpp`
  - 启动时先释放 Release 前端资源。
  - 设置 `OverlayServer` 静态根目录。
  - 初始化 `DesktopOverlayWindowManager` 并恢复已保存浮窗。

## 新增一个“纯模板型” Overlay 的标准步骤

这条路径适用于：新 overlay 只需要显示当前已有数据，不需要新 SSE 消息，也不需要新的设置项。

### 步骤 1：选 route，先避开 hash 冲突

当前运行时识别逻辑是：

- `hash.startsWith('#overlay')`
- `hash.startsWith('#gamepad-overlay')`
- `hash.startsWith('#motion-overlay')`

这意味着：

- `#stats-overlay` 安全。
- `#overlay-stats` 不安全，因为会被旧的 `isOverlayMode` 抢先命中。

如果要加全新模板，推荐使用新的完整前缀，例如 `#stats-overlay`、`#button-overlay`，并同步补新的布尔判断，而不是复用 `#overlay-*`。

### 步骤 2：新增 Vue 视图组件

常见位置：

- `frontend/src/views/StatsOverlayView.vue`
- `frontend/src/views/ButtonOverlayView.vue`

要求：

- 根容器保持透明背景。
- 不依赖主应用布局、导航或普通设置面板。
- 若运行在 overlay 场景，不能依赖 `window.open()`；外链仍走主应用 IPC。
- 尽量消费 `state`、现有批量点位或已存在的 SSE/IPC 数据。

### 步骤 3：扩运行时识别与挂载

至少检查这些文件：

- `frontend/src/utils/overlayContext.ts`
  - 新增 `isStatsOverlayMode` 之类的判定。
- `frontend/src/composables/useSettings.ts`
  - 导出新判定供其他模块使用。
- `frontend/src/App.vue`
  - 在 overlay 分支里挂载新组件。
  - 如果新组件也属于 overlay 上下文，记得让 `isAnyOverlay` 包含它，避免主应用 gamepad 导航误启动。

### 步骤 4：扩前端模板注册表

修改：

- `frontend/src/types/desktopOverlay.ts`
- `frontend/src/utils/overlayTemplates.ts`

要同步的字段：

- `id`
- `route`
- `titleKey`
- `descriptionKey`
- `defaultWidth`
- `defaultHeight`

这一步完成后，`ObsSettingsView.vue` 的 Browser Source 预览下拉和“新建桌面浮窗”模板选择会自动出现新模板。

### 步骤 5：扩后端模板注册表

修改：

- `src/OverlayTemplateRegistry.cpp`
- 如有必要，`include/OverlayTemplateRegistry.h`

前后端这里必须保持一致：

- `id` 完全一致
- `route` 完全一致
- 默认宽高语义一致

如果只改了前端没改后端，会出现：

- 设置页能选中模板；
- 但桌面浮窗创建时仍找不到模板，或走到错误 route，或尺寸错误。

### 步骤 6：补 i18n

新增：

- `frontend/src/i18n/locales/zh.json`
- `frontend/src/i18n/locales/en.json`

通常沿用命名：

- `overlay.panel_<id>_title`
- `overlay.panel_<id>_desc`

### 步骤 7：补最小测试

当前最适合补的地方：

- `frontend/src/utils/__tests__/overlayTemplates.test.ts`
  - 确认新模板出现在注册表中。
  - 确认 route 与默认比例正确。
- `frontend/src/utils/__tests__/overlayContext.test.ts`
  - 确认新 hash 不会被旧 `startsWith` 逻辑误判。

## 什么时候需要新增 IPC / SSE

如果新 overlay 只看已有 `gamepad_data`、主题、透明度、语言、maxPoints，一般不要加新 IPC。

只有出现下面情况才继续扩：

- overlay 需要新的专属实时数据。
- overlay 需要主应用里的新开关/新参数。
- 新客户端刚连上时必须立刻拿到某个缓存状态，而不能等下一帧。

### 典型扩展路径

#### 1. 新增前端类型与消费点

修改：

- `frontend/src/types/ipc.ts`
- `frontend/src/composables/useIPC.ts`
- `frontend/src/App.vue`
- 目标 overlay 视图或 composable

#### 2. 新增主应用 → 后端控制 IPC

修改：

- 发送端 Vue 组件
- `src/IpcRouter.cpp`

规则：

- C++ 里只用 RapidJSON 构造 JSON。
- 发回主应用统一走 `PostJson(...)`。

#### 3. 新增 OverlayServer 广播与新客户端首帧同步

如果 Browser Source / 桌面浮窗也需要这份数据，修改：

- `include/OverlayServer.h`
- `src/OverlayServer.cpp`

要做的事情通常包括：

- 增加一个缓存字段。
- 增加对应的广播方法。
- 在 `/events` 新客户端接入后立即补发。
- 若首屏就要正确展示，必要时把该状态并入 `/theme` 的首个返回值，或单独补一个初始 fetch 端点。

#### 4. 如需持久化，再改 SettingsManager

修改：

- `include/SettingsManager.h`
- `src/SettingsManager.cpp`

同时确认：

- `SaveToFile()`
- `LoadFromFile()`
- `SaveFrontendSettings()`

三处都把后端托管字段带上。

## 桌面浮窗的特殊约束

### URL 构造方式

桌面浮窗不是直接加载 `app.assets`，而是导航到本地 HTTP 地址：

```text
http://localhost:<port>/?desktop-overlay=1&overlay-id=<id>#<route>
```

关键意义：

- 页面仍然作为 overlay client 走 SSE。
- 但因为显式带了 `desktop-overlay=1`，即使它运行在 WebView2，也不会误判成主应用。

### 拖拽与点击穿透

- `DesktopOverlayWindow.cpp` 会定时检查鼠标位置。
- 只有顶部拖拽条区域是可交互的。
- 其余区域通过 `WS_EX_TRANSPARENT` 让鼠标穿透。
- 前端 `DesktopOverlayFrame.vue` 的拖拽条必须保留 `app-region: drag`。

如果新 overlay 想改整窗命中行为，必须同时理解：

- 原生端的 `IsInteractivePoint()`
- 前端的 `DesktopOverlayFrame.vue`
- WebView2 的 non-client region 支持

### 尺寸来源

桌面浮窗缩放按模板默认宽高等比缩放，所以新增模板时：

- 默认宽高要靠谱；
- 否则设置页的比例输入框虽然可用，但窗口比例会失真。

## HTTP/SSE 与构建注意点

### Release

- `ControllerMeta.cpp` 会先把嵌入 EXE 的前端资源释放到实例目录。
- `OverlayServer` 从同一份目录提供 `/` 和 `/assets/*`。
- 主应用 WebView2 则通过 `SetVirtualHostNameToFolderMapping('app.assets', ...)` 加载 Release 前端。

### Debug

- `OverlayServer /` 返回的是说明页，不是 Vite 页面。
- 真正调试 overlay 页面时，通常打开 `http://localhost:5173/#your-overlay`。
- 如需接到真实 C++ SSE，手动设置：

```js
localStorage.setItem('cm_sse_url', 'http://localhost:24560/events')
```

## 变更矩阵

### 只新增一个纯展示 overlay

通常要改：

- `frontend/src/views/<NewOverlay>.vue`
- `frontend/src/utils/overlayContext.ts`
- `frontend/src/composables/useSettings.ts`
- `frontend/src/App.vue`
- `frontend/src/types/desktopOverlay.ts`
- `frontend/src/utils/overlayTemplates.ts`
- `src/OverlayTemplateRegistry.cpp`
- `frontend/src/i18n/locales/en.json`
- `frontend/src/i18n/locales/zh.json`
- 对应最小测试

### 新 overlay 还需要专属数据/设置

在上面基础上，再看情况加：

- `frontend/src/types/ipc.ts`
- `frontend/src/composables/useIPC.ts`
- 触发设置的 Vue 组件
- `src/IpcRouter.cpp`
- `include/OverlayServer.h`
- `src/OverlayServer.cpp`
- `include/SettingsManager.h`
- `src/SettingsManager.cpp`

### 只改 Browser Source 预览，不进桌面浮窗

如果用户明确只要 Browser Source，不需要桌面浮窗入口，可以只做：

- 新视图
- 运行时识别
- `App.vue` 挂载

但只要要进“设置页模板列表”或“桌面浮窗创建”，就必须补齐双端模板注册表。

## 常见坑

- 新 route 以 `#overlay` 开头，结果被旧 overlay 视图抢走。
- 只改前端模板表，忘了改 `OverlayTemplateRegistry.cpp`。
- 忘了把新模板 ID 加进 `DesktopOverlayTemplateId` 联合类型。
- 忘了补中英文 i18n，设置页下拉直接显示 key。
- 新 overlay 背景不是透明，OBS 里看到黑底或卡片底。
- 新增了 SSE 状态，但新客户端连接后没有首帧缓存，导致页面初始状态错误。
- 在 overlay 视图里直接写主应用 IPC 假设，导致 Browser Source 下报错。
- 前端打开外链直接 `window.open()`，破坏 WebView2 约束。

## 推荐验证

最小前端校验：

```powershell
node --experimental-strip-types --test frontend/src/utils/__tests__/overlayTemplates.test.ts frontend/src/utils/__tests__/overlayContext.test.ts
pnpm -C frontend exec vue-tsc --noEmit
git diff --check
```

如果改了前端资源或想验证 Browser Source 页面：

```powershell
pnpm -C frontend run build
```

如果改了 C++ 桌面浮窗、模板注册或 OverlayServer，建议再做一次最小 Debug 编译验证。按仓库规则，除非用户明确要求，不默认跑全量 Release 编译。
