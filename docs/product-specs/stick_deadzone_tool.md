# Spec: 摇杆内死区测量小工具（Stick Inner Deadzone Tester）

> **状态**：Implemented（已实现并验证）  
> **工具 ID**：`stick-deadzone`  
> **所属框架**：[小工具合集抽屉与独立工具窗口框架](../design-docs/toolbox_architecture.md)  
> **关联文档**：[ARCHITECTURE.md](../../ARCHITECTURE.md)、[DESIGN.md](../../DESIGN.md)、[AGENTS.md](../../AGENTS.md)

---

## 1. Objective（目标与定位）

设计并实现一款集成在 ControllerMeta「其他工具（Tools Drawer）」中的独立桌面小工具 **Stick Inner Deadzone Tester（摇杆内死区测量工具）**，帮助手柄玩家、测试者与维修人员科学测量指定摇杆在自然回中后的真实物理内死区范围与形状。

### 核心用户故事

1. **多方向引导测试**：用户选择左/右摇杆、方向点数（4 / 8 / 12 点）和每方向测试次数后，工具通过 1x 全圆摇杆轨迹图逐步引导用户将摇杆拉至各方向外圈并完全松开，等待弹簧回弹震荡稳定后自动记录静止回中坐标 `(x, y)`。
2. **直观可视化死区图形**：在双视野布局中同时提供 **1x 全圆引导与轨迹图** 以及 **自动放大的中心死区特写图**，清晰绘制真实回中落点散点、凸包多边形轮廓、以理论原点 `(0, 0)` 为圆心的综合死区包络圆 `r_max`、含安全余量的推荐死区圆 `r_rec`、质心偏移点与 X/Y 轴向死区矩形参考框。
3. **精准数据诊断与容错**：用户可悬停任意落点查看该次采样的方向、轮次、`X`、`Y` 与半径 `r`；若某次操作误触或手滑，可随时「撤销上一次采样」重新测量该步；手柄中途断连时自动暂停并保留已测样本。
4. **一键导出分享**：测试完成后支持一键 **复制 JSON 结构化报告** 与 **导出高分辨率 PNG 死区结果图**，方便记录对比或直接对照设置游戏内死区参数。

---

## 2. 功能与算法规格

### 2.1 宿主接入与窗口配置

复用现有 Toolbox 框架，零侵入主窗口与数据采集热路径：

| 项目 | 约定值 |
| :--- | :--- |
| `toolId` | `stick-deadzone` |
| 分类 (`category`) | `diagnostics` |
| 默认尺寸 / 最小尺寸 | `840 × 600` / `700 × 520`（`singleton: true`） |
| 订阅流 (`subscriptions`) | `['device_list', 'gamepad_stream']` |
| 后端改动 | 仅在 `src/tools/ToolRegistry.cpp` 追加一条 `ToolDescriptor` 白名单（`allowedSubscriptions = kToolSubDeviceList \| kToolSubGamepadStream`），**无需新增 `IToolBackend`** |

> **性能红线**：工具窗口未打开时，`ToolWindowManager::HasGamepadStreamSubscribers()` 返回 `false`，`DataPipeline` 零开销跳过；打开时直接复用既有已序列化的 `gamepad_data` JSON 转发，无二次序列化。

### 2.2 坐标系与方向几何

严格沿用 `StickPlot.vue` 与后端归一化约定：
- 逻辑坐标：$x \in [-1, 1]$（向右为正），$y \in [-1, 1]$（向上为正）；Canvas 渲染时 $Y_{\text{canvas}}$ 对逻辑 $y$ 取反。
- 方向序列从 **12 点钟（正上，`90°`）起顺时针均匀分布**：
  $$\theta_i = \left(90 - i \cdot \frac{360}{N} + 360\right) \bmod 360, \quad i \in \{0, 1, \dots, N-1\}$$
- 不同方向点数对应的目标扇区半角容差 $\Delta\theta$（保证相邻扇区互不重叠且手感友好）：
  - **4 点**：`90°, 0°, 270°, 180°`，容差 `±25°`
  - **8 点**：每 `45°` 一点，容差 `±18°`
  - **12 点**：表盘 12 个整点（每 `30°`），容差 `±12°`

### 2.3 可配置参数与默认值

设置持久化至 `localStorage`（键名：`cm_tool_stick_deadzone_settings_v1`），读取时做边界校验与安全降级：

| 参数名 | 字段名 | 取值范围 / 预设 | 默认值 | 说明 |
| :--- | :--- | :--- | :--- | :--- |
| 测试摇杆 | `stick` | `'left'` \| `'right'` | `'left'` | 切换测试左摇杆或右摇杆（测试进行中禁用或提示确认后重置） |
| 方向点数 | `directionCount` | `4` \| `8` \| `12` | `8` | 顺时针分布的引导方向数 |
| 每方向次数 | `repeatsPerDirection` | 整数 `1`–`10` | `3` | 总采样数 $= N \times \text{repeats}$ |
| 测试顺序 | `sequenceMode` | `'round-robin'` \| `'per-direction'` | `'round-robin'` | 按圈轮询（推荐，降低单向机械记忆偏差）或同方向连测 |
| 外圈触发阈值 | `outerThreshold` | `0.80`–`0.98`（预设 `80% / 85% / 90% / 95%`） | `0.90` | 兼容最大物理幅度略小于 `1.0` 的手柄 |
| 回中稳定时长 | `settleDurationMs` | `150`–`1500` ms（预设 `200 / 400 / 600 / 800`） | `400` ms | 跳过松手弹回（Snap-back）过冲与余震 |
| 静止抖动容差 | `stabilityRadius` | `0.002`–`0.100`（预设 `0.006 / 0.012 / 0.025 / 0.050` + 滑块 + 自动适配） | `0.012` | 稳定窗口内相对窗口质心允许的最大抖动半径 |
| 毛刺容忍 | `settleSpikeTolerance` | `0`–`0.25`（预设 `0% / 5% / 10% / 20%`） | `0.05` (`5%`) | 稳定窗口内允许的瞬时越界采样比例（P95 抗单帧跳变） |
| 超时自动过检 | `settleTimeoutMs` | `0`（关闭）或 `1000`–`5000` ms（预设 `关闭 / 1.5s / 2.5s / 4s`） | `0` | 在中心区超过此时长仍未收敛时取最近中心窗口均值自动落盘 |
| 推荐安全余量 | `safetyMargin` | `0.00`–`0.05`（预设 `0% / 1% / 2% / 3%`） | `0.01` (`+1%`) | 叠加在 `r_max` 之上生成游戏推荐死区 |
| 显示轴向参考框 | `showAxialBox` | `boolean` | `true` | 特写图是否叠加 X/Y 矩形死区框 |
| 保留轨迹点 | `showTrail` | `boolean` | `true` | 1x 引导图是否保留淡色拉动/回弹轨迹 |

### 2.4 全自动引导采样状态机（`engine.ts`）

核心状态机为纯 TypeScript 无副作用模块，接收时间戳化的摇杆样本流（含批次内全部点）与周期 `tick(nowMs)`：

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> pull_out: start()
    pull_out --> hold_outer: r >= outerThreshold 且在目标扇区内
    hold_outer --> pull_out: 保持 < 120ms 即退出外圈/扇区
    hold_outer --> wait_release: 稳定保持 >= 120ms (防扫过误触发)
    wait_release --> settling: r < releaseThreshold (0.50)
    settling --> wait_release: 再次拉出 (r >= 0.50)
    settling --> settling: 窗口质心偏差超限或尾部漂移 (头部滑动收缩)
    settling --> pull_out: 稳定满 settleDurationMs / 超时自动过检 / 手动 forceSettle -> 记录样本并进入下一步
    settling --> completed: 最后一步记录完成
    pull_out --> paused_disconnected: 手柄断连
    hold_outer --> paused_disconnected: 手柄断连
    wait_release --> paused_disconnected: 手柄断连
    settling --> paused_disconnected: 手柄断连
    paused_disconnected --> pull_out: 重连后 resume()
    completed --> pull_out: undoLast()
```

关键工程细节：
1. **静默零噪声手柄防卡死**：部分手柄或协议在摇杆彻底静止后不再发送变化报文（`leftStick`/`rightStick` 批次为空）。前端在 `requestAnimationFrame` 中调用 `session.tick(nowMs)`，使用最近一帧已知坐标继续推进 `settling` 计时，确保零噪声手柄在满 `settleDurationMs` 后准确落盘，绝不卡死。
2. **基于质心的滑动稳定窗口与毛刺容忍**：`settling` 阶段以定长环形缓冲维护候选窗口质心，避免单点锚点在噪声两侧“乒乓重置”，并结合 `settleSpikeTolerance` 与尾部均值偏移守卫过滤高回报率单帧 ADC 毛刺；若开启 `settleTimeoutMs` 或点击手动「立即记录（`forceSettle()`）」，则取最近中心区窗口均值安全落盘。
3. **回中坐标取值（三因子加权平均）**：进入 `settling` 并连续稳定满 `settleDurationMs`（或经 `settleTimeoutMs` 超时自动过检 / 手动 `forceSettle()`）后，由 `computeWeightedSettledPoint()` 对稳定窗口样本计算 **停留时长 (`wDt`) × 稳态时序 (`wRecency` 0.5→1.0) × 基于时间加权初值的 2 轮 IRLS 鲁棒离群降权 (`wRobust`)** 三因子加权平均坐标 $(\bar{x}_w, \bar{y}_w)$，兼顾静止停报权重与单帧尖峰抑制。
3. **撤销重测（`undoLast()`）**：在任意测试中状态或 `completed` 状态下均可调用，弹出最近一条记录并将步进指针回退一步至 `pull_out`，清空当步残留轨迹，允许立即重测。
4. **防抖与迟滞**：`hold_outer` 退出判定带 `0.05` 半径迟滞与 `3°` 角度迟滞，防止手在阈值边界微抖导致状态频繁闪烁。
5. **非 WebView2 开发预览兜底**：在浏览器 `pnpm run dev` 预览模式（无真实连接设备时），允许在 1x 画布上用鼠标拖拽模拟拉动摇杆并在松开鼠标后自动弹回（附带微小随机回中偏移），方便无硬件时完整验证 UI 与导出流程。

### 2.5 死区图形与统计指标计算（`math.ts`）

给定已记录的静止回中落点集合 $P = \{(x_i, y_i)\}_{i=1}^{M}$：

1. **单点原点半径**：$r_i = \sqrt{x_i^2 + y_i^2}$
2. **综合圆形死区 $r_{\max}$**（核心指标）：
   $$r_{\max} = \max_{1 \le i \le M} r_i$$
   表示以理论原点 `(0, 0)` 为圆心、能完全包络全部实测回中落点的最小圆半径，直接对应游戏中的 Circular Inner Deadzone 设置。
3. **推荐游戏内死区 $r_{\text{rec}}$**：
   $$r_{\text{rec}} = \min\left(1.0,\; r_{\max} + \text{safetyMargin}\right)$$
4. **分布与离散度指标**：
   - `rAvg`：全部落点半径均值
   - `rP95`：排序后 95 分位半径（线性插值）
   - **质心偏移（Center Bias）**：$\bar{x} = \frac{1}{M}\sum x_i,\; \bar{y} = \frac{1}{M}\sum y_i,\; r_{\text{bias}} = \sqrt{\bar{x}^2 + \bar{y}^2}$，用于区分“零点整体偏心”与“机械回中离散度”
   - **离散半径（Spread Radius）**：$\max_i \sqrt{(x_i - \bar{x})^2 + (y_i - \bar{y})^2}$
5. **轴向死区参考（Axial Deadzone）**：
   - `axialX` = $\max_i |x_i|$，`axialY` = $\max_i |y_i|$（供使用方形/十字死区的游戏参考）
6. **真实死区轮廓多边形（Convex Hull）**：
   - 采用 **Andrew 单调链算法**（$O(M \log M)$）计算全部回中落点的逆时针凸包顶点数组。
   - 边界处理：$M=0$ 返回空数组；$M=1$ 返回单点；$M=2$ 返回线段两点；重复点与共线点安全去重，保证无 `NaN`。
7. **分方向汇总（Per-Direction Stats）**：
   - 按方向聚合已完成次数、该方向最大 `r`、平均 `r`、平均回中坐标 `(meanX, meanY)`。

### 2.6 界面布局与可视化规范

严格遵循 [DESIGN.md](../../DESIGN.md) 深色桌面工作台、去面板化与主题自适应规范（全量使用 `--cs-*` CSS 变量，所有悬浮提示使用 `CsTooltip`）：

- **顶部栏（`h-13`）**：
  - 设备连接状态指示点 + 标题 + 当前设备名称徽章
  - 左/右摇杆分段切换按钮（`LS` / `RS`）
  - 操作按钮：`开始测试 / 暂停`、`撤销上一步`、`重置`
  - 导出按钮（有采样点后可用）：`复制 JSON`、`导出 PNG`
- **主工作区（左右两栏，零整页滚动拥挤）**：
  - **左侧视觉区**：上下或并排的双画布工作台（宽度充足时上方/左侧为 **1x 引导与轨迹画布**，右侧为 **中心死区特写画布**；实时联动）：
    1. **引导与轨迹画布（`GuidedStickCanvas.vue`）**：
       - 绘制 1x 单位圆、十字准星、目标方向扇区与外圈触发弧线。
       - 状态反馈：`pull_out` 蓝/主题色高亮目标外圈；`hold_outer` 变亮并显示短进度弧；`wait_release` 中心呼吸光环提示松手；`settling` 中心稳定收敛进度环。
       - 使用固定容量环形缓冲区绘制淡色轨迹点（热路径零数组分配）。
       - 画布上方/底部展示当前步骤引导条（如 `第 3 / 24 步 · 向上右方向拉至外圈` → `请完全松开摇杆，等待回中稳定...`）。
    2. **死区特写画布（`DeadzoneZoomCanvas.vue`）**：
       - 自动视野缩放：`viewRadius = clamp(max(0.05, rRec * 1.35), 0.05, 1.0)`，并提供快捷倍率切换（`Auto` / `5x` / `10x` / `20x`）与滚轮缩放。
       - 由底到顶分层绘制：细密极坐标/直角网格 + 原点十字 → 轴向死区虚线矩形（可选）→ 推荐死区圆 `r_rec`（虚线）→ 综合死区圆 `r_max`（实线 + 淡填充）→ 落点凸包多边形（半透明填充 + 描边）→ 质心十字标记 → 全部历史回中落点（按方向着色）→ 实时摇杆光标。
       - **悬停拾取（Hit-Testing）**：鼠标悬停任意落点（命中半径 `8px`）时高亮该点，显示结构化浮层展示方向、轮次、`X`、`Y`、`r`（小数与百分比）。
  - **右侧信息与控制栏**：
    - **核心指标卡（JetBrains Mono，`tabular-nums`）**：突出显示综合死区 `r_max` 与推荐死区 `r_rec`（小数 + 百分比），次级展示 `Avg r`、`P95 r`、`质心偏移 (ΔX, ΔY)`、`轴向死区 (X / Y)`。
    - **测试设置区**：复用 `CsSelect` / `SquishSwitch` / 紧凑数字或分段按钮；支持在测试运行或完成后一键折叠，把空间留给分方向数据表。
    - **分方向明细表**：紧凑表格展示各方向进度（`k/N`）、`Max r`、`Avg r`，鼠标悬停某一行时同步在特写画布高亮该方向的全部落点。

### 2.7 导出格式规范（`exportReport.ts`）

- **JSON 导出（剪贴板复制）**：
  ```json
  {
    "schemaVersion": 1,
    "tool": "stick-deadzone",
    "generatedAt": "2026-12-03T12:00:00.000Z",
    "device": { "id": "...", "name": "...", "dataSource": "auto" },
    "settings": { "...": "..." },
    "summary": {
      "sampleCount": 24,
      "rMax": 0.0582,
      "rRecommended": 0.0682,
      "rAvg": 0.0391,
      "rP95": 0.0554,
      "centroid": { "x": 0.0112, "y": -0.0084, "offset": 0.0140, "spreadRadius": 0.0465 },
      "axial": { "x": 0.0510, "y": 0.0422 }
    },
    "convexHull": [{ "x": 0.051, "y": 0.012 }],
    "directions": [{ "index": 0, "angleDeg": 90, "count": 3, "rMax": 0.048, "rAvg": 0.041 }],
    "samples": [{ "id": 1, "directionIndex": 0, "roundIndex": 0, "x": 0.012, "y": 0.046, "r": 0.0475, "timestampMs": 1234 }]
  }
  ```
- **PNG 导出**：在离屏高 DPI Canvas（`1200 × 760`）上合成：标题与设备信息头 + 居中高清晰度死区特写图（含坐标标尺与图例）+ 右侧核心指标汇总栏，生成 `image/png` Blob 并触发浏览器下载 `stick-deadzone-<left|right>-<YYYYMMDD-HHmmss>.png`。

---

## 3. Tech Stack（技术栈）

- **前端**：Vue `3.5.45`、TypeScript `5.9.3`、Tailwind CSS `4.3.4`、`vue-i18n` `11.4.18`、`lucide-vue-next` `0.575.0`、HTML5 Canvas 2D
- **前端测试**：Node.js `>=22.12.0` 原生测试运行器（`node --experimental-strip-types --test`）
- **后端**：C++20 / Win32（仅在 `src/tools/ToolRegistry.cpp` 追加描述符注册）

---

## 4. Commands（构建与验证命令）

```powershell
# 前端开发热重载（可在浏览器以 ?tool-window=1&tool-id=stick-deadzone&window-id=preview 调试）
pnpm -C frontend run dev

# 前端类型检查
pnpm -C frontend run typecheck

# 前端全部单元测试
pnpm -C frontend run test

# 单独运行本工具单元测试
node --experimental-strip-types --test frontend/src/utils/__tests__/stickDeadzone.test.ts

# 前端单文件构建（Release 嵌入 EXE 产物）
pnpm -C frontend run build

# 后端快速编译与单测验证（Debug 模式，无需前端 dist）
pwsh -NoProfile -File scripts\verify.ps1 -Scope Backend -Configuration Debug

# 全栈一键验证（前端测试/构建 + 后端测试/Release 构建）
pwsh -NoProfile -File scripts\verify.ps1
```

---

## 5. Project Structure（目录与文件规划）

```text
frontend/src/tools/items/stick-deadzone/
  manifest.ts                         # ToolManifest 声明（id / icon / window / subscriptions）
  StickDeadzoneIcon.vue               # 纯 currentColor 矢量 SVG 图标（适配深浅色与玻璃拟态）
  types.ts                            # 配置、状态机、样本、汇总与导出 JSON 类型定义
  math.ts                             # 方向角生成、角差、凸包、r_max/r_rec/P95/质心/轴向死区纯算法
  engine.ts                           # 全自动引导采样状态机（拉出 -> 保持 -> 释放 -> 稳定记录 / 撤销 / 断连暂停）
  exportReport.ts                     # JSON 报告构建与离屏 PNG 结果图渲染导出
  components/
    StickDeadzoneCanvas.vue           # 单一自适应画布（1x 引导轨迹 <-> 中心死区特写平滑切换与悬停拾取）
  StickDeadzoneTool.vue               # 工具主组件（数据接入、状态编排、设置区、指标卡、方向明细）

frontend/src/tools/registry.ts        # 注册 stickDeadzoneManifest
frontend/src/i18n/locales/zh.json     # 中文文案（tools.items.stick_deadzone.*）
frontend/src/i18n/locales/en.json     # 英文文案（tools.items.stick_deadzone.*）
frontend/src/i18n/locales/ja.json     # 日文文案（tools.items.stick_deadzone.*）
frontend/src/utils/__tests__/stickDeadzone.test.ts  # 纯算法、状态机与框架契约单元测试

src/tools/ToolRegistry.cpp            # 追加 stick-deadzone ToolDescriptor 白名单注册
```

---

## 6. Code Style（代码风格规范）

- 标识符、类型名、事件名与 UI 原生默认文本统一使用 **英文**；面向开发者的代码注释使用 **中文**。
- 所有用户可见文本必须经 `vue-i18n` 在 `zh` / `en` / `ja` 同步维护；工具内全部悬浮提示必须使用 `CsTooltip`，禁止使用原生 `title` 属性。
- 纯算法与状态机严禁依赖 Vue 或 DOM，便于在 Node 原生测试运行器中直接以 `.ts` 导入测试。

示例风格（与 `frontend/src/tools/` 保持一致）：

```ts
/**
 * 计算以理论原点 (0, 0) 为圆心的综合圆形死区与分布统计
 */
export function computeDeadzoneSummary(
  samples: readonly DeadzoneSample[],
  safetyMargin: number,
): DeadzoneSummary {
  if (samples.length === 0) {
    return createEmptySummary()
  }

  let rMax = 0
  let rSum = 0
  let sumX = 0
  let sumY = 0
  let axialX = 0
  let axialY = 0

  for (const s of samples) {
    if (s.r > rMax) rMax = s.r
    rSum += s.r
    sumX += s.x
    sumY += s.y
    const ax = Math.abs(s.x)
    const ay = Math.abs(s.y)
    if (ax > axialX) axialX = ax
    if (ay > axialY) axialY = ay
  }

  const rRecommended = Math.min(1, rMax + Math.max(0, safetyMargin))
  // ...
}
```

---

## 7. Testing Strategy（测试策略）

1. **纯数学与几何单测（`math.ts`）**：
   - 4 / 8 / 12 方向角度序列与顺时针顺序正确性；跨越 `0°/360°` 边界的角差计算。
   - 凸包算法覆盖 `0 / 1 / 2 / 3+` 点、全共线点、全重合点、典型偏心分布。
   - `rMax`、`rRecommended`（含 `1.0` 上限钳制）、`rAvg`、`rP95`、质心偏移、离散半径与 `axialX / axialY` 数值精度校验。
2. **状态机单测（`engine.ts`）**：
   - 完整闭环：`pull_out` → `hold_outer`（满 `120ms`）→ `wait_release` → `settling`（满 `settleDurationMs`）→ 记录样本 → 步进至完成。
   - 抗误触发：未达 `outerThreshold`、错误方向扇区、停留不足 `120ms` 退出、弹回震荡超 `stabilityRadius` 时正确重置稳定计时。
   - 静默零噪声手柄：无新采样到达时通过 `tick(nowMs)` 按时完成稳定记录。
   - 交互控制：`undoLast()`（运行中 & 完成后）、断连暂停与重连恢复、`round-robin` vs `per-direction` 序列顺序。
3. **契约测试（Contract Tests）**：
   - `TOOL_REGISTRY` 与 `src/tools/ToolRegistry.cpp` 中 `stick-deadzone` ID 与订阅权限（`kToolSubGamepadStream`）一致。
   - `zh.json` / `en.json` / `ja.json` 键集合完全对齐。
   - `StickDeadzoneIcon.vue` 遵循 `currentColor` 矢量规范（无硬编码颜色）。
   - `StickDeadzoneTool.vue` 及子组件不使用原生 `title=` 替代 `CsTooltip`。
4. **运行时与构建验证**：
   - `pnpm -C frontend run verify` 全绿；后端 Debug 编译通过；在浏览器预览模式验证完整多方向交互、悬停提示、JSON 复制与 PNG 导出。

---

## 8. Boundaries（工程边界）

- **Always（必须遵守）**：
  - 遵循 `toolbox_architecture.md` 的零侵入扩展规范，不修改 `App.vue`、`ToolsDrawerView.vue`、`ToolWindow.cpp`、`ToolWindowManager.cpp`、`IpcRouter.cpp`、`DataPipeline.cpp`。
  - 所有 Canvas 热路径渲染使用预分配环形缓冲或纯值循环，避免高频 GC 抖动。
  - 所有提交前运行前端测试、类型检查与构建验证。
- **Ask First（改动前先确认）**：
  - 新增任何第三方 npm 依赖或 C++ 后端 `IToolBackend`。
  - 在主界面非抽屉区域（如 Dashboard / StickPlot）添加额外入口按钮。
  - 修改现有 `ToolHostShell.vue` 或 `DataPipeline.cpp` 的分发逻辑。
- **Never（严禁触碰）**：
  - 严禁在 `WM_INPUT` / Direct HID 采集热路径添加任何逻辑或阻塞调用。
  - 严禁向手柄写入硬件校准数据（本工具保持纯只读诊断）。
  - 严禁修改 `include/rapidjson/` 等 vendored 只读依赖，严禁未经要求自动 `git commit` / `git push`。

---

## 9. Success Criteria（验收标准）

1. 在「其他工具」抽屉可见「摇杆内死区测试」图标（深浅色与玻璃态下 `currentColor` 样式统一），点击后打开独立工具窗口（单实例复用、原生标题栏跟随深浅色主题），并成功接收 `gamepad_stream` 实时摇杆坐标。
2. 支持切换左/右摇杆、选择 4 / 8 / 12 点方向、设置每方向 1–10 次测试，以及外圈阈值、稳定时长、测试顺序、安全余量等设置项且重启窗口后持久化保留。
3. 全自动状态机能够准确完成「引导拉向外圈 → 防扫过确认 → 提示自然松开 → 跳过弹回震荡并稳定记录坐标」流程；零噪声静止手柄不卡死；支持随时撤销上一次采样与断连暂停恢复。
4. 双视野可视化完整呈现：1x 引导与轨迹画布 + 自动放大的中心死区特写画布（含 `r_max` 圆、`r_rec` 圆、落点凸包多边形、质心标记、可选轴向框），鼠标悬停落点可查看单点详细坐标与半径。
5. 支持一键复制结构化 JSON 报告与导出包含图形和核心指标的高清 PNG 图片。
6. `pnpm -C frontend run verify`（全部单测 + `vue-tsc` + `vite build`）与后端编译验证全部通过，无回归。

---

## 10. Resolved Decisions（已确认细节）

1. **窗口默认尺寸**：确认为 `1020 × 700`（最小 `820 × 600`）。
2. **提示音**：仅使用视觉动画反馈，不添加任何提示音。
3. **迭代边界**：首版聚焦单次选定摇杆的完整测量与导出；左右摇杆对比与历史快照留作后续增量。
