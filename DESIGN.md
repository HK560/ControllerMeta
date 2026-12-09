---
name: ControllerMeta
colors:
  background: '#0f1117'
  background-canvas: '#0f111780'
  surface: '#1a1d27'
  surface-hover: '#22263a'
  surface-tooltip: '#22262a'
  outline: '#2a2e3e'
  on-background: '#e4e6ef'
  on-surface: '#e4e6ef'
  on-surface-muted: '#8b8fa3'
  primary: '#4f8cff'
  on-primary: '#ffffff'
  success: '#34d399'
  error: '#f43f5e'
  warning: '#fb923c'
  tertiary: '#a78bfa'
  visualization-stroke: '#2f3446'
  visualization-muted: '#4b4e63'
  axis-x: '#f87171'
  axis-y: '#4ade80'
  axis-z: '#60a5fa'
  light-background: '#f8fafc'
  light-surface: '#ffffff'
  light-surface-hover: '#f1f5f9'
  light-outline: '#e2e8f0'
  light-on-surface: '#1e293b'
  light-on-surface-muted: '#64748b'
  light-primary: '#3b82f6'
  light-success: '#10b981'
  light-error: '#ef4444'
  light-warning: '#f59e0b'
  light-tertiary: '#8b5cf6'
typography:
  page-title:
    fontFamily: Inter
    fontSize: 24px
    fontWeight: '700'
    lineHeight: 32px
    letterSpacing: '0'
  brand-title:
    fontFamily: Inter
    fontSize: 18px
    fontWeight: '900'
    lineHeight: 28px
    letterSpacing: -0.025em
  section-label:
    fontFamily: Inter
    fontSize: 14px
    fontWeight: '700'
    lineHeight: 20px
    letterSpacing: 0.05em
  body:
    fontFamily: Inter
    fontSize: 14px
    fontWeight: '400'
    lineHeight: 20px
    letterSpacing: '0'
  body-strong:
    fontFamily: Inter
    fontSize: 16px
    fontWeight: '600'
    lineHeight: 24px
    letterSpacing: '0'
  micro-label:
    fontFamily: Inter
    fontSize: 10px
    fontWeight: '700'
    lineHeight: 14px
    letterSpacing: 0.05em
  data-value:
    fontFamily: JetBrains Mono
    fontSize: 24px
    fontWeight: '900'
    lineHeight: 28px
    letterSpacing: '0'
  data-detail:
    fontFamily: JetBrains Mono
    fontSize: 12px
    fontWeight: '400'
    lineHeight: 16px
    letterSpacing: '0'
rounded:
  sm: 0.25rem
  md: 0.5rem
  card: 0.75rem
  dialog: 1rem
  overlay: 1.5rem
  full: 9999px
spacing:
  unit: 4px
  xs: 4px
  sm: 8px
  compact: 12px
  md: 16px
  lg: 24px
  xl: 32px
  content-gutter: 16px
  settings-gutter: 24px
---

# Design System: ControllerMeta

> 本文档规范了 ControllerMeta 前端 UI 设计系统，提取自 Vue 3、Tailwind CSS v4、全局主题变量和组件库实际源码。以深色桌面诊断仪器为核心基线，同时完整支持亮色模式、背景图模糊玻璃模式与透明直播 Overlay。

---

## 1. Visual Theme & Atmosphere

ControllerMeta 的核心气质是**精密、克制、偏硬核的桌面诊断工作台**。深蓝黑背景如同低照度实验台，冷灰表面承载高频遥测数据，电光蓝作为主焦点，绿色、红色、橙色与紫色则如同示波器通道一样具有清晰严格的协议与状态语义。界面摒弃多余装饰，让实时数值、运动轨迹与按键响应成为视觉中心。

### 核心设计哲学
- **去面板化（De-panelization）**：避免多层嵌套的带边框卡片堆叠；依靠 4px/8px/16px 留白、字阶大小对比以及色彩明度自然划分层级。
- **高频数据优先**：图表和实时指标（Hz、ms、Jitter、坐标）获得最高视觉权重，使用等宽字体，避免数字变化导致布局抖动。
- **材质玻璃拟态 (Frosted Glass)**：在开启背景图时，卡片采用半透明表面（默认 75%）、背景模糊（14px）与微饱和度增强（1.4x），配合 1px 细微半透明边框，确保可读性。

---

## 2. Color Palette & Roles

所有色彩与 CSS 变量严格对齐 `frontend/src/style.css`。

### 2.1 基础色板 (Surface & Structural)

| 描述性名称 | 深色 (Dark) | 亮色 (Light) | CSS 变量名 | 功能角色 |
| :--- | :--- | :--- | :--- | :--- |
| **Midnight Instrument Canvas** | `#0f1117` | `#f8fafc` | `--cs-bg-primary` | 全局背景、图表底层画布 |
| **Graphite Panel** | `#1a1d27` | `#ffffff` | `--cs-bg-card` | 侧栏、顶栏、主卡片与弹窗表面 |
| **Raised Slate Hover** | `#22263a` | `#f1f5f9` | `--cs-bg-card-hover` | 交互悬停表面、次级按钮与选项高亮 |
| **Precision Divider** | `#2a2e3e` | `#e2e8f0` | `--cs-border` | 1px 分隔线、卡片边框、滑轨轨道 |
| **Tooltip Charcoal** | `#22262a` | `#ffffff` | `--cs-bg-tooltip` | 悬浮提示框与下拉菜单背景 |
| **Visualization Frame** | `#2f3446` | `#cbd5e1` | `--cs-viz-stroke` | 手柄轮廓、坐标轴与图形结构线 |
| **Visualization Muted Ink** | `#4b4e63` | `#94a3b8` | `--cs-viz-text-muted` | 图形中弱刻度、未激活标注 |

深色画布中的网格线使用约 6%–8% 白色透明度（`--cs-grid-color` / `--cs-grid-line`），参考圆为 40% 蓝色透明度（`--cs-circle-color`），确保高频轨迹线清晰突出。

### 2.2 强调色与状态通道 (Accent & Semantic Channels)

| 描述性名称 | 深色 / 亮色 | CSS 变量名 | 语义通道与功能角色 |
| :--- | :--- | :--- | :--- |
| **Telemetry Blue** | `#4f8cff` / `#3b82f6` | `--cs-accent-blue` | 主交互 CTA、活动导航项、D-pad 焦点光环、Direct HID 标识、图表主通道 |
| **Signal Green** | `#34d399` / `#10b981` | `--cs-accent-green` | 连接成功、低延迟正常、XInput 协议通道 |
| **Alert Rose** | `#f43f5e` / `#ef4444` | `--cs-accent-red` | 错误、高延迟风险、断开连接、危险删除、实时采样点高亮 |
| **Jitter Orange** | `#fb923c` / `#f59e0b` | `--cs-accent-orange`| 抖动警告、暂停采集中、GameInput 协议通道 |
| **Sensor Violet** | `#a78bfa` / `#8b5cf6` | `--cs-accent-purple`| 辅助协议、Steam Input 通道、IMU 陀螺仪补充数据 |

### 2.3 三轴传感器色彩通道 (3-Axis Color Coding)
跨所有传感器波形、3D 姿态及 HUD 严格统一：
- **X 轴**：`#f87171`（红/珊瑚粉）
- **Y 轴**：`#4ade80`（翡翠绿）
- **Z 轴**：`#60a5fa`（天蓝）

---

## 3. Typography & Hierarchy

### 3.1 字体家族
- **主功能字体**：`Inter`，加载 400（常规）、600（中粗）、700（粗体）、900（黑体）。中文平滑回退至 `PingFang SC`, `Hiragino Sans GB`, `Microsoft YaHei`, `SimHei`。
- **等宽技术字体**：`JetBrains Mono`（`.cs-mono` 类），后备 `Cascadia Code`, `Consolas`。所有采样率（Hz）、延迟（ms）、坐标（X/Y）、抖动值与时间戳必须使用等宽字体，开启 `tabular-nums`。

### 3.2 字阶排版规范

| 层级 | 规格 | CSS / Tailwind 建议 | 典型应用 |
| :--- | :--- | :--- | :--- |
| **页面大标题** | 24px / 700 / 32px | `text-2xl font-bold` | 设置页、OBS 独立视图标题 |
| **品牌与工具标题** | 18px / 900 / 28px / -0.025em | `text-lg font-black tracking-tight` | 顶部品牌 "CONTROLLER META"、曲线工具名 |
| **卡片分区标题** | 14px / 700 / 20px / 0.05em 大写 | `text-sm font-bold uppercase tracking-wider` | 摇杆区、按键区、统计卡标题 |
| **主正文** | 14px / 400–600 / 20px | `text-sm` | 设置说明、列表项、交互文本 |
| **微型标签** | 10px / 700 / 0.05em 大写 | `text-[10px] font-bold uppercase tracking-wide`| 协议徽章 (HID/XINPUT)、轴标识 |
| **高频数据值** | 20–30px / 900 / 等宽 | `text-2xl font-black font-mono` | 实时回报率、平均延迟、采样总数 |

---

## 4. Component Standards & Code Bindings

### 4.1 卡片容器 (`.cs-card`)
- **基础样式**：圆角 `12px`，内边距 `16px`，背景 `var(--cs-bg-card)`，边框 `1px solid var(--cs-border)`。
- **悬停交互**：边框颜色平滑过渡至 `var(--cs-accent-blue)`（0.2s ease）。
- **玻璃模式（`[data-glass="true"] .cs-card`）**：
  ```css
  background: rgba(var(--cs-card-rgb), var(--cs-glass-opacity)) !important;
  backdrop-filter: blur(var(--cs-glass-blur)) saturate(1.4);
  border-color: rgba(255, 255, 255, 0.12) !important;
  ```

### 4.2 手柄导航焦点环 (`.gp-focused`)
当手柄通过十字键或摇杆切换焦点时，由导航系统自动注入 `.gp-focused` 类：
- 2px 外轮廓：`outline: 2px solid var(--cs-accent-blue)`，`outline-offset: 2px`。
- 呼吸光晕脉冲动画：`gp-focus-pulse 2s ease-in-out infinite`，确保 3 米沙发距离依然清晰可辨。

### 4.3 侧边栏与固定 Tooltip (`.app-nav`)
- 左侧固定 64px 宽，顶部 Logo、中间滚动导航项、底部固定关于/退出。
- 为防止内页滚动容器截断提示信息，侧边栏 Hover Tooltip 必须使用固定定位：
  ```html
  <span class="fixed left-[76px] px-2.5 py-1 text-xs rounded-md bg-[var(--cs-bg-tooltip)] border border-[var(--cs-border)] shadow-lg ...">
  ```

### 4.4 滑块控件 (`.cs-slider`)
- 6px 胶囊圆角轨道，底色为 `var(--cs-border)`。
- 14px 圆形拇指（thumb），高亮主色并带有轻微阴影与 2px 实色边框。支持 `.cs-slider-blue`, `.cs-slider-purple`, `.cs-slider-orange` 色彩变体。

### 4.5 视图过渡动效 (`.view-fade-*`)
主界面视图切换保持纯渐隐淡出效果，禁止带有夸张的位移跳动：
```css
.view-fade-enter-active { transition: opacity 0.15s ease-out; }
.view-fade-leave-active { transition: opacity 0.12s ease-in; }
.view-fade-enter-from, .view-fade-leave-to { opacity: 0; }
```

### 4.6 OBS 直播覆盖层 (`html.overlay-mode`)
- 根层及 body 必须完全透明：`background: transparent !important;`。
- 只绘制手柄轮廓与数据动态图，阴影弱化，依赖半透明深色玻璃底和等宽数字，保障直播画面的融合与穿透力。

### 4.7 全局 Z-Index 层级体系 (Z-Index Scale)
为避免浮层穿透、下拉框被卡片遮挡或弹窗互相竞争，全站严格遵循阶梯分层：
- `z-base (0)`：普通卡片流式布局、底层画布与平铺背景
- `z-card-badge (10)`：卡片内部的图表角标、操作图标与内嵌小标签
- `z-card-overlay (20)`：卡片内部局域悬浮提示与高亮游标遮罩
- `z-header / z-nav (30)`：全局应用顶栏与侧边栏
- `z-dropdown (50)`：设备选择、普通页面 Select 下拉浮层
- `z-tooltip (60)`：全局通用悬浮文字提示 (`CsTooltip`)
- `z-modal (100)`：全局模态弹窗遮罩与对话框面板
- `z-modal-dropdown (110)`：模态对话框内部嵌套的 Select 下拉菜单
- `z-toast (200)`：全局轻量消息通知提示 (`ToastNotification`)
- `z-floating-window (9000+)`：多进程独立浮动调试窗口 (`FloatingPanel`)

### 4.8 通用悬浮提示组件 (`CsTooltip`)
- 除左侧固定导航栏（`.app-nav`）使用固定定位 Tooltip 外，所有页面与组件内的悬浮提示**必须统一使用 `CsTooltip`（`frontend/src/components/CsTooltip.vue`）**。
- 禁止使用浏览器原生 `title` 属性替代交互式 Tooltip，以确保深浅色主题、毛玻璃质感、WebView2 缩放适配与防边缘裁剪行为一致。

---

## 5. Layout & Responsive Principles

| 区域 / 页面 | 尺寸约束 | 布局策略 |
| :--- | :--- | :--- |
| **应用窗口最小尺寸** | 900px 宽度 | 桌面工具优先，不向下兼容手机小屏，优先内页横向滚动 |
| **左侧导航栏** | 固定 64px 宽度 | 垂直图标流，`overflow-y-auto min-h-0 scrollbar-none` |
| **顶部状态栏** | 固定 56px 高度 | 品牌信息、设备选择下拉、多协议状态徽章 |
| **仪表盘 Dashboard** | 最大宽 1600px | 紧凑 12 列网格；摇杆卡片、按键卡片、扳机与延迟卡片并排 |
| **曲线编辑器** | 768px / 1280px 断点 | 主编辑区优先维持稳定正方形坐标系；右侧设图层栏与属性栏 |
| **设置与信息页** | 最大宽 896px | 居中单列面板，24px 呼吸内边距 |
