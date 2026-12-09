export interface StepFrequencyBucket {
  step: number
  count: number
  ratio: number
  usedInEstimate: boolean
}

export interface StepFrequencyEvent {
  t: number
  step: number
}

export interface StepFrequencySummary {
  minStep: number
  effectiveStep: number
  weightedEffectiveStep: number
  totalCount: number
  candidateCount: number
  topBuckets: StepFrequencyBucket[]
}

export interface StepAlgorithmOptions {
  robustGcd?: boolean
  mergeAdjacent?: boolean
  filterBoundary?: boolean
  filterJitter?: boolean
}

export interface AxisRawBounds {
  min: number
  max: number
}

export interface SummarizeStepFrequencyOptions {
  minOccurrences?: number
  minShare?: number
  candidateLimit?: number
  topBucketCount?: number
  isRawStep?: boolean
  robustGcd?: boolean
  mergeAdjacent?: boolean
}

export interface EstimateEffectiveStepOptions {
  minOccurrences?: number
  minShare?: number
  isRawStep?: boolean
  robustGcd?: boolean
  mergeAdjacent?: boolean
}

interface StepToFullRangeBitDepthOptions {
  isRawStep?: boolean
  fullRange?: number
  normalizedRange?: number
  rawValueCount?: number
}

const DEFAULT_PRECISION = 6
const DEFAULT_MIN_OCCURRENCES = 3
const DEFAULT_MIN_SHARE = 0.01
const DEFAULT_CANDIDATE_LIMIT = 3
const DEFAULT_TOP_BUCKET_COUNT = 5
const DEFAULT_SIGNED_16BIT_FULL_RANGE = 65535
const DEFAULT_NORMALIZED_AXIS_RANGE = 2

const DEFAULT_NORMALIZED_BOUNDARY_THRESHOLD = 0.998
const DEFAULT_RING_BUFFER_CAPACITY = 2048
const MIN_RING_BUFFER_CAPACITY = 64

// 相邻映射桶合并阈值：原始整数要求基础值 >= 8（避免把 1/2/3/4 误合并），归一化要求相对差 <= 2.5%
const RAW_ADJACENT_MERGE_MIN_STEP = 8
const RAW_ADJACENT_MERGE_MAX_DELTA = 1
const NORM_ADJACENT_MERGE_MAX_REL_DIFF = 0.025

// 稳健 GCD 底座估算参数
const ROBUST_GCD_MIN_COVERAGE = 0.8
const ROBUST_GCD_MAX_REL_ERROR = 0.035
const ROBUST_GCD_MAX_BASE_FRACTION_ERROR = 0.25
const ROBUST_GCD_RAW_ABS_TOL_MIN_STEP = 8
const ROBUST_GCD_TOP_PAIRWISE_LIMIT = 6
const ROBUST_GCD_DIVISORS = [2, 3, 4] as const

type StepCountBucket = Pick<StepFrequencyBucket, 'step' | 'count'>

interface StepCluster {
  step: number
  count: number
  memberSteps: number[]
}

function compareBucketsByFrequency(left: StepCountBucket, right: StepCountBucket): number {
  return right.count - left.count || left.step - right.step
}

function nextPowerOfTwo(value: number): number {
  let cap = MIN_RING_BUFFER_CAPACITY
  const target = Math.max(MIN_RING_BUFFER_CAPACITY, Math.floor(value))
  while (cap < target) {
    cap *= 2
  }
  return cap
}

export function createEmptyStepFrequencySummary(): StepFrequencySummary {
  return {
    minStep: Infinity,
    effectiveStep: Infinity,
    weightedEffectiveStep: Infinity,
    totalCount: 0,
    candidateCount: 0,
    topBuckets: [],
  }
}

export function bucketStepValue(step: number, precision = DEFAULT_PRECISION): number {
  if (!Number.isFinite(step) || step <= 0) return NaN
  const factor = 10 ** precision
  return Math.round(step * factor) / factor
}

export function isNormalizedBoundaryValue(
  value: number,
  threshold = DEFAULT_NORMALIZED_BOUNDARY_THRESHOLD,
): boolean {
  return !Number.isFinite(value) || Math.abs(value) >= threshold
}

export function isRawBoundaryValue(
  value: number,
  bounds?: AxisRawBounds | null,
): boolean {
  if (!Number.isFinite(value)) return true
  if (!bounds || !Number.isFinite(bounds.min) || !Number.isFinite(bounds.max) || bounds.max <= bounds.min) {
    return false
  }
  return value <= bounds.min || value >= bounds.max
}

/**
 * 单轴步进跳变过滤器（零堆分配、O(1)）：
 * - 可选过滤触及边界饱和区的截断残差步进（起点或终点在边界即丢弃）
 * - 可选过滤往复微抖（仅在连续同方向移动时输出步进，零帧不重置方向）
 */
export class AxisStepTransitionFilter {
  private lastValue: number | null = null
  private lastBoundary = false
  private lastDir: -1 | 0 | 1 = 0
  private readonly epsilon: number

  constructor(epsilon = 0) {
    this.epsilon = epsilon
  }

  reset(): void {
    this.lastValue = null
    this.lastBoundary = false
    this.lastDir = 0
  }

  push(
    value: number,
    isBoundary: boolean,
    options?: Pick<StepAlgorithmOptions, 'filterBoundary' | 'filterJitter'>,
  ): number | null {
    if (!Number.isFinite(value)) return null

    if (this.lastValue === null) {
      this.lastValue = value
      this.lastBoundary = isBoundary
      this.lastDir = 0
      return null
    }

    const signedDelta = value - this.lastValue
    const absDelta = Math.abs(signedDelta)
    const touchesBoundary = this.lastBoundary || isBoundary

    this.lastValue = value
    this.lastBoundary = isBoundary

    if (absDelta <= this.epsilon) {
      return null
    }

    const dir: -1 | 1 = signedDelta > 0 ? 1 : -1
    const prevDir = this.lastDir
    this.lastDir = dir

    if (options?.filterBoundary && touchesBoundary) {
      return null
    }
    if (options?.filterJitter && prevDir !== dir) {
      return null
    }

    return absDelta
  }
}

/**
 * 基于双 Float64Array 环形缓冲的增量滑动窗口步进计数器：
 * - 热路径零 JS 对象分配，消除 8KHz 长窗口下的 GC 抖动
 * - 支持双游标（活跃窗口游标 activeOffset + 最大保留游标 retainHead）：
 *   平时 O(1) 均摊入队与过期淘汰，切换子窗口时长时按需二分重定位一次
 */
export class SlidingStepCounter {
  private times: Float64Array
  private steps: Float64Array
  private capacity: number
  private mask: number
  private retainHead = 0
  private retainSize = 0
  private activeOffset = 0
  private readonly counts = new Map<number, number>()
  private readonly precision: number
  private readonly initialCapacity: number

  constructor(precision: number, initialCapacity = DEFAULT_RING_BUFFER_CAPACITY) {
    this.precision = precision
    this.initialCapacity = nextPowerOfTwo(initialCapacity)
    this.capacity = this.initialCapacity
    this.mask = this.capacity - 1
    this.times = new Float64Array(this.capacity)
    this.steps = new Float64Array(this.capacity)
  }

  private grow(): void {
    const nextCapacity = this.capacity * 2
    const nextTimes = new Float64Array(nextCapacity)
    const nextSteps = new Float64Array(nextCapacity)

    const firstPart = Math.min(this.retainSize, this.capacity - this.retainHead)
    if (firstPart > 0) {
      nextTimes.set(this.times.subarray(this.retainHead, this.retainHead + firstPart), 0)
      nextSteps.set(this.steps.subarray(this.retainHead, this.retainHead + firstPart), 0)
    }
    const secondPart = this.retainSize - firstPart
    if (secondPart > 0) {
      nextTimes.set(this.times.subarray(0, secondPart), firstPart)
      nextSteps.set(this.steps.subarray(0, secondPart), firstPart)
    }

    this.times = nextTimes
    this.steps = nextSteps
    this.capacity = nextCapacity
    this.mask = nextCapacity - 1
    this.retainHead = 0
  }

  private decrementBucket(bucket: number): void {
    const nextCount = (this.counts.get(bucket) ?? 0) - 1
    if (nextCount > 0) {
      this.counts.set(bucket, nextCount)
    } else {
      this.counts.delete(bucket)
    }
  }

  push(timeMs: number, step: number): number | null {
    const bucket = bucketStepValue(step, this.precision)
    if (!Number.isFinite(bucket) || bucket <= 0) return null

    if (this.retainSize === this.capacity) {
      this.grow()
    }

    const writeIdx = (this.retainHead + this.retainSize) & this.mask
    this.times[writeIdx] = timeMs
    this.steps[writeIdx] = bucket
    this.retainSize++
    this.counts.set(bucket, (this.counts.get(bucket) ?? 0) + 1)
    return bucket
  }

  /**
   * 推进滑动窗口：
   * - 单窗口模式：仅传 activeCutoffTimeMs，同步淘汰活跃计数与底层缓冲
   * - 双游标模式：传入 activeCutoffTimeMs（当前统计窗口）与 retainCutoffTimeMs（最大保留历史）
   */
  prune(activeCutoffTimeMs: number, retainCutoffTimeMs = activeCutoffTimeMs): void {
    const effectiveRetainCutoff = Math.min(activeCutoffTimeMs, retainCutoffTimeMs)

    // 单窗口快路径：避免重复遍历
    if (effectiveRetainCutoff >= activeCutoffTimeMs && this.activeOffset === 0) {
      while (this.retainSize > 0 && this.times[this.retainHead] < activeCutoffTimeMs) {
        this.decrementBucket(this.steps[this.retainHead])
        this.retainHead = (this.retainHead + 1) & this.mask
        this.retainSize--
      }
      return
    }

    while (this.activeOffset < this.retainSize) {
      const idx = (this.retainHead + this.activeOffset) & this.mask
      if (this.times[idx] >= activeCutoffTimeMs) break
      this.decrementBucket(this.steps[idx])
      this.activeOffset++
    }

    while (this.retainSize > 0 && this.times[this.retainHead] < effectiveRetainCutoff) {
      if (this.activeOffset > 0) {
        this.activeOffset--
      } else {
        this.decrementBucket(this.steps[this.retainHead])
      }
      this.retainHead = (this.retainHead + 1) & this.mask
      this.retainSize--
    }
  }

  /**
   * 仅在用户切换子窗口时长时调用：在保留缓冲中二分定位新起点并重建一次活跃频次表。
   */
  setActiveCutoff(activeCutoffTimeMs: number): void {
    let low = 0
    let high = this.retainSize

    while (low < high) {
      const mid = (low + high) >>> 1
      const idx = (this.retainHead + mid) & this.mask
      if (this.times[idx] < activeCutoffTimeMs) {
        low = mid + 1
      } else {
        high = mid
      }
    }

    this.activeOffset = low
    this.counts.clear()
    for (let offset = low; offset < this.retainSize; offset++) {
      const idx = (this.retainHead + offset) & this.mask
      const bucket = this.steps[idx]
      this.counts.set(bucket, (this.counts.get(bucket) ?? 0) + 1)
    }
  }

  clear(): void {
    this.retainHead = 0
    this.retainSize = 0
    this.activeOffset = 0
    this.counts.clear()

    // 释放长窗口高回报率后的峰值内存
    if (this.capacity > this.initialCapacity * 16) {
      this.capacity = this.initialCapacity
      this.mask = this.capacity - 1
      this.times = new Float64Array(this.capacity)
      this.steps = new Float64Array(this.capacity)
    }
  }

  getCounts(): Map<number, number> {
    return this.counts
  }

  getActiveSize(): number {
    return this.retainSize - this.activeOffset
  }

  getRetainedSize(): number {
    return this.retainSize
  }
}

export function incrementStepFrequency(
  counts: Map<number, number>,
  step: number,
  precision = DEFAULT_PRECISION,
): number | null {
  const bucket = bucketStepValue(step, precision)
  if (!Number.isFinite(bucket) || bucket <= 0) return null
  counts.set(bucket, (counts.get(bucket) ?? 0) + 1)
  return bucket
}

export function appendStepFrequencyEvent(
  events: StepFrequencyEvent[],
  counts: Map<number, number>,
  timeMs: number,
  step: number,
  precision = DEFAULT_PRECISION,
): number | null {
  const bucket = incrementStepFrequency(counts, step, precision)
  if (bucket === null) return null
  events.push({ t: timeMs, step: bucket })
  return bucket
}

export function pruneExpiredStepFrequencyEvents(
  events: StepFrequencyEvent[],
  counts: Map<number, number>,
  cutoffTimeMs: number,
): void {
  let removeCount = 0

  while (removeCount < events.length && events[removeCount].t < cutoffTimeMs) {
    const bucket = events[removeCount].step
    const nextCount = (counts.get(bucket) ?? 0) - 1
    if (nextCount > 0) {
      counts.set(bucket, nextCount)
    } else {
      counts.delete(bucket)
    }
    removeCount++
  }

  if (removeCount > 0) {
    events.splice(0, removeCount)
  }
}

export function getStepFrequencyCutoffTime(
  currentTimeMs: number,
  useRecentWindow: boolean,
  windowSeconds: number,
): number | null {
  if (!useRecentWindow) return null
  const windowMs = Math.max(1, windowSeconds) * 1000
  return Math.max(0, currentTimeMs - windowMs)
}

export function buildStepFrequencyCountsFromEvents(
  events: StepFrequencyEvent[],
  cutoffTimeMs: number,
): Map<number, number> {
  const counts = new Map<number, number>()

  for (const event of events) {
    if (event.t < cutoffTimeMs) continue
    counts.set(event.step, (counts.get(event.step) ?? 0) + 1)
  }

  return counts
}

/**
 * 合并跨位宽线性映射导致的相邻 ±1 LSB / 窄容差分裂桶（如 256/257、32/33、16/17）。
 * 使用簇锚点限制跨度，防止链式传递把连续整数合并成超大簇。
 */
function mergeAdjacentStepBuckets(
  sortedBuckets: readonly StepCountBucket[],
  isRawStep: boolean,
): StepCluster[] {
  const clusters: StepCluster[] = []

  let anchorStep = 0
  let weightedSum = 0
  let totalCount = 0
  let memberSteps: number[] = []

  const flush = () => {
    if (totalCount <= 0) return
    clusters.push({
      step: weightedSum / totalCount,
      count: totalCount,
      memberSteps,
    })
  }

  for (let i = 0; i < sortedBuckets.length; i++) {
    const bucket = sortedBuckets[i]
    const canMerge = totalCount > 0 && (
      isRawStep
        ? anchorStep >= RAW_ADJACENT_MERGE_MIN_STEP && (bucket.step - anchorStep) <= RAW_ADJACENT_MERGE_MAX_DELTA
        : anchorStep > 0 && ((bucket.step - anchorStep) / anchorStep) <= NORM_ADJACENT_MERGE_MAX_REL_DIFF
    )

    if (canMerge) {
      weightedSum += bucket.step * bucket.count
      totalCount += bucket.count
      memberSteps.push(bucket.step)
    } else {
      flush()
      anchorStep = bucket.step
      weightedSum = bucket.step * bucket.count
      totalCount = bucket.count
      memberSteps = [bucket.step]
    }
  }

  flush()
  return clusters
}

function isStepMultipleOfBase(step: number, base: number, isRawStep: boolean): number {
  if (!Number.isFinite(step) || !Number.isFinite(base) || base <= 0) return 0
  const k = Math.round(step / base)
  if (k < 1) return 0

  const residual = Math.abs(step - k * base)
  const rawAbsAllowance = isRawStep && base >= ROBUST_GCD_RAW_ABS_TOL_MIN_STEP ? 1.0 : 0
  const maxAllowed = Math.min(
    base * ROBUST_GCD_MAX_BASE_FRACTION_ERROR,
    Math.max(step * ROBUST_GCD_MAX_REL_ERROR, rawAbsAllowance),
  )

  return residual <= maxAllowed ? k : 0
}

/**
 * 稳健最大公约数（Robust GCD）底座步进估算：
 * - 在候选步进、高频桶两两差值以及最小桶的 1/2、1/3、1/4 约数中搜索
 * - 选取满足 >= 80% 权重整除覆盖率的最大底座步进（防止过度细分）
 * - 用匹配桶的加权商值进行细化，抗快速推杆（2q/3q 倍频）与 1 LSB 映射抖动
 */
function estimateRobustGcdFromClusters(
  clusters: readonly StepCluster[],
  isRawStep: boolean,
): { step: number; matchedMemberSteps: number[] } | null {
  if (clusters.length === 0) return null

  const totalWeight = clusters.reduce((sum, item) => sum + item.count, 0)
  if (totalWeight <= 0) return null

  // 收集候选底座：全部候选簇 + 高频簇两两差值 + 最小簇的小整数约数
  const rawCandidates: number[] = []
  for (let i = 0; i < clusters.length; i++) {
    rawCandidates.push(clusters[i].step)
  }

  const byFreq = [...clusters]
    .sort(compareBucketsByFrequency)
    .slice(0, ROBUST_GCD_TOP_PAIRWISE_LIMIT)

  for (let i = 0; i < byFreq.length; i++) {
    for (let j = i + 1; j < byFreq.length; j++) {
      const diff = Math.abs(byFreq[i].step - byFreq[j].step)
      if (diff > 0) {
        rawCandidates.push(isRawStep ? Math.round(diff) : diff)
      }
    }
  }

  const smallestStep = clusters[0].step
  for (const divisor of ROBUST_GCD_DIVISORS) {
    const divided = smallestStep / divisor
    if (isRawStep) {
      const rounded = Math.round(divided)
      if (rounded >= 1 && Math.abs(smallestStep - rounded * divisor) <= 1) {
        rawCandidates.push(rounded)
      }
    } else if (divided > 1e-6) {
      rawCandidates.push(divided)
    }
  }

  // 按降序去重（优先检查最大的合法底座步进）
  rawCandidates.sort((a, b) => b - a)
  const candidates: number[] = []
  for (let i = 0; i < rawCandidates.length; i++) {
    const c = rawCandidates[i]
    if (!Number.isFinite(c) || c <= 0) continue
    if (isRawStep && c < 1) continue
    const prev = candidates[candidates.length - 1]
    if (prev !== undefined && Math.abs(prev - c) / prev <= 0.01) continue
    candidates.push(c)
  }

  const minCoverageWeight = totalWeight * ROBUST_GCD_MIN_COVERAGE
  for (let i = 0; i < candidates.length; i++) {
    const candidate = candidates[i]
    let coveredWeight = 0
    let refinedWeightedSum = 0
    const primaryMembers: number[] = []
    const allMatchedMembers: number[] = []

    for (let j = 0; j < clusters.length; j++) {
      const cluster = clusters[j]
      const k = isStepMultipleOfBase(cluster.step, candidate, isRawStep)
      if (k > 0) {
        coveredWeight += cluster.count
        refinedWeightedSum += (cluster.step / k) * cluster.count
        for (const s of cluster.memberSteps) {
          allMatchedMembers.push(s)
          if (k === 1) primaryMembers.push(s)
        }
      }
    }

    if (coveredWeight >= minCoverageWeight) {
      const refinedStep = refinedWeightedSum / coveredWeight
      return {
        step: isRawStep && Math.abs(refinedStep - Math.round(refinedStep)) < 0.05
          ? Math.round(refinedStep)
          : refinedStep,
        matchedMemberSteps: primaryMembers.length > 0 ? primaryMembers : allMatchedMembers,
      }
    }
  }

  return null
}

function buildEstimationPool(
  sortedBuckets: readonly StepCountBucket[],
  totalCount: number,
  options: {
    minOccurrences: number
    minShare: number
    isRawStep: boolean
    mergeAdjacent: boolean
  },
): StepCluster[] {
  const clusters: StepCluster[] = options.mergeAdjacent
    ? mergeAdjacentStepBuckets(sortedBuckets, options.isRawStep)
    : sortedBuckets.map((bucket) => ({
      step: bucket.step,
      count: bucket.count,
      memberSteps: [bucket.step],
    }))

  const threshold = Math.max(options.minOccurrences, Math.ceil(totalCount * options.minShare))
  const commonClusters = clusters.filter((cluster) => cluster.count >= threshold)
  return commonClusters.length > 0 ? commonClusters : clusters
}

/**
 * 直接从频次 Map 估算有效步进（供覆盖层等轻量场景在启用高级算法时复用，保证与测试页口径一致）。
 */
export function estimateEffectiveStepFromCounts(
  counts: Map<number, number>,
  options: EstimateEffectiveStepOptions = {},
): number {
  const buckets = [...counts.entries()]
    .filter(([step, count]) => Number.isFinite(step) && step > 0 && Number.isFinite(count) && count > 0)
    .map(([step, count]) => ({ step, count }))
    .sort((left, right) => left.step - right.step)

  if (buckets.length === 0) return Infinity

  const totalCount = buckets.reduce((sum, bucket) => sum + bucket.count, 0)
  const candidatePool = buildEstimationPool(buckets, totalCount, {
    minOccurrences: options.minOccurrences ?? DEFAULT_MIN_OCCURRENCES,
    minShare: options.minShare ?? DEFAULT_MIN_SHARE,
    isRawStep: Boolean(options.isRawStep),
    mergeAdjacent: Boolean(options.mergeAdjacent),
  })

  if (options.robustGcd) {
    const gcdResult = estimateRobustGcdFromClusters(candidatePool, Boolean(options.isRawStep))
    if (gcdResult !== null) {
      return gcdResult.step
    }
  }

  const modeCluster = [...candidatePool].sort(compareBucketsByFrequency)[0] ?? null
  return modeCluster ? modeCluster.step : Infinity
}

export function summarizeStepFrequencies(
  counts: Map<number, number>,
  options: SummarizeStepFrequencyOptions = {},
): StepFrequencySummary {
  const buckets = [...counts.entries()]
    .filter(([step, count]) => Number.isFinite(step) && step > 0 && Number.isFinite(count) && count > 0)
    .map(([step, count]) => ({ step, count }))
    .sort((left, right) => left.step - right.step)

  if (buckets.length === 0) {
    return createEmptyStepFrequencySummary()
  }

  const totalCount = buckets.reduce((sum, bucket) => sum + bucket.count, 0)
  const minOccurrences = options.minOccurrences ?? DEFAULT_MIN_OCCURRENCES
  const minShare = options.minShare ?? DEFAULT_MIN_SHARE
  const candidateLimit = options.candidateLimit ?? DEFAULT_CANDIDATE_LIMIT
  const topBucketCount = options.topBucketCount ?? DEFAULT_TOP_BUCKET_COUNT
  const isRawStep = Boolean(options.isRawStep)
  const mergeAdjacent = Boolean(options.mergeAdjacent)
  const robustGcd = Boolean(options.robustGcd)

  const candidatePool = buildEstimationPool(buckets, totalCount, {
    minOccurrences,
    minShare,
    isRawStep,
    mergeAdjacent,
  })
  const normalizedCandidateLimit = Math.max(candidateLimit, 1)
  const weightedCandidateBuckets = candidatePool.slice(0, normalizedCandidateLimit)
  const candidateBuckets = [...candidatePool]
    .sort(compareBucketsByFrequency)
    .slice(0, normalizedCandidateLimit)
  const selectedCluster = candidateBuckets[0] ?? null

  let effectiveStep = selectedCluster ? selectedCluster.step : Infinity
  let estimatedMemberSteps: number[] = selectedCluster ? selectedCluster.memberSteps : []

  if (robustGcd) {
    const gcdResult = estimateRobustGcdFromClusters(candidatePool, isRawStep)
    if (gcdResult !== null) {
      effectiveStep = gcdResult.step
      estimatedMemberSteps = gcdResult.matchedMemberSteps
    }
  }

  const weightedCandidateTotal = weightedCandidateBuckets.reduce((sum, bucket) => sum + bucket.count, 0)
  const weightedEffectiveStep = weightedCandidateTotal > 0
    ? weightedCandidateBuckets.reduce((sum, bucket) => sum + bucket.step * bucket.count, 0) / weightedCandidateTotal
    : Infinity
  const candidateSet = new Set(estimatedMemberSteps)
  const bucketsByFrequency = [...buckets].sort(compareBucketsByFrequency)

  return {
    minStep: buckets[0].step,
    effectiveStep,
    weightedEffectiveStep,
    totalCount,
    candidateCount: candidateSet.size,
    topBuckets: bucketsByFrequency
      .slice(0, topBucketCount)
      .map((bucket) => ({
        step: bucket.step,
        count: bucket.count,
        ratio: totalCount > 0 ? bucket.count / totalCount : 0,
        usedInEstimate: candidateSet.has(bucket.step),
      })),
  }
}

export function quantizeBitDepth(bits: number | null): number {
  if (bits === null || !Number.isFinite(bits)) return 0
  return Math.round(Math.max(0, Math.min(16, bits)))
}

export function stepToFullRangeBitDepth(
  step: number,
  options: StepToFullRangeBitDepthOptions = {},
): number | null {
  if (!Number.isFinite(step) || step <= 0) return null

  if (options.isRawStep) {
    const rawValueCount = options.rawValueCount
    if (rawValueCount !== undefined && Number.isFinite(rawValueCount) && rawValueCount > 0) {
      const bits = Math.log2(rawValueCount / step)
      return Math.max(0, Math.min(16, bits))
    }
  }

  const fullRange = options.fullRange ?? DEFAULT_SIGNED_16BIT_FULL_RANGE
  const normalizedRange = options.normalizedRange ?? DEFAULT_NORMALIZED_AXIS_RANGE
  if (!Number.isFinite(fullRange) || fullRange <= 0) return null
  if (!Number.isFinite(normalizedRange) || normalizedRange <= 0) return null

  const fullRangeStep = options.isRawStep
    ? step
    : step * (fullRange / normalizedRange)
  if (!Number.isFinite(fullRangeStep) || fullRangeStep <= 0) return null

  const bits = Math.log2(fullRange / fullRangeStep)
  return Math.max(0, Math.min(16, bits))
}
