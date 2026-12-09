export const RESOLUTION_MIN_ZOOM_X = 0.2
export const RESOLUTION_MAX_ZOOM_X = 1000.0
export const RESOLUTION_MIN_ZOOM_Y = 0.1
export const RESOLUTION_MAX_ZOOM_Y = 2000.0
export const RESOLUTION_VERTICAL_MARGIN_PX = 20

export const AMP_NICE_MANTISSAS = [1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 8] as const
export const TIME_NICE_MANTISSAS = [1, 2, 2.5, 5] as const

const MAX_GRID_LINES_PER_AXIS = 256
const IN_CORE_EPSILON_PX = 1e-5

export interface ResolutionVerticalMetrics {
  midY: number
  baseScaleY: number
  scaleY: number
  axisY: number
}

export interface ResolutionAxisZones {
  xPadLeft: number
  xPadRight: number
  xCoreSpanPx: number
  yPadTop: number
  yPadBottom: number
  yCoreSpanPx: number
  xFeather: number
  yFeatherTop: number
  yFeatherBottom: number
}

export interface ResolutionGridLine {
  value: number
  pos: number
  isMajor: boolean
  isZero: boolean
}

export interface ResolutionAxisTick {
  value: number
  label: string
  pos: number
  alpha: number
  isZero: boolean
  inCore: boolean
}

export interface ResolutionScaleLayout {
  xStepMs: number
  xMinorStepMs: number
  yStep: number
  yMinorStep: number
  useSeconds: boolean
  zones: ResolutionAxisZones
  xGridLines: ResolutionGridLine[]
  yGridLines: ResolutionGridLine[]
  xTicks: ResolutionAxisTick[]
  yTicks: ResolutionAxisTick[]
  zeroAxisY: number
  upperBoundY: number
  lowerBoundY: number
}

export interface ResolutionViewportState {
  zoomX: number
  zoomY: number
  scrollX: number
  offsetY: number
  targetZoomX: number
  targetZoomY: number
  targetScrollX: number
  targetOffsetY: number
  animating: boolean
  anchorXActive: boolean
  anchorXRatio: number
  anchorTimeMs: number
  anchorYActive: boolean
  anchorYCss: number
  anchorValue: number
}

function clamp(val: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, val))
}

/**
 * 计算垂直视图映射指标（支持物理像素与 CSS 逻辑像素复用）
 */
export function getResolutionVerticalMetrics(
  height: number,
  zoomY: number,
  offsetY: number,
  dpr = 1
): ResolutionVerticalMetrics {
  const safeHeight = Math.max(2, height)
  const midY = safeHeight / 2
  const baseScaleY = Math.max(1, midY - RESOLUTION_VERTICAL_MARGIN_PX * dpr)
  const scaleY = baseScaleY * Math.max(RESOLUTION_MIN_ZOOM_Y, zoomY)
  const axisY = midY + offsetY * scaleY
  return { midY, baseScaleY, scaleY, axisY }
}

/**
 * 计算摇杆分析图表四周的刻度安全区与羽化过渡带
 */
export function computeResolutionAxisZones(cssWidth: number, cssHeight: number): ResolutionAxisZones {
  const w = Math.max(1, cssWidth)
  const h = Math.max(1, cssHeight)
  const xPadLeft = Math.min(76, Math.max(52, Math.round(w * 0.075)))
  const xPadRight = Math.min(36, Math.max(22, Math.round(w * 0.04)))
  const xCoreSpanPx = Math.max(1, w - xPadLeft - xPadRight)

  const yPadTop = Math.min(56, Math.max(44, Math.round(h * 0.1)))
  const yPadBottom = Math.min(44, Math.max(34, Math.round(h * 0.08)))
  const yCoreSpanPx = Math.max(1, h - yPadTop - yPadBottom)

  return {
    xPadLeft,
    xPadRight,
    xCoreSpanPx,
    yPadTop,
    yPadBottom,
    yCoreSpanPx,
    xFeather: 14,
    yFeatherTop: 10,
    yFeatherBottom: 10
  }
}

/**
 * 在核心可视跨度内选择整洁刻度步长，使 coreSpan / step >= minTicks
 */
export function selectNiceStep(
  coreSpan: number,
  minTicks: number,
  mantissas: readonly number[]
): number {
  if (!Number.isFinite(coreSpan) || coreSpan <= 0) return 0.5
  const safeMinTicks = Math.max(1, minTicks)
  const maxStep = coreSpan / safeMinTicks
  const exp = Math.floor(Math.log10(maxStep))
  const threshold = maxStep * (1 + 1e-9)

  let bestStep = 0
  for (let e = exp - 1; e <= exp + 1; e++) {
    const pow10 = Math.pow(10, e)
    for (let i = 0; i < mantissas.length; i++) {
      const candidate = mantissas[i] * pow10
      if (candidate <= threshold && candidate > bestStep) {
        bestStep = candidate
      }
    }
  }
  return bestStep > 0 ? bestStep : maxStep
}

function getStepDecimals(step: number): number {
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
 * 格式化幅值刻度：零值显示 "0"，按步长精度对齐并剔除多余尾零与 "-0"
 */
export function formatAmplitudeTick(value: number, step: number): string {
  if (!Number.isFinite(value) || !Number.isFinite(step) || step <= 0) return '0'
  if (Math.abs(value) < step * 1e-6) return '0'

  const rounded = Math.round(value / step) * step
  if (Math.abs(rounded) < step * 1e-6) return '0'

  const decimals = getStepDecimals(step)
  const fixed = rounded.toFixed(decimals)
  const trimmed = fixed.includes('.') ? fixed.replace(/\.?0+$/, '') : fixed
  return trimmed === '-0' ? '0' : trimmed
}

/**
 * 格式化时间刻度：整轴统一采用 s 或 ms 单位
 */
export function formatTimeTick(timeMs: number, stepMs: number, useSeconds: boolean): string {
  if (useSeconds) {
    return `${formatAmplitudeTick(timeMs / 1000, stepMs / 1000)}s`
  }
  return `${formatAmplitudeTick(timeMs, stepMs)}ms`
}

function buildLinearGridLines(
  minVal: number,
  maxVal: number,
  minorStep: number,
  limitPx: number,
  toPos: (v: number) => number
): ResolutionGridLine[] {
  const low = Math.min(minVal, maxVal)
  const high = Math.max(minVal, maxVal)
  const idxStart = Math.floor(low / minorStep) - 1
  const idxEnd = Math.ceil(high / minorStep) + 1
  if (idxEnd - idxStart > MAX_GRID_LINES_PER_AXIS) return []

  const lines: ResolutionGridLine[] = []
  for (let idx = idxStart; idx <= idxEnd; idx++) {
    const value = idx * minorStep
    const pos = toPos(value)
    if (pos < -1 || pos > limitPx + 1) continue
    lines.push({
      value,
      pos,
      isMajor: idx % 2 === 0,
      isZero: idx === 0
    })
  }
  return lines
}

function computeEdgeAlpha(
  pos: number,
  coreMin: number,
  coreMax: number,
  featherStart: number,
  featherEnd: number
): number {
  const outerMin = coreMin - featherStart
  const outerMax = coreMax + featherEnd
  if (pos < outerMin - IN_CORE_EPSILON_PX || pos > outerMax + IN_CORE_EPSILON_PX) return 0
  if (pos < coreMin) {
    return featherStart > 0 ? clamp((pos - outerMin) / featherStart, 0, 1) : 0
  }
  if (pos > coreMax) {
    return featherEnd > 0 ? clamp((outerMax - pos) / featherEnd, 0, 1) : 0
  }
  return 1
}

/**
 * 计算摇杆分析波形图在当前视口下的自适应 X(时间) / Y(幅值) 刻度与网格布局
 */
export function computeResolutionAxisTicks(params: {
  cssWidth: number
  cssHeight: number
  timeWindow: number
  zoomX: number
  zoomY: number
  scrollX: number
  offsetY: number
}): ResolutionScaleLayout {
  const { cssWidth, cssHeight, timeWindow, zoomX, zoomY, scrollX, offsetY } = params
  const w = Math.max(1, cssWidth)
  const h = Math.max(1, cssHeight)
  const safeZoomX = Math.max(RESOLUTION_MIN_ZOOM_X, Number.isFinite(zoomX) ? zoomX : 1)
  const safeZoomY = Math.max(RESOLUTION_MIN_ZOOM_Y, Number.isFinite(zoomY) ? zoomY : 1)

  const zones = computeResolutionAxisZones(w, h)
  const currentWindow = Math.max(0.01, timeWindow / safeZoomX)
  const tEnd = scrollX
  const tStart = tEnd - currentWindow

  const { midY, scaleY, axisY } = getResolutionVerticalMetrics(h, safeZoomY, offsetY, 1)

  const xCoreSpanMs = (zones.xCoreSpanPx / w) * currentWindow
  const xMinTicks = Math.max(3, Math.min(6, Math.floor(zones.xCoreSpanPx / 155)))
  const xStepMs = selectNiceStep(xCoreSpanMs, xMinTicks, TIME_NICE_MANTISSAS)
  const xMinorStepMs = xStepMs / 2

  const yCoreSpanLogical = zones.yCoreSpanPx / scaleY
  const yMinTicks = Math.max(3, Math.min(5, Math.floor(zones.yCoreSpanPx / 105)))
  const yStep = selectNiceStep(yCoreSpanLogical, yMinTicks, AMP_NICE_MANTISSAS)
  const yMinorStep = yStep / 2

  const maxAbsTimeMs = Math.max(Math.abs(tStart), Math.abs(tEnd))
  const useSeconds = xStepMs >= 100 || maxAbsTimeMs >= 10000

  const toXPos = (t: number) => ((t - tStart) / currentWindow) * w
  const toYPos = (v: number) => midY - (v - offsetY) * scaleY

  const yValTop = offsetY + midY / scaleY
  const yValBottom = offsetY - (h - midY) / scaleY

  const xGridLines = buildLinearGridLines(tStart, tEnd, xMinorStepMs, w, toXPos)
  const yGridLines = buildLinearGridLines(yValBottom, yValTop, yMinorStep, h, toYPos)

  // X 轴主刻度（从左到右按 pos 升序排列）
  const xCoreMin = zones.xPadLeft
  const xCoreMax = w - zones.xPadRight
  const xOuterMin = xCoreMin - zones.xFeather
  const xOuterMax = xCoreMax + zones.xFeather
  const tOuterMin = tStart + (xOuterMin / w) * currentWindow
  const tOuterMax = tStart + (xOuterMax / w) * currentWindow
  const xIdxStart = Math.floor(tOuterMin / xStepMs) - 1
  const xIdxEnd = Math.ceil(tOuterMax / xStepMs) + 1

  const xTicks: ResolutionAxisTick[] = []
  if (xIdxEnd - xIdxStart <= MAX_GRID_LINES_PER_AXIS) {
    for (let idx = xIdxStart; idx <= xIdxEnd; idx++) {
      const value = idx * xStepMs
      const pos = toXPos(value)
      const alpha = computeEdgeAlpha(pos, xCoreMin, xCoreMax, zones.xFeather, zones.xFeather)
      if (alpha <= 0) continue
      xTicks.push({
        value,
        label: formatTimeTick(value, xStepMs, useSeconds),
        pos,
        alpha,
        isZero: idx === 0,
        inCore: pos >= xCoreMin - IN_CORE_EPSILON_PX && pos <= xCoreMax + IN_CORE_EPSILON_PX
      })
    }
  }

  // Y 轴主刻度（按屏幕从上到下 pos 升序 / 数值降序排列，方便纵向直接做防重叠判断）
  const yCoreMin = zones.yPadTop
  const yCoreMax = h - zones.yPadBottom
  const yOuterMin = yCoreMin - zones.yFeatherTop
  const yOuterMax = yCoreMax + zones.yFeatherBottom
  const vOuterHigh = offsetY + (midY - yOuterMin) / scaleY
  const vOuterLow = offsetY + (midY - yOuterMax) / scaleY
  const yIdxStart = Math.floor(vOuterLow / yStep) - 1
  const yIdxEnd = Math.ceil(vOuterHigh / yStep) + 1

  const yTicks: ResolutionAxisTick[] = []
  if (yIdxEnd - yIdxStart <= MAX_GRID_LINES_PER_AXIS) {
    for (let idx = yIdxEnd; idx >= yIdxStart; idx--) {
      const value = idx * yStep
      const pos = toYPos(value)
      const alpha = computeEdgeAlpha(pos, yCoreMin, yCoreMax, zones.yFeatherTop, zones.yFeatherBottom)
      if (alpha <= 0) continue
      yTicks.push({
        value,
        label: formatAmplitudeTick(value, yStep),
        pos,
        alpha,
        isZero: idx === 0,
        inCore: pos >= yCoreMin - IN_CORE_EPSILON_PX && pos <= yCoreMax + IN_CORE_EPSILON_PX
      })
    }
  }

  return {
    xStepMs,
    xMinorStepMs,
    yStep,
    yMinorStep,
    useSeconds,
    zones,
    xGridLines,
    yGridLines,
    xTicks,
    yTicks,
    zeroAxisY: axisY,
    upperBoundY: toYPos(1),
    lowerBoundY: toYPos(-1)
  }
}

export function createResolutionViewportState(): ResolutionViewportState {
  return {
    zoomX: 1.0,
    zoomY: 1.0,
    scrollX: 0,
    offsetY: 0,
    targetZoomX: 1.0,
    targetZoomY: 1.0,
    targetScrollX: 0,
    targetOffsetY: 0,
    animating: false,
    anchorXActive: false,
    anchorXRatio: 0,
    anchorTimeMs: 0,
    anchorYActive: false,
    anchorYCss: 0,
    anchorValue: 0
  }
}

export function resetResolutionViewportImmediate(state: ResolutionViewportState): void {
  state.zoomX = 1.0
  state.zoomY = 1.0
  state.scrollX = 0
  state.offsetY = 0
  state.targetZoomX = 1.0
  state.targetZoomY = 1.0
  state.targetScrollX = 0
  state.targetOffsetY = 0
  state.animating = false
  state.anchorXActive = false
  state.anchorYActive = false
}

/**
 * 以鼠标 X 坐标对应时间点为锚点进行时间轴平滑缩放
 */
export function applyResolutionWheelX(
  state: ResolutionViewportState,
  params: {
    deltaY: number
    cursorX: number
    cssWidth: number
    timeWindow: number
    immediate?: boolean
  }
): void {
  const { deltaY, cursorX, cssWidth, timeWindow, immediate = false } = params
  const w = Math.max(1, cssWidth)
  const clampedDelta = clamp(deltaY, -180, 180)
  const factor = Math.pow(1.16, -clampedDelta / 100)

  const ratioX = clamp(1 - cursorX / w, 0, 1)
  const anchorTimeMs = state.scrollX - ratioX * (timeWindow / state.zoomX)

  let nextTargetZoomX = clamp(state.targetZoomX * factor, RESOLUTION_MIN_ZOOM_X, RESOLUTION_MAX_ZOOM_X)
  if (state.targetZoomX > 1.02 && nextTargetZoomX < 1.02 && nextTargetZoomX > 0.9) {
    nextTargetZoomX = 1.0
  }

  const targetScrollX = anchorTimeMs + ratioX * (timeWindow / nextTargetZoomX)
  state.targetZoomX = nextTargetZoomX
  state.targetScrollX = targetScrollX

  if (immediate) {
    state.zoomX = nextTargetZoomX
    state.scrollX = targetScrollX
    state.anchorXActive = false
    state.animating = state.anchorYActive
  } else {
    state.anchorXActive = true
    state.anchorXRatio = ratioX
    state.anchorTimeMs = anchorTimeMs
    state.animating = true
  }
}

/**
 * 以鼠标 Y 坐标对应幅值为锚点进行幅值轴平滑缩放
 */
export function applyResolutionWheelY(
  state: ResolutionViewportState,
  params: {
    deltaY: number
    cursorY: number
    cssHeight: number
    immediate?: boolean
  }
): void {
  const { deltaY, cursorY, cssHeight, immediate = false } = params
  const clampedDelta = clamp(deltaY, -180, 180)
  const factor = Math.pow(1.16, -clampedDelta / 100)

  const { midY, baseScaleY, scaleY } = getResolutionVerticalMetrics(cssHeight, state.zoomY, state.offsetY, 1)
  const anchorValue = state.offsetY + (midY - cursorY) / scaleY

  let nextTargetZoomY = clamp(state.targetZoomY * factor, RESOLUTION_MIN_ZOOM_Y, RESOLUTION_MAX_ZOOM_Y)
  if (state.targetZoomY > 1.02 && nextTargetZoomY < 1.02 && nextTargetZoomY > 0.9) {
    nextTargetZoomY = 1.0
  }

  let targetOffsetY = anchorValue - (midY - cursorY) / (baseScaleY * nextTargetZoomY)
  let anchorYActive = true
  if (nextTargetZoomY === 1.0 && Math.abs(targetOffsetY) < 0.04) {
    targetOffsetY = 0
    anchorYActive = false
  }

  state.targetZoomY = nextTargetZoomY
  state.targetOffsetY = targetOffsetY

  if (immediate) {
    state.zoomY = nextTargetZoomY
    state.offsetY = targetOffsetY
    state.anchorYActive = false
    state.animating = state.anchorXActive
  } else {
    state.anchorYActive = anchorYActive
    state.anchorYCss = cursorY
    state.anchorValue = anchorValue
    state.animating = true
  }
}

/**
 * 1:1 响应指针拖拽平移 X(时间) 与 Y(幅值)，并冻结当前缩放动画
 */
export function applyResolutionPan(
  state: ResolutionViewportState,
  params: {
    dxCss: number
    dyCss: number
    cssWidth: number
    cssHeight: number
    timeWindow: number
  }
): void {
  const { dxCss, dyCss, cssWidth, cssHeight, timeWindow } = params
  const w = Math.max(1, cssWidth)
  const currentWindow = timeWindow / Math.max(RESOLUTION_MIN_ZOOM_X, state.zoomX)
  state.scrollX -= (dxCss / w) * currentWindow

  const { scaleY } = getResolutionVerticalMetrics(cssHeight, state.zoomY, state.offsetY, 1)
  state.offsetY += dyCss / scaleY

  state.targetZoomX = state.zoomX
  state.targetZoomY = state.zoomY
  state.targetScrollX = state.scrollX
  state.targetOffsetY = state.offsetY
  state.anchorXActive = false
  state.anchorYActive = false
  state.animating = false
}

/**
 * 平滑重置或立即恢复视图到 1.0x / 1.0x 基准视角
 */
export function applyResolutionResetView(
  state: ResolutionViewportState,
  params: {
    sessionTimeMs: number
    immediate?: boolean
  }
): void {
  const { sessionTimeMs, immediate = false } = params
  state.targetZoomX = 1.0
  state.targetZoomY = 1.0
  state.targetOffsetY = 0
  state.targetScrollX = sessionTimeMs
  state.anchorXActive = false
  state.anchorYActive = false

  if (immediate) {
    state.zoomX = 1.0
    state.zoomY = 1.0
    state.offsetY = 0
    state.scrollX = sessionTimeMs
    state.animating = false
  } else {
    state.animating = true
  }
}

/**
 * 帧率无关的对数空间指数缓动步进，同时兼容实时采集下的 autoFollow 零延迟跟随
 */
export function stepResolutionViewport(
  state: ResolutionViewportState,
  params: {
    dtMs: number
    cssWidth: number
    cssHeight: number
    timeWindow: number
    autoFollow: boolean
    sessionTimeMs: number
  }
): boolean {
  const { dtMs, cssHeight, timeWindow, autoFollow, sessionTimeMs } = params
  let changed = false

  if (autoFollow) {
    if (state.scrollX !== sessionTimeMs || state.targetScrollX !== sessionTimeMs) {
      state.scrollX = sessionTimeMs
      state.targetScrollX = sessionTimeMs
      changed = true
    }
    state.anchorXActive = false
  }

  if (!state.animating) {
    return changed
  }

  const clampedDt = clamp(dtMs, 0, 50)
  const hasAnchor = state.anchorXActive || state.anchorYActive
  const tauMs = hasAnchor ? 55 : 85
  const alpha = clampedDt > 0 ? 1 - Math.exp(-clampedDt / tauMs) : 0

  const curLogX = Math.log(Math.max(RESOLUTION_MIN_ZOOM_X, state.zoomX))
  const tgtLogX = Math.log(Math.max(RESOLUTION_MIN_ZOOM_X, state.targetZoomX))
  const nextLogX = curLogX + (tgtLogX - curLogX) * alpha
  const nextZoomX = Math.exp(nextLogX)

  const curLogY = Math.log(Math.max(RESOLUTION_MIN_ZOOM_Y, state.zoomY))
  const tgtLogY = Math.log(Math.max(RESOLUTION_MIN_ZOOM_Y, state.targetZoomY))
  const nextLogY = curLogY + (tgtLogY - curLogY) * alpha
  const nextZoomY = Math.exp(nextLogY)

  let nextScrollX = state.scrollX
  if (!autoFollow) {
    if (state.anchorXActive) {
      nextScrollX = state.anchorTimeMs + state.anchorXRatio * (timeWindow / nextZoomX)
    } else {
      nextScrollX = state.scrollX + (state.targetScrollX - state.scrollX) * alpha
    }
  } else {
    nextScrollX = sessionTimeMs
  }

  let nextOffsetY: number
  if (state.anchorYActive) {
    const { midY, baseScaleY } = getResolutionVerticalMetrics(cssHeight, nextZoomY, state.offsetY, 1)
    nextOffsetY = state.anchorValue - (midY - state.anchorYCss) / (baseScaleY * nextZoomY)
  } else {
    nextOffsetY = state.offsetY + (state.targetOffsetY - state.offsetY) * alpha
  }

  const xDone =
    Math.abs(tgtLogX - nextLogX) < 5e-4 &&
    (autoFollow || Math.abs(state.targetScrollX - nextScrollX) < 0.5)
  const yDone =
    Math.abs(tgtLogY - nextLogY) < 5e-4 &&
    Math.abs(state.targetOffsetY - nextOffsetY) < 1e-4

  if (xDone && yDone) {
    state.zoomX = state.targetZoomX
    state.zoomY = state.targetZoomY
    state.scrollX = autoFollow ? sessionTimeMs : state.targetScrollX
    state.offsetY = state.targetOffsetY
    state.animating = false
    state.anchorXActive = false
    state.anchorYActive = false
  } else {
    state.zoomX = nextZoomX
    state.zoomY = nextZoomY
    state.scrollX = nextScrollX
    state.offsetY = nextOffsetY
  }

  return true
}
