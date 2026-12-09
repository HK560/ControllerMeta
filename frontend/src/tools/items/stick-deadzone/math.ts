import {
  DEADZONE_SETTINGS_STORAGE_KEY,
  DEFAULT_DEADZONE_SETTINGS,
  type CentroidMetrics,
  type DeadzoneSample,
  type DeadzoneSettings,
  type DeadzoneSummary,
  type DirectionCount,
  type DirectionSpec,
  type DirectionStats,
  type Point2D,
  type SequenceMode,
  type StickSide,
  type TestStep,
  type TimedStickInput,
} from './types.ts'

/** 12 组高区分度色板（适配深浅色画布） */
const DIRECTION_PALETTE: readonly string[] = [
  '#4f8cff', // 12:00 蓝
  '#38bdf8', // 1:00  天蓝
  '#2dd4bf', // 2:00  青绿
  '#34d399', // 3:00  翠绿
  '#a3e635', // 4:00  酸橙
  '#facc15', // 5:00  琥珀黄
  '#fb923c', // 6:00  橙
  '#f87171', // 7:00  珊瑚红
  '#f43f5e', // 8:00  玫红
  '#e879f9', // 9:00  品红
  '#a78bfa', // 10:00 紫罗兰
  '#818cf8', // 11:00 靛蓝
]

const LABELS_4: readonly string[] = ['dir_n', 'dir_e', 'dir_s', 'dir_w']
const CLOCK_4: readonly string[] = ['12:00', '3:00', '6:00', '9:00']

const LABELS_8: readonly string[] = [
  'dir_n',
  'dir_ne',
  'dir_e',
  'dir_se',
  'dir_s',
  'dir_sw',
  'dir_w',
  'dir_nw',
]
const CLOCK_8: readonly string[] = [
  '12:00',
  '1:30',
  '3:00',
  '4:30',
  '6:00',
  '7:30',
  '9:00',
  '10:30',
]

const LABELS_12: readonly string[] = [
  'dir_c12',
  'dir_c1',
  'dir_c2',
  'dir_c3',
  'dir_c4',
  'dir_c5',
  'dir_c6',
  'dir_c7',
  'dir_c8',
  'dir_c9',
  'dir_c10',
  'dir_c11',
]
const CLOCK_12: readonly string[] = [
  '12:00',
  '1:00',
  '2:00',
  '3:00',
  '4:00',
  '5:00',
  '6:00',
  '7:00',
  '8:00',
  '9:00',
  '10:00',
  '11:00',
]

export function clamp(value: number, min: number, max: number): number {
  if (!Number.isFinite(value)) return min
  return Math.min(max, Math.max(min, value))
}

export function roundMetric(value: number, digits = 5): number {
  if (!Number.isFinite(value)) return 0
  const factor = 10 ** digits
  return Math.round(value * factor) / factor
}

/**
 * 校验并规范化配置项，保证全部数值处于安全边界内
 */
export function normalizeSettings(raw: unknown): DeadzoneSettings {
  const input = (raw && typeof raw === 'object' ? raw : {}) as Partial<Record<keyof DeadzoneSettings, unknown>>

  const stick: StickSide = input.stick === 'right' ? 'right' : 'left'
  const directionCount: DirectionCount =
    input.directionCount === 4 || input.directionCount === 8 || input.directionCount === 12
      ? input.directionCount
      : DEFAULT_DEADZONE_SETTINGS.directionCount
  const sequenceMode: SequenceMode =
    input.sequenceMode === 'per-direction' ? 'per-direction' : 'round-robin'

  const repeatsRaw = Number(input.repeatsPerDirection)
  const repeatsPerDirection = Number.isFinite(repeatsRaw)
    ? Math.round(clamp(repeatsRaw, 1, 10))
    : DEFAULT_DEADZONE_SETTINGS.repeatsPerDirection

  const outerRaw = Number(input.outerThreshold)
  const outerThreshold = Number.isFinite(outerRaw)
    ? roundMetric(clamp(outerRaw, 0.8, 0.98), 3)
    : DEFAULT_DEADZONE_SETTINGS.outerThreshold

  const settleRaw = Number(input.settleDurationMs)
  const settleDurationMs = Number.isFinite(settleRaw)
    ? Math.round(clamp(settleRaw, 150, 1500))
    : DEFAULT_DEADZONE_SETTINGS.settleDurationMs

  const stabilityRaw = Number(input.stabilityRadius)
  const stabilityRadius = Number.isFinite(stabilityRaw)
    ? roundMetric(clamp(stabilityRaw, 0.002, 0.1), 4)
    : DEFAULT_DEADZONE_SETTINGS.stabilityRadius

  const spikeRaw = Number(input.settleSpikeTolerance)
  const settleSpikeTolerance = Number.isFinite(spikeRaw)
    ? roundMetric(clamp(spikeRaw, 0, 0.25), 3)
    : DEFAULT_DEADZONE_SETTINGS.settleSpikeTolerance

  const timeoutRaw = Number(input.settleTimeoutMs)
  const settleTimeoutMs =
    Number.isFinite(timeoutRaw) && timeoutRaw > 0
      ? Math.round(clamp(timeoutRaw, 1000, 5000))
      : DEFAULT_DEADZONE_SETTINGS.settleTimeoutMs

  const marginRaw = Number(input.safetyMargin)
  const safetyMargin = Number.isFinite(marginRaw)
    ? roundMetric(clamp(marginRaw, 0, 0.05), 4)
    : DEFAULT_DEADZONE_SETTINGS.safetyMargin

  const showAxialBox =
    typeof input.showAxialBox === 'boolean'
      ? input.showAxialBox
      : DEFAULT_DEADZONE_SETTINGS.showAxialBox

  const showTrail =
    typeof input.showTrail === 'boolean'
      ? input.showTrail
      : DEFAULT_DEADZONE_SETTINGS.showTrail

  return {
    stick,
    directionCount,
    repeatsPerDirection,
    sequenceMode,
    outerThreshold,
    settleDurationMs,
    stabilityRadius,
    settleSpikeTolerance,
    settleTimeoutMs,
    safetyMargin,
    showAxialBox,
    showTrail,
  }
}

export function loadDeadzoneSettings(storage?: Pick<Storage, 'getItem'> | null): DeadzoneSettings {
  try {
    const store = storage ?? (typeof localStorage !== 'undefined' ? localStorage : null)
    if (!store) return { ...DEFAULT_DEADZONE_SETTINGS }
    const raw = store.getItem(DEADZONE_SETTINGS_STORAGE_KEY)
    if (!raw) return { ...DEFAULT_DEADZONE_SETTINGS }
    return normalizeSettings(JSON.parse(raw))
  } catch {
    return { ...DEFAULT_DEADZONE_SETTINGS }
  }
}

export function saveDeadzoneSettings(
  settings: DeadzoneSettings,
  storage?: Pick<Storage, 'setItem'> | null,
): void {
  try {
    const store = storage ?? (typeof localStorage !== 'undefined' ? localStorage : null)
    if (!store) return
    store.setItem(DEADZONE_SETTINGS_STORAGE_KEY, JSON.stringify(normalizeSettings(settings)))
  } catch {
    // 静默忽略隐私模式或配额异常
  }
}

export function getSectorToleranceDeg(count: DirectionCount): number {
  if (count === 4) return 25
  if (count === 8) return 18
  return 12
}

export function normalizeAngleDeg(deg: number): number {
  const mod = deg % 360
  return mod < 0 ? mod + 360 : mod
}

/**
 * 计算两个角度的最短无符号夹角 [0, 180]（正确处理 0°/360° 跨界）
 */
export function angularDistanceDeg(aDeg: number, bDeg: number): number {
  const diff = Math.abs(normalizeAngleDeg(aDeg) - normalizeAngleDeg(bDeg))
  return diff > 180 ? 360 - diff : diff
}

export function vectorToAngleDeg(x: number, y: number): number {
  return normalizeAngleDeg((Math.atan2(y, x) * 180) / Math.PI)
}

/**
 * 生成从 12 点钟（90°）开始顺时针均匀分布的引导方向清单
 */
export function generateDirections(count: DirectionCount): DirectionSpec[] {
  const step = 360 / count
  const toleranceDeg = getSectorToleranceDeg(count)
  const paletteStep = 12 / count
  const labels = count === 4 ? LABELS_4 : count === 8 ? LABELS_8 : LABELS_12
  const clocks = count === 4 ? CLOCK_4 : count === 8 ? CLOCK_8 : CLOCK_12

  const result: DirectionSpec[] = []
  for (let i = 0; i < count; i++) {
    const angleDeg = normalizeAngleDeg(90 - i * step)
    const rad = (angleDeg * Math.PI) / 180
    result.push({
      index: i,
      angleDeg,
      clockLabel: clocks[i],
      labelKey: labels[i],
      unitX: Math.cos(rad),
      unitY: Math.sin(rad),
      toleranceDeg,
      color: DIRECTION_PALETTE[Math.round(i * paletteStep) % DIRECTION_PALETTE.length],
    })
  }
  return result
}

/**
 * 生成引导测试步骤队列（支持按圈轮询与同方向连续完成）
 */
export function buildTestPlan(
  count: DirectionCount,
  repeatsPerDirection: number,
  mode: SequenceMode,
): TestStep[] {
  const dirs = generateDirections(count)
  const repeats = Math.round(clamp(repeatsPerDirection, 1, 10))
  const steps: TestStep[] = []
  let stepIndex = 0

  if (mode === 'per-direction') {
    for (const dir of dirs) {
      for (let round = 0; round < repeats; round++) {
        steps.push({
          stepIndex: stepIndex++,
          directionIndex: dir.index,
          roundIndex: round,
          targetAngleDeg: dir.angleDeg,
          toleranceDeg: dir.toleranceDeg,
        })
      }
    }
  } else {
    for (let round = 0; round < repeats; round++) {
      for (const dir of dirs) {
        steps.push({
          stepIndex: stepIndex++,
          directionIndex: dir.index,
          roundIndex: round,
          targetAngleDeg: dir.angleDeg,
          toleranceDeg: dir.toleranceDeg,
        })
      }
    }
  }

  return steps
}

function cross(o: Point2D, a: Point2D, b: Point2D): number {
  return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x)
}

/**
 * Andrew 单调链算法计算二维点集逆时针凸包（安全处理空集、单点、重合点与共线点）
 */
export function computeConvexHull(points: readonly Point2D[]): Point2D[] {
  const EPS = 1e-12
  const valid = points
    .filter((p) => Number.isFinite(p.x) && Number.isFinite(p.y))
    .map((p) => ({ x: p.x, y: p.y }))

  if (valid.length === 0) return []

  valid.sort((a, b) => (Math.abs(a.x - b.x) > EPS ? a.x - b.x : a.y - b.y))

  // 去除坐标几乎重合的重复点
  const unique: Point2D[] = [valid[0]]
  for (let i = 1; i < valid.length; i++) {
    const prev = unique[unique.length - 1]
    if (Math.abs(valid[i].x - prev.x) > EPS || Math.abs(valid[i].y - prev.y) > EPS) {
      unique.push(valid[i])
    }
  }

  if (unique.length <= 2) return unique

  const lower: Point2D[] = []
  for (const p of unique) {
    while (lower.length >= 2 && cross(lower[lower.length - 2], lower[lower.length - 1], p) <= EPS) {
      lower.pop()
    }
    lower.push(p)
  }

  const upper: Point2D[] = []
  for (let i = unique.length - 1; i >= 0; i--) {
    const p = unique[i]
    while (upper.length >= 2 && cross(upper[upper.length - 2], upper[upper.length - 1], p) <= EPS) {
      upper.pop()
    }
    upper.push(p)
  }

  lower.pop()
  upper.pop()
  const hull = lower.concat(upper)

  // 若全部点共线，lower/upper 弹出后可能只剩两个端点
  if (hull.length === 0) {
    return [unique[0], unique[unique.length - 1]]
  }

  return hull
}

/**
 * 鞋带公式计算简单多边形面积
 */
export function computePolygonArea(vertices: readonly Point2D[]): number {
  const n = vertices.length
  if (n < 3) return 0
  let sum = 0
  for (let i = 0; i < n; i++) {
    const cur = vertices[i]
    const next = vertices[(i + 1) % n]
    sum += cur.x * next.y - next.x * cur.y
  }
  return Math.abs(sum) * 0.5
}

/**
 * 线性插值分位数（sortedValues 需已升序排列，p ∈ [0, 1]）
 */
export function computePercentile(sortedValues: readonly number[], p: number): number {
  const n = sortedValues.length
  if (n === 0) return 0
  if (n === 1) return sortedValues[0]
  const clampedP = clamp(p, 0, 1)
  const idx = clampedP * (n - 1)
  const lo = Math.floor(idx)
  const hi = Math.ceil(idx)
  if (lo === hi) return sortedValues[lo]
  const frac = idx - lo
  return sortedValues[lo] + (sortedValues[hi] - sortedValues[lo]) * frac
}

/**
 * 汇总全部死区指标（原点包络圆 r_max、推荐值、P95、质心偏移、离散半径、轴向死区、凸包与分方向明细）
 */
export function computeDeadzoneSummary(
  samples: readonly DeadzoneSample[],
  settings: Pick<DeadzoneSettings, 'directionCount' | 'repeatsPerDirection' | 'safetyMargin'>,
): DeadzoneSummary {
  const dirs = generateDirections(settings.directionCount)
  const grouped: DeadzoneSample[][] = dirs.map(() => [])

  let rMax = 0
  let rSum = 0
  let sumX = 0
  let sumY = 0
  let axialX = 0
  let axialY = 0
  const radii: number[] = []
  const points: Point2D[] = []

  for (const s of samples) {
    const r = Number.isFinite(s.r) ? s.r : Math.hypot(s.x, s.y)
    if (r > rMax) rMax = r
    rSum += r
    sumX += s.x
    sumY += s.y
    const ax = Math.abs(s.x)
    const ay = Math.abs(s.y)
    if (ax > axialX) axialX = ax
    if (ay > axialY) axialY = ay
    radii.push(r)
    points.push({ x: s.x, y: s.y })
    if (s.directionIndex >= 0 && s.directionIndex < grouped.length) {
      grouped[s.directionIndex].push(s)
    }
  }

  const sampleCount = samples.length
  const rAvg = sampleCount > 0 ? rSum / sampleCount : 0
  radii.sort((a, b) => a - b)
  const rP95 = computePercentile(radii, 0.95)
  const safeMargin = clamp(settings.safetyMargin, 0, 0.05)
  const rRecommended = sampleCount > 0 ? clamp(rMax + safeMargin, 0, 1) : 0

  const cx = sampleCount > 0 ? sumX / sampleCount : 0
  const cy = sampleCount > 0 ? sumY / sampleCount : 0
  let spreadRadius = 0
  for (const s of samples) {
    const dist = Math.hypot(s.x - cx, s.y - cy)
    if (dist > spreadRadius) spreadRadius = dist
  }

  const centroid: CentroidMetrics = {
    x: cx,
    y: cy,
    offset: Math.hypot(cx, cy),
    angleDeg: sampleCount > 0 && (Math.abs(cx) > 1e-9 || Math.abs(cy) > 1e-9)
      ? vectorToAngleDeg(cx, cy)
      : 0,
    spreadRadius,
  }

  const convexHull = computeConvexHull(points)
  const hullArea = computePolygonArea(convexHull)

  const directions: DirectionStats[] = dirs.map((dir, i) => {
    const list = grouped[i]
    const n = list.length
    let dMax = 0
    let dSum = 0
    let dSumX = 0
    let dSumY = 0
    for (const s of list) {
      if (s.r > dMax) dMax = s.r
      dSum += s.r
      dSumX += s.x
      dSumY += s.y
    }
    return {
      directionIndex: dir.index,
      angleDeg: dir.angleDeg,
      completedCount: n,
      targetCount: settings.repeatsPerDirection,
      rMax: dMax,
      rAvg: n > 0 ? dSum / n : 0,
      meanX: n > 0 ? dSumX / n : 0,
      meanY: n > 0 ? dSumY / n : 0,
    }
  })

  return {
    sampleCount,
    rMax,
    rRecommended,
    rAvg,
    rP95,
    centroid,
    axialX,
    axialY,
    convexHull,
    hullArea,
    directions,
  }
}

/**
 * 基于停留时长 × 稳态时序 × 2轮IRLS抗毛刺鲁棒核计算回中窗口加权平均坐标
 */
export function computeWeightedSettledPoint(
  points: readonly TimedStickInput[],
  finalizeTimeMs: number,
  stabilityRadius: number,
): Point2D {
  const n = points.length
  if (n === 0) return { x: 0, y: 0 }
  if (n === 1) return { x: points[0].x, y: points[0].y }

  const tStart = points[0].t
  const lastT = points[n - 1].t
  const tEnd = Number.isFinite(finalizeTimeMs) ? Math.max(finalizeTimeMs, lastT) : lastT
  const totalSpan = Math.max(1, tEnd - tStart)
  const avgDt = totalSpan / Math.max(1, n - 1)
  const minDt = Math.min(1, totalSpan / Math.max(1, n * 4))
  const sigma = Math.max(stabilityRadius, 0.002)

  // 1. 预计算基础时间权重（停留时长 × 稳态时序），并求初始参考中心
  const baseW = new Float64Array(n)
  let initSumX = 0
  let initSumY = 0
  let initTotalW = 0

  for (let i = 0; i < n; i++) {
    const p = points[i]
    let rawDt: number
    if (i < n - 1) {
      rawDt = Math.max(0, points[i + 1].t - p.t)
    } else if (Number.isFinite(finalizeTimeMs) && finalizeTimeMs > lastT) {
      rawDt = finalizeTimeMs - lastT
    } else {
      rawDt = avgDt
    }
    const wDt = Math.max(rawDt, minDt)
    const u = clamp((p.t - tStart) / totalSpan, 0, 1)
    const wRecency = 0.5 + 0.5 * u
    const bw = wDt * wRecency

    baseW[i] = bw
    initSumX += bw * p.x
    initSumY += bw * p.y
    initTotalW += bw
  }

  if (initTotalW <= 0 || !Number.isFinite(initSumX) || !Number.isFinite(initSumY)) {
    return { x: points[n - 1].x, y: points[n - 1].y }
  }

  let cx = initSumX / initTotalW
  let cy = initSumY / initTotalW

  // 2. 执行 2 轮平滑 IRLS 鲁棒加权，容差圆内不降权、越界毛刺快速衰减
  for (let iter = 0; iter < 2; iter++) {
    let wSumX = 0
    let wSumY = 0
    let totalW = 0

    for (let i = 0; i < n; i++) {
      const p = points[i]
      const d = Math.hypot(p.x - cx, p.y - cy)
      let wRobust = 1
      if (d > sigma) {
        const excess = (d - sigma) / sigma
        wRobust = 1 / (1 + 4 * excess * excess)
      }
      const w = baseW[i] * wRobust
      wSumX += w * p.x
      wSumY += w * p.y
      totalW += w
    }

    if (totalW > 0 && Number.isFinite(wSumX) && Number.isFinite(wSumY)) {
      cx = wSumX / totalW
      cy = wSumY / totalW
    }
  }

  return { x: cx, y: cy }
}

/**
 * 根据中心区实时抖动半径计算推荐的静止抖动容差（保留 35% 裕度并向上取整至 0.001）
 */
export function computeRecommendedStabilityRadius(liveJitterRadius: number): number {
  if (!Number.isFinite(liveJitterRadius) || liveJitterRadius <= 0) {
    return DEFAULT_DEADZONE_SETTINGS.stabilityRadius
  }
  return roundMetric(clamp(Math.ceil(liveJitterRadius * 1.35 * 1000) / 1000, 0.004, 0.1), 3)
}

/**
 * 计算特写画布自动视野半径（保证小死区也能铺满清晰视野）
 */
export function computeAutoViewRadius(summary: Pick<DeadzoneSummary, 'rMax' | 'rRecommended'>): number {
  const base = Math.max(summary.rRecommended, summary.rMax)
  return clamp(Math.max(0.05, base * 1.35), 0.05, 1.0)
}
