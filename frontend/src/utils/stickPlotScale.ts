export const STICK_MIN_ZOOM = 0.01
export const STICK_MAX_ZOOM = 500
export const STICK_PADDING_PX = 8
export const TICK_FADE_IN_START_ZOOM = 1.02
export const TICK_FADE_IN_END_ZOOM = 1.18
export const NICE_MANTISSAS = [1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 8] as const

const MAX_GRID_LINES_PER_AXIS = 256
const IN_CORE_EPSILON_PX = 1e-5

export interface StickAxisZones {
  padX: number
  padTop: number
  padBottom: number
  coreSpanPx: number
  featherX: number
  featherTop: number
  featherBottom: number
}

export interface StickGridLine {
  value: number
  pos: number
  isMajor: boolean
  isZero: boolean
}

export interface StickAxisTick {
  value: number
  label: string
  pos: number
  alpha: number
  isZero: boolean
  inCore: boolean
}

export interface StickScaleLayout {
  visibleAlpha: number
  step: number
  minorStep: number
  decimals: number
  zones: StickAxisZones
  xGridLines: StickGridLine[]
  yGridLines: StickGridLine[]
  xTicks: StickAxisTick[]
  yTicks: StickAxisTick[]
}

export interface StickViewportState {
  zoom: number
  offsetX: number
  offsetY: number
  targetZoom: number
  targetOffsetX: number
  targetOffsetY: number
  animating: boolean
  anchorActive: boolean
  anchorPxX: number
  anchorPxY: number
  anchorWorldX: number
  anchorWorldY: number
}

function clamp(val: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, val))
}

function computeBaseRadius(canvasSize: number): number {
  return Math.max(1, canvasSize / 2 - STICK_PADDING_PX)
}

/**
 * 计算缩放刻度层的渐显透明度：1.0x 默认视图下完全隐藏，放大越过 1.02x 后平滑淡入
 */
export function computeTickVisibilityAlpha(zoom: number): number {
  if (!Number.isFinite(zoom) || zoom <= TICK_FADE_IN_START_ZOOM) return 0
  if (zoom >= TICK_FADE_IN_END_ZOOM) return 1
  const t = (zoom - TICK_FADE_IN_START_ZOOM) / (TICK_FADE_IN_END_ZOOM - TICK_FADE_IN_START_ZOOM)
  return t * t * (3 - 2 * t)
}

/**
 * 计算对称的核心刻度区域与边缘羽化带，保证 X/Y 跨度一致且左下角标签互不遮挡
 */
export function computeAxisZones(canvasSize: number): StickAxisZones {
  const safeSize = Math.max(1, canvasSize)
  const pad = Math.min(30, Math.max(18, Math.round(safeSize * 0.125)))
  return {
    padX: pad,
    padTop: pad,
    padBottom: pad,
    coreSpanPx: Math.max(1, safeSize - pad * 2),
    featherX: Math.min(10, Math.max(6, Math.floor(pad * 0.35))),
    featherTop: Math.min(10, Math.max(5, Math.floor(pad * 0.35))),
    featherBottom: Math.min(6, Math.max(3, Math.floor(pad * 0.2)))
  }
}

/**
 * 在核心可视跨度内选择最接近且不超过 span/3 的整洁步长，使 coreSpanLogical / step ∈ [3, 4)
 */
export function selectNiceTickStep(coreSpanLogical: number): number {
  if (!Number.isFinite(coreSpanLogical) || coreSpanLogical <= 0) {
    return 0.5
  }
  const maxStep = coreSpanLogical / 3.0
  const exp = Math.floor(Math.log10(maxStep))
  const threshold = maxStep * (1 + 1e-9)

  let bestStep = 0
  for (let e = exp - 1; e <= exp + 1; e++) {
    const pow10 = Math.pow(10, e)
    for (let i = 0; i < NICE_MANTISSAS.length; i++) {
      const candidate = NICE_MANTISSAS[i] * pow10
      if (candidate <= threshold && candidate > bestStep) {
        bestStep = candidate
      }
    }
  }
  return bestStep > 0 ? bestStep : maxStep
}

/**
 * 计算与步长匹配的小数位数，消除二进制浮点尾数误差
 */
export function getStepDecimals(step: number): number {
  if (!Number.isFinite(step) || step <= 0) return 2
  for (let d = 0; d <= 6; d++) {
    const scaled = step * Math.pow(10, d)
    if (Math.abs(scaled - Math.round(scaled)) < 1e-6) {
      return d
    }
  }
  return 6
}

/**
 * 格式化刻度数字：零值统一显示 "0"，其余值按步长精度对齐并剔除多余尾零
 */
export function formatTickValue(value: number, step: number): string {
  if (!Number.isFinite(value) || !Number.isFinite(step) || step <= 0) return '0'
  if (Math.abs(value) < step * 1e-6) return '0'

  const rounded = Math.round(value / step) * step
  if (Math.abs(rounded) < step * 1e-6) return '0'

  const decimals = getStepDecimals(step)
  const fixed = rounded.toFixed(decimals)
  const trimmed = fixed.includes('.') ? fixed.replace(/\.?0+$/, '') : fixed
  return trimmed === '-0' ? '0' : trimmed
}

function buildGridLinesForAxis(
  size: number,
  halfPos: number,
  scale: number,
  minorStep: number,
  isYAxis: boolean
): StickGridLine[] {
  // 坐标反算：X 为 (pos - halfX) / scale，Y 因逻辑向上为正故取 (halfY - pos) / scale
  const vStart = isYAxis ? (halfPos - size) / scale : (0 - halfPos) / scale
  const vEnd = isYAxis ? (halfPos - 0) / scale : (size - halfPos) / scale
  const minVal = Math.min(vStart, vEnd)
  const maxVal = Math.max(vStart, vEnd)

  const idxStart = Math.floor(minVal / minorStep) - 1
  const idxEnd = Math.ceil(maxVal / minorStep) + 1
  if (idxEnd - idxStart > MAX_GRID_LINES_PER_AXIS) return []

  const lines: StickGridLine[] = []
  for (let idx = idxStart; idx <= idxEnd; idx++) {
    const value = idx * minorStep
    const pos = isYAxis ? halfPos - value * scale : halfPos + value * scale
    if (pos < -1 || pos > size + 1) continue
    lines.push({
      value,
      pos,
      isMajor: idx % 2 === 0,
      isZero: idx === 0
    })
  }
  return lines
}

function buildMajorTicksForAxis(
  coreMin: number,
  coreMax: number,
  featherStart: number,
  featherEnd: number,
  halfPos: number,
  scale: number,
  step: number,
  visibleAlpha: number,
  isYAxis: boolean
): StickAxisTick[] {
  const outerMin = coreMin - featherStart
  const outerMax = coreMax + featherEnd
  const vA = isYAxis ? (halfPos - outerMax) / scale : (outerMin - halfPos) / scale
  const vB = isYAxis ? (halfPos - outerMin) / scale : (outerMax - halfPos) / scale
  const minVal = Math.min(vA, vB)
  const maxVal = Math.max(vA, vB)

  const idxStart = Math.floor(minVal / step) - 1
  const idxEnd = Math.ceil(maxVal / step) + 1
  if (idxEnd - idxStart > MAX_GRID_LINES_PER_AXIS) return []

  const ticks: StickAxisTick[] = []
  for (let idx = idxStart; idx <= idxEnd; idx++) {
    const value = idx * step
    const pos = isYAxis ? halfPos - value * scale : halfPos + value * scale
    if (pos < outerMin - IN_CORE_EPSILON_PX || pos > outerMax + IN_CORE_EPSILON_PX) continue

    let edgeAlpha = 1
    if (pos < coreMin) {
      edgeAlpha = featherStart > 0 ? clamp((pos - outerMin) / featherStart, 0, 1) : 0
    } else if (pos > coreMax) {
      edgeAlpha = featherEnd > 0 ? clamp((outerMax - pos) / featherEnd, 0, 1) : 0
    }

    const alpha = edgeAlpha * visibleAlpha
    if (alpha <= 0) continue

    const inCore = pos >= coreMin - IN_CORE_EPSILON_PX && pos <= coreMax + IN_CORE_EPSILON_PX
    ticks.push({
      value,
      label: formatTickValue(value, step),
      pos,
      alpha,
      isZero: idx === 0,
      inCore
    })
  }
  return ticks
}

/**
 * 计算摇杆视图在当前缩放与偏移下的自适应网格线和 X/Y 动态刻度布局
 */
export function computeStickAxisTicks(params: {
  canvasSize: number
  zoom: number
  offsetX: number
  offsetY: number
}): StickScaleLayout {
  const { canvasSize, zoom, offsetX, offsetY } = params
  const zones = computeAxisZones(canvasSize)
  const visibleAlpha = computeTickVisibilityAlpha(zoom)

  const baseRadius = computeBaseRadius(canvasSize)
  const safeZoom = Math.max(STICK_MIN_ZOOM, Number.isFinite(zoom) ? zoom : 1)
  const scale = baseRadius * safeZoom
  const coreSpanLogical = zones.coreSpanPx / scale
  const step = selectNiceTickStep(coreSpanLogical)
  const minorStep = step / 2
  const decimals = getStepDecimals(step)

  if (canvasSize <= 0 || visibleAlpha <= 0) {
    return {
      visibleAlpha: 0,
      step,
      minorStep,
      decimals,
      zones,
      xGridLines: [],
      yGridLines: [],
      xTicks: [],
      yTicks: []
    }
  }

  const halfX = canvasSize / 2 + offsetX
  const halfY = canvasSize / 2 + offsetY

  const xGridLines = buildGridLinesForAxis(canvasSize, halfX, scale, minorStep, false)
  const yGridLines = buildGridLinesForAxis(canvasSize, halfY, scale, minorStep, true)

  const xTicks = buildMajorTicksForAxis(
    zones.padX,
    canvasSize - zones.padX,
    zones.featherX,
    zones.featherX,
    halfX,
    scale,
    step,
    visibleAlpha,
    false
  )
  const yTicks = buildMajorTicksForAxis(
    zones.padTop,
    canvasSize - zones.padBottom,
    zones.featherTop,
    zones.featherBottom,
    halfY,
    scale,
    step,
    visibleAlpha,
    true
  )

  return {
    visibleAlpha,
    step,
    minorStep,
    decimals,
    zones,
    xGridLines,
    yGridLines,
    xTicks,
    yTicks
  }
}

export function createStickViewportState(): StickViewportState {
  return {
    zoom: 1.0,
    offsetX: 0,
    offsetY: 0,
    targetZoom: 1.0,
    targetOffsetX: 0,
    targetOffsetY: 0,
    animating: false,
    anchorActive: false,
    anchorPxX: 0,
    anchorPxY: 0,
    anchorWorldX: 0,
    anchorWorldY: 0
  }
}

/**
 * 以光标位置为锚点触发滚轮缩放（支持平滑动画与降回 1.0x 吸附）
 */
export function applyWheelZoom(
  state: StickViewportState,
  params: {
    deltaY: number
    cursorX: number
    cursorY: number
    canvasSize: number
    immediate?: boolean
  }
): void {
  const { deltaY, cursorX, cursorY, canvasSize, immediate = false } = params
  const safeSize = Math.max(2, canvasSize)
  const half = safeSize / 2
  const baseRadius = computeBaseRadius(safeSize)

  const clampedDelta = clamp(deltaY, -180, 180)
  const factor = Math.pow(1.16, -clampedDelta / 100)

  const currentScale = baseRadius * state.zoom
  const wx = (cursorX - (half + state.offsetX)) / currentScale
  const wy = ((half + state.offsetY) - cursorY) / currentScale

  let nextTargetZoom = clamp(state.targetZoom * factor, STICK_MIN_ZOOM, STICK_MAX_ZOOM)
  // 缩小经过 1.0x 附近时轻微吸附，方便用户回到标准基准视图
  if (state.targetZoom > 1.02 && nextTargetZoom < 1.02 && nextTargetZoom > 0.9) {
    nextTargetZoom = 1.0
  }

  const nextTargetScale = baseRadius * nextTargetZoom
  let targetOffsetX = cursorX - half - wx * nextTargetScale
  let targetOffsetY = cursorY - half + wy * nextTargetScale

  let anchorActive = true
  if (nextTargetZoom === 1.0 && Math.hypot(targetOffsetX, targetOffsetY) < 24) {
    targetOffsetX = 0
    targetOffsetY = 0
    anchorActive = false
  }

  state.targetZoom = nextTargetZoom
  state.targetOffsetX = targetOffsetX
  state.targetOffsetY = targetOffsetY

  if (immediate) {
    state.zoom = nextTargetZoom
    state.offsetX = targetOffsetX
    state.offsetY = targetOffsetY
    state.animating = false
    state.anchorActive = false
  } else {
    state.animating = true
    state.anchorActive = anchorActive
    state.anchorPxX = cursorX
    state.anchorPxY = cursorY
    state.anchorWorldX = wx
    state.anchorWorldY = wy
  }
}

/**
 * 1:1 响应指针拖拽平移，同时冻结正在进行的缩放动画
 */
export function applyPanDelta(state: StickViewportState, dx: number, dy: number): void {
  state.offsetX += dx
  state.offsetY += dy
  state.targetOffsetX = state.offsetX
  state.targetOffsetY = state.offsetY
  state.targetZoom = state.zoom
  state.anchorActive = false
  state.animating = false
}

/**
 * 在 1.0x 默认视图与 10.0x 放大居中视图之间切换或重置
 */
export function applyResetOrToggleZoom(
  state: StickViewportState,
  params: { immediate?: boolean } = {}
): void {
  const { immediate = false } = params
  const isAtDefault =
    Math.abs(state.targetZoom - 1.0) < 0.01 &&
    Math.abs(state.targetOffsetX) < 1 &&
    Math.abs(state.targetOffsetY) < 1

  state.targetZoom = isAtDefault ? 10.0 : 1.0
  state.targetOffsetX = 0
  state.targetOffsetY = 0
  state.anchorActive = false

  if (immediate) {
    state.zoom = state.targetZoom
    state.offsetX = 0
    state.offsetY = 0
    state.animating = false
  } else {
    state.animating = true
  }
}

/**
 * 帧率无关的对数空间指数缓动步进，返回本帧是否有视图变化
 */
export function stepViewportAnimation(
  state: StickViewportState,
  dtMs: number,
  canvasSize: number
): boolean {
  if (!state.animating) return false

  const safeSize = Math.max(2, canvasSize)
  const half = safeSize / 2
  const baseRadius = computeBaseRadius(safeSize)

  const clampedDt = clamp(dtMs, 0, 50)
  const tauMs = state.anchorActive ? 55 : 85
  const alpha = clampedDt > 0 ? 1 - Math.exp(-clampedDt / tauMs) : 0

  const curLog = Math.log(Math.max(STICK_MIN_ZOOM, state.zoom))
  const tgtLog = Math.log(Math.max(STICK_MIN_ZOOM, state.targetZoom))
  const nextLog = curLog + (tgtLog - curLog) * alpha
  const nextZoom = Math.exp(nextLog)

  let nextOffsetX: number
  let nextOffsetY: number

  if (state.anchorActive) {
    const nextScale = baseRadius * nextZoom
    nextOffsetX = state.anchorPxX - half - state.anchorWorldX * nextScale
    nextOffsetY = state.anchorPxY - half + state.anchorWorldY * nextScale
  } else {
    // 非锚点切换（如重置回中心）时对视口逻辑中心做平滑插值，避免缩放轨迹弯曲
    const curScale = baseRadius * state.zoom
    const tgtScale = baseRadius * state.targetZoom
    const curCenterX = -state.offsetX / curScale
    const curCenterY = state.offsetY / curScale
    const tgtCenterX = -state.targetOffsetX / tgtScale
    const tgtCenterY = state.targetOffsetY / tgtScale

    const nextCenterX = curCenterX + (tgtCenterX - curCenterX) * alpha
    const nextCenterY = curCenterY + (tgtCenterY - curCenterY) * alpha
    const nextScale = baseRadius * nextZoom
    nextOffsetX = -nextCenterX * nextScale
    nextOffsetY = nextCenterY * nextScale
  }

  const done =
    Math.abs(tgtLog - nextLog) < 5e-4 &&
    Math.abs(state.targetOffsetX - nextOffsetX) < 0.15 &&
    Math.abs(state.targetOffsetY - nextOffsetY) < 0.15

  if (done) {
    state.zoom = state.targetZoom
    state.offsetX = state.targetOffsetX
    state.offsetY = state.targetOffsetY
    state.animating = false
    state.anchorActive = false
  } else {
    state.zoom = nextZoom
    state.offsetX = nextOffsetX
    state.offsetY = nextOffsetY
  }

  return true
}
