export interface LatencyRingBufferLike {
  t: ArrayLike<number>
  v: ArrayLike<number>
  head: number
  count: number
  capacity: number
}

export interface AutoHzRange {
  minHz: number
  maxHz: number
}

// 复用固定大小采样缓冲，避免在 requestAnimationFrame 绘制热路径中每帧分配内存
export const AUTO_SCALE_MAX_SAMPLES = 2048
export const AUTO_SCALE_MIN_PERCENTILE_SAMPLES = 20
export const AUTO_SCALE_LOW_PERCENTILE = 0.01
export const AUTO_SCALE_HIGH_PERCENTILE = 0.99

// 自动高度（Hz 轴）防抖与平滑过渡参数
export const AUTO_SCALE_SAMPLE_INTERVAL_MS = 180
export const AUTO_SCALE_EXPAND_DEADBAND = 0.08
export const AUTO_SCALE_SHRINK_DEADBAND = 0.22
export const AUTO_SCALE_TAU_EXPAND_MS = 320
export const AUTO_SCALE_TAU_SHRINK_MS = 750
export const AUTO_SCALE_TAU_DISJOINT_MS = 180
export const AUTO_SCALE_MAX_DT_MS = 250

// 鲁棒中心对称聚拢参数（防止 8KHz 高频量化抖动撑满整个纵轴）
export const AUTO_SCALE_MIN_REL_HALF_SPAN = 0.08
export const AUTO_SCALE_IQR_MULTIPLIER = 5.5
export const AUTO_SCALE_P95_MULTIPLIER = 4.0
export const AUTO_SCALE_P99_MULTIPLIER = 2.2
export const AUTO_SCALE_P99_CAP_REL_CENTER = 0.95
export const AUTO_SCALE_P99_CAP_P95_MULTIPLIER = 4.5

// 平均值（AVG）轴线节流与指数平滑参数
export const AVG_LINE_SAMPLE_INTERVAL_MS = 120
export const AVG_LINE_TAU_MS = 160

export const LATENCY_MIN_WINDOW_MS = 10
export const LATENCY_MAX_WINDOW_MS = 1000000
export const LATENCY_MIN_HZ_SPAN = 1
export const LATENCY_MAX_HZ_SPAN = 100000
export const LATENCY_DEFAULT_MIN_HZ = 0
export const LATENCY_DEFAULT_MAX_HZ = 2000
export const LATENCY_MIN_DOT_SIZE = 1
export const LATENCY_MAX_DOT_SIZE = 10
export const LATENCY_DEFAULT_DOT_SIZE = 1.8

export const LATENCY_TIME_MANTISSAS = [1, 2, 2.5, 5] as const
export const LATENCY_HZ_MANTISSAS = [1, 1.25, 2, 2.5, 4, 5, 8] as const
export const STANDARD_POLLING_RATES_HZ = [125, 250, 500, 1000, 2000, 4000, 8000, 16000] as const

const MAX_GRID_LINES_PER_AXIS = 256
const IN_CORE_EPSILON_PX = 1e-5

export interface LatencyAxisZones {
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

export interface LatencyGridLine {
  value: number
  pos: number
  isMajor: boolean
  isReference: boolean
}

export interface LatencyAxisTick {
  value: number
  label: string
  pos: number
  alpha: number
  isReference: boolean
  inCore: boolean
}

export interface LatencyReferenceLine {
  hz: number
  pos: number
  label: string
}

export interface LatencyScaleLayout {
  xStepMs: number
  xMinorStepMs: number
  yStepHz: number
  yMinorStepHz: number
  useSeconds: boolean
  useKHz: boolean
  zones: LatencyAxisZones
  xGridLines: LatencyGridLine[]
  yGridLines: LatencyGridLine[]
  xTicks: LatencyAxisTick[]
  yTicks: LatencyAxisTick[]
  referenceLines: LatencyReferenceLine[]
  zeroTimeX: number
}

export interface LatencyViewportState {
  windowMs: number
  offsetXMs: number
  minHz: number
  maxHz: number
  dotSize: number
  targetWindowMs: number
  targetOffsetXMs: number
  targetMinHz: number
  targetMaxHz: number
  targetDotSize: number
  isAutoHz: boolean
  animating: boolean
  anchorXActive: boolean
  anchorXRatio: number
  anchorRelTimeMs: number
  anchorYActive: boolean
  anchorYRatio: number
  anchorHz: number
}

export interface StabilizedAutoHzState {
  initialized: boolean
  targetMinHz: number
  targetMaxHz: number
  currentMinHz: number
  currentMaxHz: number
  lastSampleTimeMs: number
  lastStepTimeMs: number
  forceNextTarget?: boolean
}

export interface StabilizedAvgHzState {
  initialized: boolean
  targetAvgHz: number
  currentAvgHz: number
  lastSampleTimeMs: number
  lastStepTimeMs: number
}

export function createStabilizedAutoHzState(): StabilizedAutoHzState {
  return {
    initialized: false,
    targetMinHz: 0,
    targetMaxHz: 2000,
    currentMinHz: 0,
    currentMaxHz: 2000,
    lastSampleTimeMs: -Infinity,
    lastStepTimeMs: -Infinity,
    forceNextTarget: false
  }
}

export function resetStabilizedAutoHzState(state: StabilizedAutoHzState): void {
  state.initialized = false
  state.lastSampleTimeMs = -Infinity
  state.lastStepTimeMs = -Infinity
  state.forceNextTarget = false
}

export function transitionStabilizedAutoHzFrom(
  state: StabilizedAutoHzState,
  minHz: number,
  maxHz: number
): void {
  const safeMin = Number.isFinite(minHz) ? Math.max(0, minHz) : 0
  const safeMax = Number.isFinite(maxHz) ? Math.max(safeMin + LATENCY_MIN_HZ_SPAN, maxHz) : LATENCY_DEFAULT_MAX_HZ
  state.initialized = true
  state.currentMinHz = safeMin
  state.currentMaxHz = safeMax
  state.targetMinHz = safeMin
  state.targetMaxHz = safeMax
  state.lastSampleTimeMs = -Infinity
  state.lastStepTimeMs = -Infinity
  state.forceNextTarget = true
}

export function requestImmediateAutoHzSample(state: StabilizedAutoHzState): void {
  state.lastSampleTimeMs = -Infinity
}

/**
 * 基于已采样的频率数组计算以中位数为中心的鲁棒对称 Y 轴范围。
 * 综合最小相对半跨度、IQR (P25..P75)、P95 与带毛刺封顶保护的 P99，
 * 让 8KHz 等高频抖动带自然聚拢在视野中段。
 * 会原地排序 samples[0..sampleCount)，调用方应传入可复用的临时缓冲区。
 */
export function computeAutoHzRangeFromSamples(
  samples: Float64Array,
  sampleCount: number
): AutoHzRange | null {
  if (sampleCount <= 0) return null

  const active = samples.subarray(0, sampleCount)
  active.sort()

  if (sampleCount >= AUTO_SCALE_MIN_PERCENTILE_SAMPLES) {
    const p01 = active[Math.floor((sampleCount - 1) * AUTO_SCALE_LOW_PERCENTILE)]
    const p05 = active[Math.floor((sampleCount - 1) * 0.05)]
    const p25 = active[Math.floor((sampleCount - 1) * 0.25)]
    const medianHz = active[Math.floor((sampleCount - 1) * 0.5)]
    const p75 = active[Math.floor((sampleCount - 1) * 0.75)]
    const p95 = active[Math.floor((sampleCount - 1) * 0.95)]
    const p99 = active[Math.floor((sampleCount - 1) * AUTO_SCALE_HIGH_PERCENTILE)]

    if (!Number.isFinite(medianHz) || medianHz <= 0) return null

    const iqr = Math.max(0, p75 - p25)
    const halfP95 = Math.max(0, medianHz - p05, p95 - medianHz)
    const halfP99 = Math.max(0, medianHz - p01, p99 - medianHz)
    const p99Cap = Math.max(
      medianHz * AUTO_SCALE_P99_CAP_REL_CENTER,
      halfP95 * AUTO_SCALE_P99_CAP_P95_MULTIPLIER
    )
    const cappedP99Half = Math.min(halfP99 * AUTO_SCALE_P99_MULTIPLIER, p99Cap)

    const halfSpan = Math.max(
      medianHz * AUTO_SCALE_MIN_REL_HALF_SPAN,
      iqr * AUTO_SCALE_IQR_MULTIPLIER,
      halfP95 * AUTO_SCALE_P95_MULTIPLIER,
      cappedP99Half
    )

    return {
      minHz: Math.max(0, medianHz - halfSpan),
      maxHz: medianHz + halfSpan
    }
  }

  const medianHz = active[sampleCount >>> 1]
  const lowHz = active[0]
  const highHz = active[sampleCount - 1]
  if (!Number.isFinite(medianHz) || medianHz <= 0 || !Number.isFinite(highHz) || highHz <= 0) {
    return null
  }

  const safeLowHz = Number.isFinite(lowHz) && lowHz > 0 ? lowHz : 0
  const halfSpread = Math.max(0, medianHz - safeLowHz, highHz - medianHz)
  const halfSpan = Math.max(
    medianHz * AUTO_SCALE_MIN_REL_HALF_SPAN,
    halfSpread * AUTO_SCALE_P99_MULTIPLIER
  )

  return {
    minHz: Math.max(0, medianHz - halfSpan),
    maxHz: medianHz + halfSpan
  }
}

interface LocatedWindowBounds {
  firstPos: number
  lastPos: number
  stride: number
  alignOffset: number
  minTime: number
  maxTime: number
}

function locateWindowBounds(
  buf: LatencyRingBufferLike | null | undefined,
  now: number,
  windowMs: number,
  maxSamples: number
): LocatedWindowBounds | null {
  if (!buf || buf.count <= 0 || buf.capacity <= 0 || windowMs <= 0) {
    return null
  }

  const { t, head, count, capacity } = buf
  const minTime = now - windowMs
  const maxTime = now

  const newestTs = t[(head + count - 1) % capacity]
  const oldestTs = t[head % capacity]
  if (newestTs < minTime || oldestTs > maxTime) {
    return null
  }

  // 二分定位窗口左边界：首个 t >= minTime 的逻辑位置
  let lo = 0
  let hi = count - 1
  while (lo < hi) {
    const mid = (lo + hi) >>> 1
    if (t[(head + mid) % capacity] < minTime) {
      lo = mid + 1
    } else {
      hi = mid
    }
  }
  const firstPos = lo

  if (t[(head + firstPos) % capacity] > maxTime) {
    return null
  }

  // 二分定位窗口右边界：最后一个 t <= maxTime 的逻辑位置
  lo = firstPos
  hi = count - 1
  while (lo < hi) {
    const mid = (lo + hi + 1) >>> 1
    if (t[(head + mid) % capacity] > maxTime) {
      hi = mid - 1
    } else {
      lo = mid
    }
  }
  const lastPos = lo

  const visibleCount = lastPos - firstPos + 1
  if (visibleCount <= 0) return null

  // 将步长量化为 2 的幂并对齐物理环形索引，避免窗口滑动时每帧采样相位漂移引发抖动
  const rawStride = Math.max(1, Math.ceil(visibleCount / Math.max(1, maxSamples)))
  let stride = 1
  while (stride < rawStride) stride <<= 1

  const startIdx = (head + firstPos) % capacity
  const rem = stride > 1 ? startIdx % stride : 0
  const alignOffset = rem === 0 ? 0 : stride - rem

  return {
    firstPos,
    lastPos,
    stride,
    alignOffset,
    minTime,
    maxTime
  }
}

/**
 * 从单调递增时间戳的环形缓冲区中均匀抽取当前可视时间窗口内的样本，
 * 并计算抗毛刺的居中对称 Y 轴频率范围。
 */
export function computeWindowAutoHzRange(
  buf: LatencyRingBufferLike | null | undefined,
  now: number,
  windowMs: number,
  scratch?: Float64Array
): AutoHzRange | null {
  const target =
    scratch && scratch.length > 0 ? scratch : new Float64Array(AUTO_SCALE_MAX_SAMPLES)

  const bounds = locateWindowBounds(buf, now, windowMs, target.length)
  if (!bounds || !buf) return null

  const { t, v, head, capacity } = buf
  const { firstPos, lastPos, stride, alignOffset, minTime, maxTime } = bounds

  let collected = 0
  for (
    let pos = firstPos + alignOffset;
    pos <= lastPos && collected < target.length;
    pos += stride
  ) {
    const idx = (head + pos) % capacity
    const ts = t[idx]
    if (ts < minTime || ts > maxTime) continue

    const val = v[idx]
    if (!Number.isFinite(val) || val <= 0) continue

    const hz = 1000 / val
    if (Number.isFinite(hz) && hz > 0) {
      target[collected++] = hz
    }
  }

  return computeAutoHzRangeFromSamples(target, collected)
}

/**
 * 计算当前可视时间窗口内的物理平均回报率：1000 / meanIntervalMs。
 * 与顶部平均回报率卡片保持同一物理定义，避免对 Hz 直接算术平均造成的倒数偏高偏差。
 */
export function computeWindowAverageHz(
  buf: LatencyRingBufferLike | null | undefined,
  now: number,
  windowMs: number
): number | null {
  const bounds = locateWindowBounds(buf, now, windowMs, AUTO_SCALE_MAX_SAMPLES)
  if (!bounds || !buf) return null

  const { t, v, head, capacity } = buf
  const { firstPos, lastPos, stride, alignOffset, minTime, maxTime } = bounds

  let sumIntervalMs = 0
  let validCount = 0
  for (let pos = firstPos + alignOffset; pos <= lastPos; pos += stride) {
    const idx = (head + pos) % capacity
    const ts = t[idx]
    if (ts < minTime || ts > maxTime) continue

    const val = v[idx]
    if (!Number.isFinite(val) || val <= 0) continue

    sumIntervalMs += val
    validCount++
  }

  if (validCount <= 0 || sumIntervalMs <= 0) return null
  return (1000 * validCount) / sumIntervalMs
}

export function createStabilizedAvgHzState(): StabilizedAvgHzState {
  return {
    initialized: false,
    targetAvgHz: 0,
    currentAvgHz: 0,
    lastSampleTimeMs: -Infinity,
    lastStepTimeMs: -Infinity
  }
}

export function resetStabilizedAvgHzState(state: StabilizedAvgHzState): void {
  state.initialized = false
  state.lastSampleTimeMs = -Infinity
  state.lastStepTimeMs = -Infinity
}

export function requestImmediateAvgHzSample(state: StabilizedAvgHzState): void {
  state.lastSampleTimeMs = -Infinity
}

/**
 * 结合采样节流与帧率无关的指数平滑更新平均值轴线高度
 */
export function stepStabilizedAvgHz(
  state: StabilizedAvgHzState,
  frameNowMs: number,
  computeRawAvg: () => number | null,
  immediate = false
): number | null {
  const shouldSample =
    !state.initialized ||
    !Number.isFinite(state.lastSampleTimeMs) ||
    frameNowMs - state.lastSampleTimeMs >= AVG_LINE_SAMPLE_INTERVAL_MS

  if (shouldSample) {
    state.lastSampleTimeMs = frameNowMs
    const rawAvg = computeRawAvg()
    if (rawAvg !== null && Number.isFinite(rawAvg) && rawAvg > 0) {
      if (!state.initialized || immediate) {
        state.initialized = true
        state.targetAvgHz = rawAvg
        state.currentAvgHz = rawAvg
        state.lastStepTimeMs = frameNowMs
        return state.currentAvgHz
      }
      state.targetAvgHz = rawAvg
    }
  }

  if (!state.initialized) return null

  if (immediate) {
    state.currentAvgHz = state.targetAvgHz
    state.lastStepTimeMs = frameNowMs
    return state.currentAvgHz
  }

  const rawDtMs = Number.isFinite(state.lastStepTimeMs) ? frameNowMs - state.lastStepTimeMs : 0
  const dtMs = Math.max(0, Math.min(AUTO_SCALE_MAX_DT_MS, rawDtMs))
  state.lastStepTimeMs = frameNowMs

  const snapEps = Math.max(0.05, state.targetAvgHz * 0.0002)
  const diff = state.targetAvgHz - state.currentAvgHz
  if (Math.abs(diff) <= snapEps) {
    state.currentAvgHz = state.targetAvgHz
  } else if (dtMs > 0) {
    const alpha = 1 - Math.exp(-dtMs / AVG_LINE_TAU_MS)
    const next = state.currentAvgHz + diff * alpha
    state.currentAvgHz = Math.abs(state.targetAvgHz - next) <= snapEps ? state.targetAvgHz : next
  }

  return state.currentAvgHz
}

/**
 * 格式化平均值轴线胶囊文案
 */
export function formatLatencyAvgHz(avgHz: number): string {
  const safe = Number.isFinite(avgHz) && avgHz > 0 ? avgHz : 0
  return `AVG ${safe.toFixed(1)}Hz`
}

function updateTargetWithDeadband(state: StabilizedAutoHzState, raw: AutoHzRange): void {
  const targetSpan = Math.max(1, state.targetMaxHz - state.targetMinHz)
  const rawSpan = Math.max(1, raw.maxHz - raw.minHz)

  const disjoint = raw.minHz >= state.targetMaxHz || raw.maxHz <= state.targetMinHz
  const drasticSpanChange = rawSpan > targetSpan * 1.5 || rawSpan < targetSpan * 0.55

  if (disjoint || drasticSpanChange) {
    state.targetMinHz = raw.minHz
    state.targetMaxHz = raw.maxHz
    return
  }

  const expandThreshold = targetSpan * AUTO_SCALE_EXPAND_DEADBAND
  const shrinkThreshold = targetSpan * AUTO_SCALE_SHRINK_DEADBAND

  let nextMin = state.targetMinHz
  let nextMax = state.targetMaxHz

  if (raw.minHz < state.targetMinHz - expandThreshold || raw.minHz > state.targetMinHz + shrinkThreshold) {
    nextMin = raw.minHz
  }
  if (raw.maxHz > state.targetMaxHz + expandThreshold || raw.maxHz < state.targetMaxHz - shrinkThreshold) {
    nextMax = raw.maxHz
  }

  if (nextMax <= nextMin) {
    state.targetMinHz = raw.minHz
    state.targetMaxHz = raw.maxHz
    return
  }

  state.targetMinHz = nextMin
  state.targetMaxHz = nextMax
}

function interpolateBound(
  current: number,
  target: number,
  dtMs: number,
  tauMs: number,
  snapEps: number
): number {
  const diff = target - current
  if (Math.abs(diff) <= snapEps) return target
  if (dtMs <= 0) return current
  const alpha = 1 - Math.exp(-dtMs / tauMs)
  const next = current + diff * alpha
  return Math.abs(target - next) <= snapEps ? target : next
}

/**
 * 结合采样节流、死区迟滞与帧率无关的指数平滑推进自动 Y 轴范围。
 * 首次初始化时立即对齐到目标范围；稳态小幅抖动被死区吸收；真实变化平滑过渡。
 */
export function stepStabilizedAutoHzRange(
  state: StabilizedAutoHzState,
  frameNowMs: number,
  computeRawRange: () => AutoHzRange | null
): AutoHzRange | null {
  const shouldSample =
    !state.initialized ||
    !Number.isFinite(state.lastSampleTimeMs) ||
    frameNowMs - state.lastSampleTimeMs >= AUTO_SCALE_SAMPLE_INTERVAL_MS

  if (shouldSample) {
    state.lastSampleTimeMs = frameNowMs
    const rawRange = computeRawRange()
    if (rawRange) {
      if (!state.initialized) {
        state.initialized = true
        state.targetMinHz = rawRange.minHz
        state.targetMaxHz = rawRange.maxHz
        state.currentMinHz = rawRange.minHz
        state.currentMaxHz = rawRange.maxHz
        state.lastStepTimeMs = frameNowMs
        state.forceNextTarget = false
        return { minHz: state.currentMinHz, maxHz: state.currentMaxHz }
      }
      if (state.forceNextTarget) {
        state.targetMinHz = rawRange.minHz
        state.targetMaxHz = rawRange.maxHz
        state.forceNextTarget = false
      } else {
        updateTargetWithDeadband(state, rawRange)
      }
    }
  }

  if (!state.initialized) return null

  const rawDtMs = Number.isFinite(state.lastStepTimeMs) ? frameNowMs - state.lastStepTimeMs : 0
  const dtMs = Math.max(0, Math.min(AUTO_SCALE_MAX_DT_MS, rawDtMs))
  state.lastStepTimeMs = frameNowMs

  const targetSpan = Math.max(1, state.targetMaxHz - state.targetMinHz)
  const snapEps = Math.max(0.5, targetSpan * 0.001)
  const isDisjoint = state.targetMinHz > state.currentMaxHz || state.targetMaxHz < state.currentMinHz

  const minTau = isDisjoint
    ? AUTO_SCALE_TAU_DISJOINT_MS
    : state.targetMinHz < state.currentMinHz
      ? AUTO_SCALE_TAU_EXPAND_MS
      : AUTO_SCALE_TAU_SHRINK_MS
  const maxTau = isDisjoint
    ? AUTO_SCALE_TAU_DISJOINT_MS
    : state.targetMaxHz > state.currentMaxHz
      ? AUTO_SCALE_TAU_EXPAND_MS
      : AUTO_SCALE_TAU_SHRINK_MS

  state.currentMinHz = interpolateBound(state.currentMinHz, state.targetMinHz, dtMs, minTau, snapEps)
  state.currentMaxHz = interpolateBound(state.currentMaxHz, state.targetMaxHz, dtMs, maxTau, snapEps)

  return { minHz: state.currentMinHz, maxHz: state.currentMaxHz }
}

function clamp(val: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, val))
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

function formatTrimmedNumber(value: number, step: number): string {
  if (!Number.isFinite(value) || !Number.isFinite(step) || step <= 0) return '0'
  if (Math.abs(value) < step * 1e-6) return '0'

  const rounded = Math.round(value / step) * step
  if (Math.abs(rounded) < step * 1e-6) return '0'

  const decimals = getStepDecimals(step)
  const fixed = rounded.toFixed(decimals)
  const trimmed = fixed.includes('.') ? fixed.replace(/\.?0+$/, '') : fixed
  return trimmed === '-0' ? '0' : trimmed
}

function isStandardPollingRate(hz: number, stepHz: number): boolean {
  const tol = Math.max(0.5, stepHz * 1e-4)
  for (let i = 0; i < STANDARD_POLLING_RATES_HZ.length; i++) {
    if (Math.abs(hz - STANDARD_POLLING_RATES_HZ[i]) <= tol) {
      return true
    }
  }
  return false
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
 * 计算回报率点图四周刻度安全区与羽化过渡带，确保不与标题、右上角 HUD 及边缘互相遮挡
 */
export function computeLatencyAxisZones(cssWidth: number, cssHeight: number): LatencyAxisZones {
  const w = Math.max(1, cssWidth)
  const h = Math.max(1, cssHeight)
  const xPadLeft = Math.min(86, Math.max(66, Math.round(w * 0.085)))
  const xPadRight = Math.min(36, Math.max(22, Math.round(w * 0.04)))
  const xCoreSpanPx = Math.max(1, w - xPadLeft - xPadRight)

  const yPadTop = Math.min(54, Math.max(42, Math.round(h * 0.1)))
  const yPadBottom = Math.min(44, Math.max(34, Math.round(h * 0.09)))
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
export function selectLatencyNiceStep(
  coreSpan: number,
  minTicks: number,
  mantissas: readonly number[]
): number {
  if (!Number.isFinite(coreSpan) || coreSpan <= 0) return 1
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

/**
 * 格式化时间轴刻度（带 s / ms 单位）
 */
export function formatLatencyTimeTick(
  relTimeMs: number,
  stepMs: number,
  useSeconds: boolean
): string {
  if (useSeconds) {
    return `${formatTrimmedNumber(relTimeMs / 1000, stepMs / 1000)}s`
  }
  return `${formatTrimmedNumber(relTimeMs, stepMs)}ms`
}

/**
 * 格式化频率轴刻度（带 Hz / kHz 单位）
 */
export function formatLatencyHzTick(
  hz: number,
  stepHz: number,
  useKHz: boolean
): string {
  if (useKHz) {
    return `${formatTrimmedNumber(hz / 1000, stepHz / 1000)}kHz`
  }
  return `${formatTrimmedNumber(hz, stepHz)}Hz`
}

/**
 * 格式化 HUD 时间窗口跨度（带 s / ms 单位）
 */
export function formatLatencyWindowDuration(windowMs: number): string {
  const safe = Number.isFinite(windowMs) ? Math.max(0.01, windowMs) : 5000
  if (safe >= 1000) {
    const sec = safe / 1000
    const formatted = sec >= 10 ? sec.toFixed(1).replace(/\.0$/, '') : sec.toFixed(1)
    return `${formatted}s`
  }
  if (safe >= 10) {
    return `${Math.round(safe)}ms`
  }
  return `${safe.toFixed(1)}ms`
}

/**
 * 格式化手动 Y 轴跨度（带 Hz / kHz 单位）
 */
export function formatLatencyHzSpan(spanHz: number): string {
  const safe = Number.isFinite(spanHz) ? Math.max(0.1, spanHz) : 1000
  if (safe >= 1000) {
    const khz = safe / 1000
    const fixed = khz >= 10 ? khz.toFixed(1) : khz.toFixed(2)
    return `${fixed.replace(/\.?0+$/, '')}kHz`
  }
  if (safe >= 10) {
    return `${Math.round(safe)}Hz`
  }
  return `${safe.toFixed(1).replace(/\.0$/, '')}Hz`
}

/**
 * 格式化悬浮 Tooltip 中的相对时间偏移（带 s / ms 单位）
 */
export function formatLatencyRelativeOffset(relTimeMs: number): string {
  if (!Number.isFinite(relTimeMs) || Math.abs(relTimeMs) < 0.05) return '0ms'
  if (Math.abs(relTimeMs) >= 1000) {
    return `${(relTimeMs / 1000).toFixed(2)}s`
  }
  return `${relTimeMs.toFixed(1)}ms`
}

/**
 * 计算回报率散点图在当前视口下的自适应网格、标准回报率参考线与双轴带单位刻度布局
 */
export function computeLatencyAxisTicks(params: {
  cssWidth: number
  cssHeight: number
  windowMs: number
  offsetXMs: number
  minHz: number
  maxHz: number
  endTimeMs?: number
}): LatencyScaleLayout {
  const { cssWidth, cssHeight, windowMs, offsetXMs, minHz, maxHz, endTimeMs } = params
  const w = Math.max(1, cssWidth)
  const h = Math.max(1, cssHeight)
  const safeWindowMs = Math.max(LATENCY_MIN_WINDOW_MS, Number.isFinite(windowMs) ? windowMs : 5000)
  const safeOffsetXMs = Number.isFinite(offsetXMs) ? offsetXMs : 0
  const safeMinHz = Number.isFinite(minHz) ? minHz : 0
  const safeMaxHz = Number.isFinite(maxHz) && maxHz > safeMinHz ? maxHz : safeMinHz + LATENCY_MIN_HZ_SPAN
  const rangeHz = safeMaxHz - safeMinHz

  const zones = computeLatencyAxisZones(w, h)
  const tEndRel = Number.isFinite(endTimeMs) ? (endTimeMs as number) : -safeOffsetXMs
  const tStartRel = tEndRel - safeWindowMs

  const xCoreSpanMs = (zones.xCoreSpanPx / w) * safeWindowMs
  const xMinTicks = Math.max(3, Math.min(6, Math.floor(zones.xCoreSpanPx / 150)))
  const xStepMs = selectLatencyNiceStep(xCoreSpanMs, xMinTicks, LATENCY_TIME_MANTISSAS)
  const xMinorStepMs = xStepMs / 2

  const yCoreSpanHz = (zones.yCoreSpanPx / h) * rangeHz
  const yMinTicks = Math.max(3, Math.min(5, Math.floor(zones.yCoreSpanPx / 100)))
  const yStepHz = selectLatencyNiceStep(yCoreSpanHz, yMinTicks, LATENCY_HZ_MANTISSAS)
  const yMinorStepHz = yStepHz / 2

  const maxAbsRelMs = Math.max(Math.abs(tStartRel), Math.abs(tEndRel))
  const useSeconds = xStepMs >= 100 || maxAbsRelMs >= 10000
  const maxAbsHz = Math.max(Math.abs(safeMinHz), Math.abs(safeMaxHz))
  const useKHz = yStepHz >= 1000 || (maxAbsHz >= 10000 && yStepHz >= 100)

  const toXPos = (relMs: number) => ((relMs - tStartRel) / safeWindowMs) * w
  const toYPos = (hz: number) => (1 - (hz - safeMinHz) / rangeHz) * h

  // X 轴网格线
  const xGridLines: LatencyGridLine[] = []
  const xGridStart = Math.floor(tStartRel / xMinorStepMs) - 1
  const xGridEnd = Math.ceil(tEndRel / xMinorStepMs) + 1
  if (xGridEnd - xGridStart <= MAX_GRID_LINES_PER_AXIS) {
    for (let idx = xGridStart; idx <= xGridEnd; idx++) {
      const value = idx * xMinorStepMs
      const pos = toXPos(value)
      if (pos < -1 || pos > w + 1) continue
      xGridLines.push({
        value,
        pos,
        isMajor: idx % 2 === 0,
        isReference: idx === 0
      })
    }
  }

  // Y 轴网格线（仅绘制非负频率）
  const yGridLines: LatencyGridLine[] = []
  const yGridStart = Math.max(0, Math.floor(safeMinHz / yMinorStepHz) - 1)
  const yGridEnd = Math.ceil(safeMaxHz / yMinorStepHz) + 1
  if (yGridEnd - yGridStart <= MAX_GRID_LINES_PER_AXIS) {
    for (let idx = yGridStart; idx <= yGridEnd; idx++) {
      const value = idx * yMinorStepHz
      const pos = toYPos(value)
      if (pos < -1 || pos > h + 1) continue
      yGridLines.push({
        value,
        pos,
        isMajor: idx % 2 === 0,
        isReference: idx % 2 === 0 && isStandardPollingRate(value, yStepHz)
      })
    }
  }

  // X 轴主刻度（左到右）
  const xCoreMin = zones.xPadLeft
  const xCoreMax = w - zones.xPadRight
  const xOuterMin = xCoreMin - zones.xFeather
  const xOuterMax = xCoreMax + zones.xFeather
  const tOuterMin = tStartRel + (xOuterMin / w) * safeWindowMs
  const tOuterMax = tStartRel + (xOuterMax / w) * safeWindowMs
  const xTickStart = Math.floor(tOuterMin / xStepMs) - 1
  const xTickEnd = Math.ceil(tOuterMax / xStepMs) + 1

  const xTicks: LatencyAxisTick[] = []
  if (xTickEnd - xTickStart <= MAX_GRID_LINES_PER_AXIS) {
    for (let idx = xTickStart; idx <= xTickEnd; idx++) {
      const value = idx * xStepMs
      const pos = toXPos(value)
      const alpha = computeEdgeAlpha(pos, xCoreMin, xCoreMax, zones.xFeather, zones.xFeather)
      if (alpha <= 0) continue
      xTicks.push({
        value,
        label: formatLatencyTimeTick(value, xStepMs, useSeconds),
        pos,
        alpha,
        isReference: idx === 0,
        inCore: pos >= xCoreMin - IN_CORE_EPSILON_PX && pos <= xCoreMax + IN_CORE_EPSILON_PX
      })
    }
  }

  // Y 轴主刻度（按屏幕从上到下 pos 升序、数值降序排列）
  const yCoreMin = zones.yPadTop
  const yCoreMax = h - zones.yPadBottom
  const yOuterMin = yCoreMin - zones.yFeatherTop
  const yOuterMax = yCoreMax + zones.yFeatherBottom
  const hzOuterHigh = safeMinHz + (1 - yOuterMin / h) * rangeHz
  const hzOuterLow = safeMinHz + (1 - yOuterMax / h) * rangeHz
  const yTickStart = Math.max(0, Math.floor(hzOuterLow / yStepHz) - 1)
  const yTickEnd = Math.ceil(hzOuterHigh / yStepHz) + 1

  const yTicks: LatencyAxisTick[] = []
  if (yTickEnd - yTickStart <= MAX_GRID_LINES_PER_AXIS) {
    for (let idx = yTickEnd; idx >= yTickStart; idx--) {
      const value = idx * yStepHz
      if (value < -yStepHz * 1e-6) continue
      const pos = toYPos(value)
      const alpha = computeEdgeAlpha(pos, yCoreMin, yCoreMax, zones.yFeatherTop, zones.yFeatherBottom)
      if (alpha <= 0) continue
      yTicks.push({
        value,
        label: formatLatencyHzTick(value, yStepHz, useKHz),
        pos,
        alpha,
        isReference: isStandardPollingRate(value, yStepHz),
        inCore: pos >= yCoreMin - IN_CORE_EPSILON_PX && pos <= yCoreMax + IN_CORE_EPSILON_PX
      })
    }
  }

  // 标准回报率水平参考线
  const referenceLines: LatencyReferenceLine[] = []
  for (let i = 0; i < STANDARD_POLLING_RATES_HZ.length; i++) {
    const hz = STANDARD_POLLING_RATES_HZ[i]
    if (hz < safeMinHz || hz > safeMaxHz) continue
    const pos = toYPos(hz)
    if (pos < -2 || pos > h + 2) continue
    referenceLines.push({
      hz,
      pos,
      label: hz >= 1000 && useKHz ? `${hz / 1000}kHz` : `${hz}Hz`
    })
  }

  return {
    xStepMs,
    xMinorStepMs,
    yStepHz,
    yMinorStepHz,
    useSeconds,
    useKHz,
    zones,
    xGridLines,
    yGridLines,
    xTicks,
    yTicks,
    referenceLines,
    zeroTimeX: toXPos(0)
  }
}

export function createLatencyViewportState(
  defaultWindowMs = 5000,
  defaultMinHz = LATENCY_DEFAULT_MIN_HZ,
  defaultMaxHz = LATENCY_DEFAULT_MAX_HZ
): LatencyViewportState {
  const safeWin = clamp(
    Number.isFinite(defaultWindowMs) ? defaultWindowMs : 5000,
    LATENCY_MIN_WINDOW_MS,
    LATENCY_MAX_WINDOW_MS
  )
  const safeMin = Number.isFinite(defaultMinHz) ? Math.max(0, defaultMinHz) : LATENCY_DEFAULT_MIN_HZ
  const safeMax = Number.isFinite(defaultMaxHz) && defaultMaxHz > safeMin
    ? defaultMaxHz
    : safeMin + LATENCY_DEFAULT_MAX_HZ
  return {
    windowMs: safeWin,
    offsetXMs: 0,
    minHz: safeMin,
    maxHz: safeMax,
    dotSize: LATENCY_DEFAULT_DOT_SIZE,
    targetWindowMs: safeWin,
    targetOffsetXMs: 0,
    targetMinHz: safeMin,
    targetMaxHz: safeMax,
    targetDotSize: LATENCY_DEFAULT_DOT_SIZE,
    isAutoHz: true,
    animating: false,
    anchorXActive: false,
    anchorXRatio: 1,
    anchorRelTimeMs: 0,
    anchorYActive: false,
    anchorYRatio: 0.5,
    anchorHz: (safeMin + safeMax) / 2
  }
}

/**
 * 以光标位置对应相对时间为锚点进行 X 轴（时间窗口）平滑缩放
 */
export function applyLatencyWheelX(
  state: LatencyViewportState,
  params: {
    deltaY: number
    cursorX: number
    cssWidth: number
    defaultWindowMs: number
    immediate?: boolean
  }
): void {
  const { deltaY, cursorX, cssWidth, defaultWindowMs, immediate = false } = params
  const w = Math.max(1, cssWidth)
  const clampedDelta = clamp(deltaY, -180, 180)
  const factor = Math.pow(1.16, clampedDelta / 100)

  const ratioFromRight = clamp(1 - cursorX / w, 0, 1)
  const anchorRelTimeMs = -state.offsetXMs - ratioFromRight * state.windowMs

  let nextTargetWindow = clamp(
    state.targetWindowMs * factor,
    LATENCY_MIN_WINDOW_MS,
    LATENCY_MAX_WINDOW_MS
  )

  const safeDefault = clamp(defaultWindowMs, LATENCY_MIN_WINDOW_MS, LATENCY_MAX_WINDOW_MS)
  if (
    state.targetWindowMs < safeDefault * 0.98 &&
    nextTargetWindow >= safeDefault * 0.98 &&
    nextTargetWindow <= safeDefault * 1.12
  ) {
    nextTargetWindow = safeDefault
  }

  let targetOffsetXMs = -(anchorRelTimeMs + ratioFromRight * nextTargetWindow)
  let anchorXActive = true
  if (
    Math.abs(nextTargetWindow - safeDefault) < 1e-6 &&
    Math.abs(targetOffsetXMs) < safeDefault * 0.03
  ) {
    targetOffsetXMs = 0
    anchorXActive = false
  }

  state.targetWindowMs = nextTargetWindow
  state.targetOffsetXMs = targetOffsetXMs

  if (immediate) {
    state.windowMs = nextTargetWindow
    state.offsetXMs = targetOffsetXMs
    state.anchorXActive = false
    state.animating =
      state.anchorYActive ||
      Math.abs(state.targetDotSize - state.dotSize) > 1e-3
  } else {
    state.anchorXActive = anchorXActive
    state.anchorXRatio = ratioFromRight
    state.anchorRelTimeMs = anchorRelTimeMs
    state.animating = true
  }
}

/**
 * 以光标位置对应频率为锚点进行 Y 轴（Hz）平滑缩放
 */
export function applyLatencyWheelY(
  state: LatencyViewportState,
  params: {
    deltaY: number
    cursorY: number
    cssHeight: number
    immediate?: boolean
  }
): void {
  const { deltaY, cursorY, cssHeight, immediate = false } = params
  const h = Math.max(1, cssHeight)
  const clampedDelta = clamp(deltaY, -180, 180)
  const factor = Math.pow(1.16, clampedDelta / 100)

  state.isAutoHz = false
  const ratioFromBottom = clamp(1 - cursorY / h, 0, 1)
  const currentSpan = Math.max(LATENCY_MIN_HZ_SPAN, state.maxHz - state.minHz)
  const anchorHz = state.minHz + ratioFromBottom * currentSpan

  const targetSpanBase = Math.max(LATENCY_MIN_HZ_SPAN, state.targetMaxHz - state.targetMinHz)
  const nextTargetSpan = clamp(targetSpanBase * factor, LATENCY_MIN_HZ_SPAN, LATENCY_MAX_HZ_SPAN)

  const targetMinHz = anchorHz - ratioFromBottom * nextTargetSpan
  const targetMaxHz = targetMinHz + nextTargetSpan

  state.targetMinHz = targetMinHz
  state.targetMaxHz = targetMaxHz

  if (immediate) {
    state.minHz = targetMinHz
    state.maxHz = targetMaxHz
    state.anchorYActive = false
    state.animating =
      state.anchorXActive ||
      Math.abs(state.targetDotSize - state.dotSize) > 1e-3
  } else {
    state.anchorYActive = true
    state.anchorYRatio = ratioFromBottom
    state.anchorHz = anchorHz
    state.animating = true
  }
}

/**
 * 滚轮平滑调整散点尺寸（Ctrl + Scroll）
 */
export function applyLatencyDotSizeWheel(
  state: LatencyViewportState,
  params: {
    deltaY: number
    immediate?: boolean
  }
): void {
  const { deltaY, immediate = false } = params
  const factor = deltaY > 0 ? 0.9 : 1.1
  const nextDot = clamp(state.targetDotSize * factor, LATENCY_MIN_DOT_SIZE, LATENCY_MAX_DOT_SIZE)
  state.targetDotSize = nextDot
  if (immediate) {
    state.dotSize = nextDot
  } else {
    state.animating = true
  }
}

/**
 * 1:1 响应指针拖拽平移时间与频率范围，同时冻结当前 X/Y 缩放动画
 */
export function applyLatencyPan(
  state: LatencyViewportState,
  params: {
    dxCss: number
    dyCss: number
    cssWidth: number
    cssHeight: number
  }
): void {
  const { dxCss, dyCss, cssWidth, cssHeight } = params
  const w = Math.max(1, cssWidth)
  const h = Math.max(1, cssHeight)

  const msPerPx = state.windowMs / w
  const hzPerPx = Math.max(LATENCY_MIN_HZ_SPAN, state.maxHz - state.minHz) / h

  state.isAutoHz = false
  state.offsetXMs += dxCss * msPerPx
  state.minHz += dyCss * hzPerPx
  state.maxHz += dyCss * hzPerPx

  state.targetWindowMs = state.windowMs
  state.targetOffsetXMs = state.offsetXMs
  state.targetMinHz = state.minHz
  state.targetMaxHz = state.maxHz
  state.anchorXActive = false
  state.anchorYActive = false
  state.animating = Math.abs(state.targetDotSize - state.dotSize) > 1e-3
}

/**
 * 平滑重置或立即恢复视图到默认时间窗口与自动频率缩放模式
 */
export function applyLatencyResetView(
  state: LatencyViewportState,
  params: {
    defaultWindowMs: number
    immediate?: boolean
  }
): void {
  const safeDefault = clamp(
    Number.isFinite(params.defaultWindowMs) ? params.defaultWindowMs : 5000,
    LATENCY_MIN_WINDOW_MS,
    LATENCY_MAX_WINDOW_MS
  )
  const immediate = params.immediate === true

  state.targetWindowMs = safeDefault
  state.targetOffsetXMs = 0
  state.targetDotSize = LATENCY_DEFAULT_DOT_SIZE
  state.isAutoHz = true
  state.anchorXActive = false
  state.anchorYActive = false

  if (immediate) {
    state.windowMs = safeDefault
    state.offsetXMs = 0
    state.dotSize = LATENCY_DEFAULT_DOT_SIZE
    state.animating = false
  } else {
    state.animating = true
  }
}

/**
 * 帧率无关的对数空间指数缓动步进，返回本帧是否有视口参数更新
 */
export function stepLatencyViewport(
  state: LatencyViewportState,
  params: { dtMs: number }
): boolean {
  if (!state.animating) return false

  const clampedDt = clamp(params.dtMs, 0, 50)
  const hasAnchor = state.anchorXActive || state.anchorYActive
  const tauMs = hasAnchor ? 55 : 85
  const alpha = clampedDt > 0 ? 1 - Math.exp(-clampedDt / tauMs) : 0

  // X 轴时间窗口（对数空间插值）
  const curLogWin = Math.log(Math.max(LATENCY_MIN_WINDOW_MS, state.windowMs))
  const tgtLogWin = Math.log(Math.max(LATENCY_MIN_WINDOW_MS, state.targetWindowMs))
  const nextLogWin = curLogWin + (tgtLogWin - curLogWin) * alpha
  const nextWindowMs = Math.exp(nextLogWin)

  let nextOffsetXMs: number
  if (state.anchorXActive) {
    nextOffsetXMs = -(state.anchorRelTimeMs + state.anchorXRatio * nextWindowMs)
  } else {
    nextOffsetXMs = state.offsetXMs + (state.targetOffsetXMs - state.offsetXMs) * alpha
  }

  // Y 轴频率范围（仅在非自动高度模式下由视口控制器接管缓动）
  let nextMinHz = state.minHz
  let nextMaxHz = state.maxHz
  let yDone = true
  if (!state.isAutoHz) {
    const curSpan = Math.max(LATENCY_MIN_HZ_SPAN, state.maxHz - state.minHz)
    const tgtSpan = Math.max(LATENCY_MIN_HZ_SPAN, state.targetMaxHz - state.targetMinHz)
    const curLogSpan = Math.log(curSpan)
    const tgtLogSpan = Math.log(tgtSpan)
    const nextLogSpan = curLogSpan + (tgtLogSpan - curLogSpan) * alpha
    const nextSpan = Math.exp(nextLogSpan)

    if (state.anchorYActive) {
      nextMinHz = state.anchorHz - state.anchorYRatio * nextSpan
      nextMaxHz = nextMinHz + nextSpan
    } else {
      nextMinHz = state.minHz + (state.targetMinHz - state.minHz) * alpha
      nextMaxHz = nextMinHz + nextSpan
    }

    yDone =
      Math.abs(tgtLogSpan - nextLogSpan) < 5e-4 &&
      Math.abs(state.targetMinHz - nextMinHz) < 0.25 &&
      Math.abs(state.targetMaxHz - nextMaxHz) < 0.25
  }

  // 散点大小平滑过渡
  const nextDotSize = state.dotSize + (state.targetDotSize - state.dotSize) * alpha
  const dotDone = Math.abs(state.targetDotSize - nextDotSize) < 1e-3

  const xDone =
    Math.abs(tgtLogWin - nextLogWin) < 5e-4 &&
    Math.abs(state.targetOffsetXMs - nextOffsetXMs) < 0.15

  if (xDone && yDone && dotDone) {
    state.windowMs = state.targetWindowMs
    state.offsetXMs = state.targetOffsetXMs
    state.dotSize = state.targetDotSize
    if (!state.isAutoHz) {
      state.minHz = state.targetMinHz
      state.maxHz = state.targetMaxHz
    }
    state.animating = false
    state.anchorXActive = false
    state.anchorYActive = false
  } else {
    state.windowMs = nextWindowMs
    state.offsetXMs = nextOffsetXMs
    state.dotSize = nextDotSize
    if (!state.isAutoHz) {
      state.minHz = nextMinHz
      state.maxHz = nextMaxHz
    }
  }

  return true
}
