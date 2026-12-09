import type { StickPoint } from '../types/ipc'
import {
  AxisStepTransitionFilter,
  SlidingStepCounter,
  estimateEffectiveStepFromCounts,
  isNormalizedBoundaryValue,
  isRawBoundaryValue,
  stepToFullRangeBitDepth,
  type AxisRawBounds,
} from './resolutionStepStats.ts'

export type StickStepSide = 'left' | 'right'
export type StickStepAxisMode = 'xy' | 'x' | 'y'
export type StickStepSourceMode = 'auto' | 'raw' | 'norm'

export interface StickStepOverlayOptions {
  readonly stick: StickStepSide
  readonly axis: StickStepAxisMode
  readonly timeWindowSec: number
  readonly topCount: number
  readonly source: StickStepSourceMode
  readonly showBits: boolean
  readonly showCount: boolean
  readonly showUnique: boolean
  readonly showRibbon: boolean
  readonly showHeader: boolean
  readonly showFooter: boolean
  readonly holdLast: boolean
  readonly transparentBg: boolean
  readonly percentDecimals: number
  readonly robustGcd: boolean
  readonly mergeAdjacent: boolean
  readonly filterBoundary: boolean
  readonly filterJitter: boolean
}

export interface StickAxisBoundsPair {
  readonly x?: AxisRawBounds | null
  readonly y?: AxisRawBounds | null
}

export interface StickStepDisplayBucket {
  readonly rank: number
  readonly step: number
  readonly stepLabel: string
  readonly count: number
  readonly ratio: number
  readonly percentLabel: string
  readonly bitDepth: number | null
  readonly bitDepthLabel: string
}

export interface StickStepWindowSnapshot {
  readonly activeSource: 'raw' | 'norm'
  readonly totalCount: number
  readonly uniqueStepCount: number
  readonly minStep: number
  readonly effectiveStep: number
  readonly effectiveBitDepth: number | null
  readonly topBuckets: StickStepDisplayBucket[]
  readonly otherCount: number
  readonly otherRatio: number
  readonly otherStepCount: number
  readonly isHolding: boolean
}

const DEFAULT_TIME_WINDOW_SEC = 5
const MIN_TIME_WINDOW_SEC = 1
const MAX_TIME_WINDOW_SEC = 30

const DEFAULT_TOP_COUNT = 3
const MIN_TOP_COUNT = 2
const MAX_TOP_COUNT = 5

const DEFAULT_PERCENT_DECIMALS = 1
const MIN_PERCENT_DECIMALS = 0
const MAX_PERCENT_DECIMALS = 2

const NORMALIZED_STEP_EPSILON = 0.000001
const NORMALIZED_BUCKET_PRECISION = 6

function clampNumber(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

function parseFinitePositive(raw: string | null): number | null {
  if (!raw) return null
  const num = Number(raw)
  return Number.isFinite(num) && num > 0 ? num : null
}

function parseFiniteNonNegativeInt(raw: string | null): number | null {
  if (raw === null || raw.trim() === '') return null
  const num = Number(raw)
  return Number.isFinite(num) && num >= 0 ? Math.round(num) : null
}

function parseBooleanFlag(raw: string | null, defaultValue: boolean): boolean {
  if (raw === null) return defaultValue
  const normalized = raw.trim().toLowerCase()
  if (normalized === '0' || normalized === 'false' || normalized === 'off' || normalized === 'no') {
    return false
  }
  if (normalized === '1' || normalized === 'true' || normalized === 'on' || normalized === 'yes' || normalized === '') {
    return true
  }
  return defaultValue
}

/**
 * 从 URL hash（如 #stick-step-overlay?r&axis=x&window=5&top=3&bg=0&gcd=1&dejitter=1）解析摇杆步进统计覆盖层参数。
 */
export function resolveStickStepOverlayOptions(href: string): StickStepOverlayOptions {
  const url = new URL(href)
  const hashQueryIndex = url.hash.indexOf('?')
  const hashQuery = hashQueryIndex >= 0 ? url.hash.slice(hashQueryIndex + 1) : ''
  const params = new URLSearchParams(hashQuery)

  // 摇杆与单轴快捷参数：支持 ?lx / ?ly / ?rx / ?ry 以及 ?l / ?r + ?axis=xy|x|y
  let stick: StickStepSide = 'left'
  let axis: StickStepAxisMode = 'xy'

  if (params.has('lx')) {
    stick = 'left'
    axis = 'x'
  } else if (params.has('ly')) {
    stick = 'left'
    axis = 'y'
  } else if (params.has('rx')) {
    stick = 'right'
    axis = 'x'
  } else if (params.has('ry')) {
    stick = 'right'
    axis = 'y'
  } else {
    const stickRaw = (params.get('stick') || '').trim().toLowerCase()
    if (stickRaw === 'r' || stickRaw === 'right' || params.has('r')) {
      stick = 'right'
    } else if (stickRaw === 'l' || stickRaw === 'left' || params.has('l')) {
      stick = 'left'
    }
  }

  const axisRaw = (params.get('axis') || params.get('axes') || '').trim().toLowerCase()
  if (axisRaw === 'lx') {
    stick = 'left'
    axis = 'x'
  } else if (axisRaw === 'ly') {
    stick = 'left'
    axis = 'y'
  } else if (axisRaw === 'rx') {
    stick = 'right'
    axis = 'x'
  } else if (axisRaw === 'ry') {
    stick = 'right'
    axis = 'y'
  } else if (axisRaw === 'x' || axisRaw === 'y' || axisRaw === 'xy') {
    axis = axisRaw
  }

  const windowRaw = parseFinitePositive(params.get('window') ?? params.get('w'))
  const timeWindowSec = windowRaw !== null
    ? clampNumber(windowRaw, MIN_TIME_WINDOW_SEC, MAX_TIME_WINDOW_SEC)
    : DEFAULT_TIME_WINDOW_SEC

  const topRaw = parseFinitePositive(params.get('top') ?? params.get('limit'))
  const topCount = topRaw !== null
    ? Math.round(clampNumber(topRaw, MIN_TOP_COUNT, MAX_TOP_COUNT))
    : DEFAULT_TOP_COUNT

  const sourceRaw = (params.get('source') ?? params.get('mode') ?? 'auto').trim().toLowerCase()
  let source: StickStepSourceMode = 'auto'
  if (sourceRaw === 'raw') source = 'raw'
  else if (sourceRaw === 'norm' || sourceRaw === 'normalized') source = 'norm'

  const decimalsRaw = parseFiniteNonNegativeInt(params.get('decimals'))
  const percentDecimals = decimalsRaw !== null
    ? clampNumber(decimalsRaw, MIN_PERCENT_DECIMALS, MAX_PERCENT_DECIMALS)
    : DEFAULT_PERCENT_DECIMALS

  const bgRaw = (params.get('bg') || '').trim().toLowerCase()
  const transparentBg = bgRaw === '0' || bgRaw === 'transparent' || bgRaw === 'none' || bgRaw === 'false'

  return {
    stick,
    axis,
    timeWindowSec,
    topCount,
    source,
    showBits: parseBooleanFlag(params.get('bits'), false),
    showCount: parseBooleanFlag(params.get('count'), true),
    showUnique: parseBooleanFlag(params.get('unique') ?? params.get('types'), false),
    showRibbon: parseBooleanFlag(params.get('bar') ?? params.get('ribbon'), true),
    showHeader: parseBooleanFlag(params.get('header') ?? params.get('hud'), true),
    showFooter: parseBooleanFlag(params.get('footer'), false),
    holdLast: parseBooleanFlag(params.get('hold'), false),
    transparentBg,
    percentDecimals,
    robustGcd: parseBooleanFlag(params.get('gcd'), false),
    mergeAdjacent: parseBooleanFlag(params.get('merge'), false),
    filterBoundary: parseBooleanFlag(params.get('clip') ?? params.get('boundary'), false),
    filterJitter: parseBooleanFlag(params.get('dejitter') ?? params.get('jitter'), false),
  }
}

export function formatStickStepValue(step: number, isRaw: boolean): string {
  if (!Number.isFinite(step) || step <= 0) return '--'
  if (isRaw) return String(Math.round(step))
  if (step >= 0.01) return step.toFixed(4)
  if (step >= 0.0005) return step.toFixed(5)
  return step.toFixed(6)
}

export function formatStickStepPercent(ratio: number, decimals = DEFAULT_PERCENT_DECIMALS): string {
  if (!Number.isFinite(ratio) || ratio < 0) return '0%'
  const pct = clampNumber(ratio * 100, 0, 100)
  const safeDecimals = clampNumber(Math.round(decimals), MIN_PERCENT_DECIMALS, MAX_PERCENT_DECIMALS)
  return `${pct.toFixed(safeDecimals)}%`
}

export function formatStickStepBitDepth(bits: number | null): string {
  if (bits === null || !Number.isFinite(bits)) return '--'
  return `${bits.toFixed(1)}b`
}

export function formatStickStepWindowLabel(windowSec: number): string {
  if (!Number.isFinite(windowSec) || windowSec <= 0) return '5s'
  return Number.isInteger(windowSec) ? `${windowSec}s` : `${windowSec.toFixed(1)}s`
}

export function formatStickStepBadge(stick: StickStepSide, axis: StickStepAxisMode): string {
  const stickLabel = stick === 'right' ? 'RS' : 'LS'
  if (axis === 'x') return `${stickLabel} / X`
  if (axis === 'y') return `${stickLabel} / Y`
  return `${stickLabel} / XY`
}

interface RawStepCount {
  step: number
  count: number
}

function isHigherPriorityBucket(candidate: RawStepCount, existing: RawStepCount): boolean {
  return candidate.count > existing.count ||
    (candidate.count === existing.count && candidate.step < existing.step)
}

function insertTopBucket(
  topList: RawStepCount[],
  step: number,
  count: number,
  limit: number,
): void {
  const entry: RawStepCount = { step, count }
  if (topList.length < limit) {
    topList.push(entry)
  } else if (isHigherPriorityBucket(entry, topList[limit - 1])) {
    topList[limit - 1] = entry
  } else {
    return
  }

  let idx = topList.length - 1
  while (idx > 0 && isHigherPriorityBucket(topList[idx], topList[idx - 1])) {
    const tmp = topList[idx - 1]
    topList[idx - 1] = topList[idx]
    topList[idx] = tmp
    idx--
  }
}

export function createEmptyStickStepSnapshot(source: 'raw' | 'norm' = 'raw'): StickStepWindowSnapshot {
  return {
    activeSource: source,
    totalCount: 0,
    uniqueStepCount: 0,
    minStep: Infinity,
    effectiveStep: Infinity,
    effectiveBitDepth: null,
    topBuckets: [],
    otherCount: 0,
    otherRatio: 0,
    otherStepCount: 0,
    isHolding: false,
  }
}

export class StickStepWindowTracker {
  private readonly options: StickStepOverlayOptions
  private readonly rawCounter = new SlidingStepCounter(0)
  private readonly normCounter = new SlidingStepCounter(NORMALIZED_BUCKET_PRECISION)
  private readonly normFilterX = new AxisStepTransitionFilter(NORMALIZED_STEP_EPSILON)
  private readonly normFilterY = new AxisStepTransitionFilter(NORMALIZED_STEP_EPSILON)
  private readonly rawFilterX = new AxisStepTransitionFilter(0)
  private readonly rawFilterY = new AxisStepTransitionFilter(0)
  private lastBatchPerfMs = 0
  private lastNonEmptySnapshot: StickStepWindowSnapshot | null = null

  constructor(options: StickStepOverlayOptions) {
    this.options = options
  }

  reset(): void {
    this.rawCounter.clear()
    this.normCounter.clear()
    this.normFilterX.reset()
    this.normFilterY.reset()
    this.rawFilterX.reset()
    this.rawFilterY.reset()
    this.lastBatchPerfMs = 0
    this.lastNonEmptySnapshot = null
  }

  pushBatch(
    batch: readonly StickPoint[],
    nowMs: number,
    axisBounds?: StickAxisBoundsPair | null,
  ): void {
    if (!batch || batch.length === 0) return

    const len = batch.length
    const spanMs = this.lastBatchPerfMs > 0
      ? clampNumber(nowMs - this.lastBatchPerfMs, 1, 32)
      : 8
    const startMs = nowMs - spanMs

    // 若批内携带单调硬件微秒时间戳，则以批尾对齐 nowMs 保留精确点间间隔，否则按批次间隔线性摊派
    const firstHwT = batch[0].t
    const lastHwT = batch[len - 1].t
    const useHwOffsets = len > 1 && firstHwT > 0 && lastHwT >= firstHwT && (lastHwT - firstHwT) <= 1_000_000

    const trackX = this.options.axis === 'xy' || this.options.axis === 'x'
    const trackY = this.options.axis === 'xy' || this.options.axis === 'y'
    const filterOptions = {
      filterBoundary: this.options.filterBoundary,
      filterJitter: this.options.filterJitter,
    }
    const rawBoundsX = axisBounds?.x ?? null
    const rawBoundsY = axisBounds?.y ?? null

    for (let i = 0; i < len; i++) {
      const p = batch[i]
      const tMs = useHwOffsets && p.t > 0
        ? nowMs - (lastHwT - p.t) / 1000
        : startMs + spanMs * (len === 1 ? 1 : (i + 1) / len)

      if (trackX) {
        const normBoundaryX = Number.isFinite(p.x) ? isNormalizedBoundaryValue(p.x) : false
        if (Number.isFinite(p.x)) {
          const dx = this.normFilterX.push(p.x, normBoundaryX, filterOptions)
          if (dx !== null) {
            this.normCounter.push(tMs, dx)
          }
        }

        if (typeof p.rawX === 'number' && Number.isFinite(p.rawX)) {
          const rawBoundaryX = isRawBoundaryValue(p.rawX, rawBoundsX) || normBoundaryX
          const rawDx = this.rawFilterX.push(p.rawX, rawBoundaryX, filterOptions)
          if (rawDx !== null) {
            this.rawCounter.push(tMs, rawDx)
          }
        }
      }

      if (trackY) {
        const normBoundaryY = Number.isFinite(p.y) ? isNormalizedBoundaryValue(p.y) : false
        if (Number.isFinite(p.y)) {
          const dy = this.normFilterY.push(p.y, normBoundaryY, filterOptions)
          if (dy !== null) {
            this.normCounter.push(tMs, dy)
          }
        }

        if (typeof p.rawY === 'number' && Number.isFinite(p.rawY)) {
          const rawBoundaryY = isRawBoundaryValue(p.rawY, rawBoundsY) || normBoundaryY
          const rawDy = this.rawFilterY.push(p.rawY, rawBoundaryY, filterOptions)
          if (rawDy !== null) {
            this.rawCounter.push(tMs, rawDy)
          }
        }
      }
    }

    this.lastBatchPerfMs = nowMs
  }

  getSnapshot(nowMs: number, rawValueCount: number | null = null): StickStepWindowSnapshot {
    const windowMs = this.options.timeWindowSec * 1000
    const cutoffTimeMs = nowMs - windowMs
    this.rawCounter.prune(cutoffTimeMs)
    this.normCounter.prune(cutoffTimeMs)

    const rawCounts = this.rawCounter.getCounts()
    const normCounts = this.normCounter.getCounts()

    let useRaw = false
    if (this.options.source === 'raw') {
      useRaw = true
    } else if (this.options.source === 'norm') {
      useRaw = false
    } else {
      useRaw = rawCounts.size > 0
    }

    const activeSource: 'raw' | 'norm' = useRaw ? 'raw' : 'norm'
    const counts = useRaw ? rawCounts : normCounts
    // O(1) 读取窗口内当前活跃的不同步进种数（过期桶在 prune 中已自动 delete）
    const uniqueStepCount = counts.size

    if (uniqueStepCount === 0) {
      if (this.options.holdLast && this.lastNonEmptySnapshot) {
        return {
          ...this.lastNonEmptySnapshot,
          isHolding: true,
        }
      }
      return createEmptyStickStepSnapshot(activeSource)
    }

    // 单趟 O(U) 扫描统计总次数、最小步进与 Top K 频次桶，避免高频窗口下全量 sort 带来的数组分配
    let totalCount = 0
    let minStep = Infinity
    const topLimit = this.options.topCount
    const topRaw: RawStepCount[] = []

    for (const [step, count] of counts) {
      totalCount += count
      if (step < minStep) minStep = step
      insertTopBucket(topRaw, step, count, topLimit)
    }

    // 与 resolutionStepStats 一致的有效步进判定：启用稳健 GCD 或相邻合并时复用共享算法，否则走 O(1) 快路径
    let effectiveStep: number
    if (this.options.robustGcd || this.options.mergeAdjacent) {
      effectiveStep = estimateEffectiveStepFromCounts(counts, {
        isRawStep: useRaw,
        robustGcd: this.options.robustGcd,
        mergeAdjacent: this.options.mergeAdjacent,
      })
    } else {
      const effectiveThreshold = Math.max(3, Math.ceil(totalCount * 0.01))
      effectiveStep = topRaw[0]?.step ?? Infinity
      for (let i = 0; i < topRaw.length; i++) {
        if (topRaw[i].count >= effectiveThreshold) {
          effectiveStep = topRaw[i].step
          break
        }
      }
    }

    const bitDepthOptions = useRaw
      ? { isRawStep: true, rawValueCount: rawValueCount ?? undefined }
      : { isRawStep: false }

    const topBuckets: StickStepDisplayBucket[] = topRaw.map((bucket, idx) => {
      const ratio = totalCount > 0 ? bucket.count / totalCount : 0
      const bits = stepToFullRangeBitDepth(bucket.step, bitDepthOptions)
      return {
        rank: idx + 1,
        step: bucket.step,
        stepLabel: formatStickStepValue(bucket.step, useRaw),
        count: bucket.count,
        ratio,
        percentLabel: formatStickStepPercent(ratio, this.options.percentDecimals),
        bitDepth: bits,
        bitDepthLabel: formatStickStepBitDepth(bits),
      }
    })

    const shownCount = topBuckets.reduce((sum, item) => sum + item.count, 0)
    const otherCount = Math.max(0, totalCount - shownCount)
    const otherRatio = totalCount > 0 ? otherCount / totalCount : 0
    const otherStepCount = Math.max(0, uniqueStepCount - topBuckets.length)
    const effectiveBitDepth = stepToFullRangeBitDepth(effectiveStep, bitDepthOptions)

    const snapshot: StickStepWindowSnapshot = {
      activeSource,
      totalCount,
      uniqueStepCount,
      minStep,
      effectiveStep,
      effectiveBitDepth,
      topBuckets,
      otherCount,
      otherRatio,
      otherStepCount,
      isHolding: false,
    }

    this.lastNonEmptySnapshot = snapshot
    return snapshot
  }
}
