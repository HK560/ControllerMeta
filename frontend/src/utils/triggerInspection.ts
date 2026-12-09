/**
 * triggerInspection.ts
 * 扳机高精度分度检测（0-255 共 256 格）的纯函数工具：分度格命中统计、色彩映射与几何计算。
 * 这里不持有任何状态，也不依赖 Vue；状态由 `composables/useTriggerInspection.ts` 持有。
 */

export const TRIGGER_SLOT_COUNT = 256
export const TRIGGER_MAX_VALUE = 255
export const TRIGGER_SCALE_TICKS = [0, 32, 64, 96, 128, 160, 192, 224] as const

export interface TriggerSlotColorStop {
  at: number
  h: number
  s: number
  l: number
}

/**
 * 0 -> 255 连续渐变色板控制点（对齐项目诊断仪器色相：蓝 -> 青 -> 绿 -> 黄绿 -> 琥珀 -> 橙红）
 */
const COLOR_STOPS: readonly TriggerSlotColorStop[] = [
  { at: 0, h: 218, s: 92, l: 62 },   // #4f8cff Telemetry Blue
  { at: 64, h: 192, s: 90, l: 54 },  // Cyan-Blue
  { at: 96, h: 164, s: 84, l: 52 },  // #34d399 Signal Teal/Green
  { at: 136, h: 96, s: 72, l: 52 },  // Lime Green
  { at: 184, h: 42, s: 92, l: 56 },  // Amber
  { at: 230, h: 24, s: 95, l: 60 },  // #fb923c Jitter Orange
  { at: 255, h: 8, s: 90, l: 60 },   // Warm Coral-Orange
]

/**
 * 将任意输入值钳制并取整到 0..255 的合法扳机分度索引
 */
export function clampTriggerSlotIndex(value: number): number {
  if (!Number.isFinite(value)) return 0
  const rounded = Math.round(value)
  if (rounded <= 0) return 0
  if (rounded >= TRIGGER_MAX_VALUE) return TRIGGER_MAX_VALUE
  return rounded
}

/**
 * 计算当前分度值占满量程 (255) 的百分比 (0..100)
 */
export function getTriggerRangePercentage(value: number): number {
  const clamped = clampTriggerSlotIndex(value)
  return (clamped / TRIGGER_MAX_VALUE) * 100
}

/**
 * 根据分度格编号 (0..255) 插值计算 HSL 分量
 */
export function getTriggerSlotHsl(index: number): { h: number; s: number; l: number } {
  const idx = clampTriggerSlotIndex(index)
  for (let i = 0; i < COLOR_STOPS.length - 1; i++) {
    const start = COLOR_STOPS[i]!
    const end = COLOR_STOPS[i + 1]!
    if (idx >= start.at && idx <= end.at) {
      const span = end.at - start.at
      const t = span <= 0 ? 0 : (idx - start.at) / span
      return {
        h: Math.round((start.h + (end.h - start.h) * t) * 10) / 10,
        s: Math.round((start.s + (end.s - start.s) * t) * 10) / 10,
        l: Math.round((start.l + (end.l - start.l) * t) * 10) / 10,
      }
    }
  }
  const last = COLOR_STOPS[COLOR_STOPS.length - 1]!
  return { h: last.h, s: last.s, l: last.l }
}

/**
 * 获取指定分度格在不同状态下的 CSS 颜色字符串：
 * - active: 当前实时值所在格或已触发亮起的高亮色
 * - hit: 历史已命中（但非当前实时值）的常亮色
 * - idle: 未触发时的暗色底纹（保留色相过渡，同时与亮起状态形成强烈明度/透明度对比）
 */
export function getTriggerSlotColor(
  index: number,
  mode: 'current' | 'hit' | 'idle' = 'current',
  isLightTheme = false,
): string {
  const { h, s, l } = getTriggerSlotHsl(index)
  if (mode === 'current') {
    const lightness = isLightTheme ? Math.max(40, l - 8) : Math.min(72, l + 8)
    return `hsl(${h} ${s}% ${lightness}%)`
  }
  if (mode === 'hit') {
    const lightness = isLightTheme ? Math.max(38, l - 10) : l
    return `hsl(${h} ${Math.max(70, s - 6)}% ${lightness}% / 0.88)`
  }
  // 未触发状态：保留色相渐变趋势，但大幅压低亮度与不透明度，使已触发格一目了然
  if (isLightTheme) {
    return `hsl(${h} ${Math.round(s * 0.48)}% 62% / 0.24)`
  }
  return `hsl(${h} ${Math.round(s * 0.58)}% 34% / 0.28)`
}

/**
 * 向 256 格命中表累加一次采样，返回该采样落入的分度格编号。
 * 热路径：只做钳制 + 一次数组自增，不分配对象。
 */
export function recordTriggerSample(hitCounts: Uint32Array, rawValue: number): number {
  const slot = clampTriggerSlotIndex(rawValue)
  hitCounts[slot] = (hitCounts[slot] ?? 0) + 1
  return slot
}

export interface TriggerHitSummary {
  /** 已命中的独立分度值数量 (0..256) */
  unique: number
  /** 累计采样总次数 */
  total: number
}

/**
 * 汇总命中表：独立命中数与采样总数。
 * 派生值统一由命中表计算，避免额外的计数器与实际记录产生漂移。
 */
export function summarizeTriggerHits(hitCounts: Uint32Array): TriggerHitSummary {
  let unique = 0
  let total = 0
  for (let i = 0; i < TRIGGER_SLOT_COUNT; i++) {
    const hits = hitCounts[i] ?? 0
    if (hits === 0) continue
    unique += 1
    total += hits
  }
  return { unique, total }
}

/**
 * 计算圆环分度格的角度（以正上方 12 点钟方向为 0 度，顺时针旋转）
 */
export function getTriggerSlotAngleDeg(index: number): number {
  const slot = clampTriggerSlotIndex(index)
  return (slot / TRIGGER_SLOT_COUNT) * 360
}

/**
 * 将正上方为 0 度、顺时针递增的角度转换为笛卡尔坐标
 */
export function polarFromTopClockwise(
  cx: number,
  cy: number,
  radius: number,
  angleDeg: number,
): { x: number; y: number } {
  const rad = ((angleDeg - 90) * Math.PI) / 180
  return {
    x: cx + radius * Math.cos(rad),
    y: cy + radius * Math.sin(rad),
  }
}

/**
 * 根据鼠标相对于圆心的偏移 (dx, dy) 计算对应的分度格编号 (0..255)
 */
export function resolveTriggerSlotFromOffset(dx: number, dy: number): number {
  // atan2(dy, dx): 0 rad 为 3 点钟方向，逆时针为负、顺时针为正
  // 转换为 12 点钟方向为 0 度、顺时针 0..360 度
  let deg = (Math.atan2(dy, dx) * 180) / Math.PI + 90
  if (deg < 0) deg += 360
  const slotStep = 360 / TRIGGER_SLOT_COUNT
  // 每个刻度以 slot * slotStep 为中心，偏移半格使拾取区间对称
  const index = Math.floor(((deg + slotStep / 2) % 360) / slotStep)
  return clampTriggerSlotIndex(index)
}

/**
 * 外圈进度条的填充比例 (0..1)。
 * 终点严格落在当前值对应的刻度线上，因此 0 为 0，255 为 255/256。
 */
export function getTriggerArcSweepRatio(currentValue: number): number {
  return clampTriggerSlotIndex(currentValue) / TRIGGER_SLOT_COUNT
}

/**
 * 生成自正上方顺时针的圆弧路径（SVG path 指令），供外圈进度条分段着色使用。
 */
export function describeTriggerArc(
  radius: number,
  startAngleDeg: number,
  endAngleDeg: number,
): string {
  const start = polarFromTopClockwise(0, 0, radius, startAngleDeg)
  const end = polarFromTopClockwise(0, 0, radius, endAngleDeg)
  const largeArc = endAngleDeg - startAngleDeg > 180 ? 1 : 0
  return [
    `M ${start.x.toFixed(2)} ${start.y.toFixed(2)}`,
    `A ${radius} ${radius} 0 ${largeArc} 1 ${end.x.toFixed(2)} ${end.y.toFixed(2)}`,
  ].join(' ')
}

export interface TriggerArcBandSegment {
  /** 分段序号 */
  index: number
  /** 该分段末端的槽位编号，用于取渐变颜色 */
  slot: number
  /** SVG 圆弧路径 */
  path: string
}

/**
 * 构建外圈进度条的分段圆弧。每段颜色由末端槽位决定，拼起来形成沿圆周变化的渐变。
 * 分段之间留出极小重叠，避免抗锯齿产生的缝隙。
 */
export function buildTriggerArcBand(radius: number, segmentCount = 64): TriggerArcBandSegment[] {
  const safeCount = Math.max(1, Math.floor(segmentCount))
  const anglePerSegment = 360 / safeCount
  const slotsPerSegment = TRIGGER_SLOT_COUNT / safeCount
  const overlapDeg = 0.15

  return Array.from({ length: safeCount }, (_, index) => {
    const startAngle = index * anglePerSegment
    const endAngle = startAngle + anglePerSegment + overlapDeg
    return {
      index,
      slot: clampTriggerSlotIndex((index + 1) * slotsPerSegment - 1),
      path: describeTriggerArc(radius, startAngle, endAngle),
    }
  })
}
