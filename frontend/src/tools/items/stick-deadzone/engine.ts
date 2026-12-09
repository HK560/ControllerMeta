import {
  ENGINE_CONSTANTS,
  type DeadzonePhase,
  type DeadzoneSample,
  type DeadzoneSessionSnapshot,
  type DeadzoneSettings,
  type Point2D,
  type TestStep,
  type TimedStickInput,
} from './types.ts'
import {
  angularDistanceDeg,
  buildTestPlan,
  clamp,
  computePercentile,
  computeWeightedSettledPoint,
  normalizeSettings,
  vectorToAngleDeg,
} from './math.ts'

export interface DeadzoneSession {
  getSettings(): DeadzoneSettings
  getSnapshot(): DeadzoneSessionSnapshot
  updateSettings(next: DeadzoneSettings): void
  start(nowMs?: number): void
  reset(): void
  undoLast(): boolean
  forceSettle(nowMs?: number): boolean
  setConnected(connected: boolean): void
  resume(): void
  pushSample(input: TimedStickInput): void
  pushBatch(inputs: readonly TimedStickInput[]): void
  tick(nowMs: number): void
}

/** 固定容量定长环形时间点缓冲（热路径零堆分配） */
interface TimedPointRing {
  readonly capacity: number
  readonly xs: Float64Array
  readonly ys: Float64Array
  readonly ts: Float64Array
  head: number
  count: number
  sumX: number
  sumY: number
}

function createTimedPointRing(capacity: number): TimedPointRing {
  return {
    capacity,
    xs: new Float64Array(capacity),
    ys: new Float64Array(capacity),
    ts: new Float64Array(capacity),
    head: 0,
    count: 0,
    sumX: 0,
    sumY: 0,
  }
}

function clearRing(ring: TimedPointRing): void {
  ring.head = 0
  ring.count = 0
  ring.sumX = 0
  ring.sumY = 0
}

function ringIndex(ring: TimedPointRing, offset: number): number {
  return (ring.head + offset) % ring.capacity
}

function ringFirstT(ring: TimedPointRing): number {
  return ring.count > 0 ? ring.ts[ring.head] : 0
}

function ringLastT(ring: TimedPointRing): number {
  return ring.count > 0 ? ring.ts[ringIndex(ring, ring.count - 1)] : 0
}

function recomputeRingSums(ring: TimedPointRing): void {
  let sx = 0
  let sy = 0
  for (let i = 0; i < ring.count; i++) {
    const idx = ringIndex(ring, i)
    sx += ring.xs[idx]
    sy += ring.ys[idx]
  }
  ring.sumX = sx
  ring.sumY = sy
}

function ringDropHead(ring: TimedPointRing, dropCount: number): void {
  if (dropCount <= 0 || ring.count === 0) return
  if (dropCount >= ring.count) {
    clearRing(ring)
    return
  }
  for (let i = 0; i < dropCount; i++) {
    const idx = ringIndex(ring, i)
    ring.sumX -= ring.xs[idx]
    ring.sumY -= ring.ys[idx]
  }
  ring.head = (ring.head + dropCount) % ring.capacity
  ring.count -= dropCount
  // 定期重算消除长期减法浮点误差
  if (dropCount > 16 || ring.count < 8) {
    recomputeRingSums(ring)
  }
}

function ringTrimOlderThan(ring: TimedPointRing, minT: number): void {
  let drop = 0
  while (drop < ring.count && ring.ts[ringIndex(ring, drop)] < minT) {
    drop++
  }
  if (drop > 0) {
    ringDropHead(ring, drop)
  }
}

/** 满容时原位 2:1 抽稀（保留首尾点），保证超高回报率下时间窗不截断 */
function ringDownsampleHalf(ring: TimedPointRing): void {
  if (ring.count < 4) return
  let write = 0
  for (let i = 0; i < ring.count; i++) {
    const isFirst = i === 0
    const isLast = i === ring.count - 1
    if (isFirst || isLast || i % 2 === 0) {
      const src = ringIndex(ring, i)
      const dst = write
      if (src !== dst) {
        // 先读取到局部变量再写入从 0 开始的连续区间，需借助临时归位
        break
      }
      write++
    }
  }
  // 使用原地安全搬移：先按逻辑顺序在尾部之后或直接利用 ring.head === 0 判断；
  // 为避免环形覆盖，先线性化或仅在需要时临时旋转 head 到 0（不分配数组）
  if (ring.head !== 0) {
    // 仅在 2048 满容抽稀的极罕见时刻归一化起始偏移
    const len = ring.count
    const copyX = new Float64Array(len)
    const copyY = new Float64Array(len)
    const copyT = new Float64Array(len)
    for (let i = 0; i < len; i++) {
      const idx = ringIndex(ring, i)
      copyX[i] = ring.xs[idx]
      copyY[i] = ring.ys[idx]
      copyT[i] = ring.ts[idx]
    }
    ring.head = 0
    let k = 0
    for (let i = 0; i < len; i++) {
      if (i === 0 || i === len - 1 || i % 2 === 0) {
        ring.xs[k] = copyX[i]
        ring.ys[k] = copyY[i]
        ring.ts[k] = copyT[i]
        k++
      }
    }
    ring.count = k
    recomputeRingSums(ring)
    return
  }

  let k = 0
  for (let i = 0; i < ring.count; i++) {
    if (i === 0 || i === ring.count - 1 || i % 2 === 0) {
      ring.xs[k] = ring.xs[i]
      ring.ys[k] = ring.ys[i]
      ring.ts[k] = ring.ts[i]
      k++
    }
  }
  ring.count = k
  recomputeRingSums(ring)
}

function ringPush(
  ring: TimedPointRing,
  x: number,
  y: number,
  t: number,
  downsampleOnFull: boolean,
): void {
  if (ring.count === ring.capacity) {
    if (downsampleOnFull) {
      ringDownsampleHalf(ring)
    } else {
      ringDropHead(ring, 1)
    }
  }
  const tail = ringIndex(ring, ring.count)
  ring.xs[tail] = x
  ring.ys[tail] = y
  ring.ts[tail] = t
  ring.count++
  ring.sumX += x
  ring.sumY += y
}

function extractRingPoints(ring: TimedPointRing, minT?: number): TimedStickInput[] {
  const result: TimedStickInput[] = []
  for (let i = 0; i < ring.count; i++) {
    const idx = ringIndex(ring, i)
    const t = ring.ts[idx]
    if (minT !== undefined && t < minT) continue
    result.push({
      x: ring.xs[idx],
      y: ring.ys[idx],
      t,
    })
  }
  return result
}

function ringKeepLastOne(ring: TimedPointRing): void {
  if (ring.count <= 1) return
  const lastIdx = ringIndex(ring, ring.count - 1)
  const x = ring.xs[lastIdx]
  const y = ring.ys[lastIdx]
  const t = ring.ts[lastIdx]
  ring.head = 0
  ring.count = 1
  ring.xs[0] = x
  ring.ys[0] = y
  ring.ts[0] = t
  ring.sumX = x
  ring.sumY = y
}

/**
 * 创建无副作用、确定性的摇杆内死区引导采样状态机
 */
export function createDeadzoneSession(initialSettings: DeadzoneSettings): DeadzoneSession {
  let settings = normalizeSettings(initialSettings)
  let plan: TestStep[] = buildTestPlan(
    settings.directionCount,
    settings.repeatsPerDirection,
    settings.sequenceMode,
  )

  let phase: DeadzonePhase = 'idle'
  let currentStepIndex = 0
  let samples: DeadzoneSample[] = []
  let nextSampleId = 1
  let lastCapturedSampleId: number | null = null

  let lastPoint: Point2D = { x: 0, y: 0 }
  let lastRadius = 0
  let lastTimestampMs = 0
  let inTargetSector = false
  let inOuterRing = false

  // hold_outer 阶段状态
  let holdStartMs = 0
  let holdProgress = 0
  let peakOuterRadius = 0

  // settling 阶段状态（基于质心的滑动稳定窗口 + 独立中心区最近采样窗口）
  const settleRing = createTimedPointRing(2048)
  const recentRing = createTimedPointRing(1024)
  const jitterDistances: number[] = []
  let settleEnterMs = 0
  let settleProgress = 0
  let settlingElapsedMs = 0
  let liveJitterRadius = 0
  let inBatch = false

  function getCurrentStep(): TestStep | null {
    if (phase === 'idle' || phase === 'completed') return null
    return plan[currentStepIndex] ?? null
  }

  function clearSettlingState() {
    clearRing(settleRing)
    settleEnterMs = 0
    settleProgress = 0
    settlingElapsedMs = 0
  }

  function clearCenterMonitoring() {
    clearRing(recentRing)
    liveJitterRadius = 0
  }

  function clearTransientState() {
    holdStartMs = 0
    holdProgress = 0
    peakOuterRadius = 0
    clearSettlingState()
  }

  function evaluateTargetAlignment(x: number, y: number, r: number, withHysteresis: boolean) {
    const step = getCurrentStep()
    if (!step) {
      inOuterRing = false
      inTargetSector = false
      return
    }
    const radiusLimit = withHysteresis
      ? settings.outerThreshold - ENGINE_CONSTANTS.holdRadiusHysteresis
      : settings.outerThreshold
    const angleLimit = withHysteresis
      ? step.toleranceDeg + ENGINE_CONSTANTS.holdAngleHysteresisDeg
      : step.toleranceDeg

    inOuterRing = r >= radiusLimit
    if (r < 0.15) {
      inTargetSector = false
      return
    }
    const angle = vectorToAngleDeg(x, y)
    inTargetSector = angularDistanceDeg(angle, step.targetAngleDeg) <= angleLimit
  }

  function recomputeLiveJitter() {
    if (recentRing.count < 2) {
      liveJitterRadius = 0
      return
    }
    const latestT = ringLastT(recentRing)
    const minJitterT = latestT - 300
    let startOffset = 0
    while (
      startOffset < recentRing.count &&
      recentRing.ts[ringIndex(recentRing, startOffset)] < minJitterT
    ) {
      startOffset++
    }
    const subCount = recentRing.count - startOffset
    const minRequired = phase === 'settling' ? 2 : 4
    if (subCount < minRequired) {
      liveJitterRadius = 0
      return
    }
    const firstT = recentRing.ts[ringIndex(recentRing, startOffset)]
    const spanMs = latestT - firstT
    if (spanMs < 30) {
      liveJitterRadius = 0
      return
    }

    let sx = 0
    let sy = 0
    for (let i = startOffset; i < recentRing.count; i++) {
      const idx = ringIndex(recentRing, i)
      sx += recentRing.xs[idx]
      sy += recentRing.ys[idx]
    }
    const cx = sx / subCount
    const cy = sy / subCount

    jitterDistances.length = 0
    for (let i = startOffset; i < recentRing.count; i++) {
      const idx = ringIndex(recentRing, i)
      jitterDistances.push(Math.hypot(recentRing.xs[idx] - cx, recentRing.ys[idx] - cy))
    }
    jitterDistances.sort((a, b) => a - b)
    liveJitterRadius = computePercentile(jitterDistances, 0.95)
  }

  function beginSettling(x: number, y: number, t: number) {
    phase = 'settling'
    clearRing(settleRing)
    ringPush(settleRing, x, y, t, true)
    settleEnterMs = t
    settleProgress = 0
    settlingElapsedMs = 0
  }

  function finalizeSettledSample(t: number, useRecentWindow: boolean) {
    const step = plan[currentStepIndex]
    if (!step) return

    let avgX = lastPoint.x
    let avgY = lastPoint.y
    if (useRecentWindow) {
      if (recentRing.count > 0) {
        const minT = ringLastT(recentRing) - settings.settleDurationMs
        let windowPoints = extractRingPoints(recentRing, minT)
        if (windowPoints.length === 0) {
          windowPoints = extractRingPoints(recentRing)
        }
        const weighted = computeWeightedSettledPoint(windowPoints, t, settings.stabilityRadius)
        avgX = weighted.x
        avgY = weighted.y
      }
    } else if (settleRing.count > 0) {
      const windowPoints = extractRingPoints(settleRing)
      const weighted = computeWeightedSettledPoint(windowPoints, t, settings.stabilityRadius)
      avgX = weighted.x
      avgY = weighted.y
    }

    const r = Math.hypot(avgX, avgY)
    const recorded: DeadzoneSample = {
      id: nextSampleId++,
      directionIndex: step.directionIndex,
      roundIndex: step.roundIndex,
      targetAngleDeg: step.targetAngleDeg,
      x: avgX,
      y: avgY,
      r,
      timestampMs: t,
      peakOuterRadius,
    }

    samples = [...samples, recorded]
    lastCapturedSampleId = recorded.id
    currentStepIndex++
    clearTransientState()

    if (currentStepIndex >= plan.length) {
      phase = 'completed'
      inOuterRing = false
      inTargetSector = false
    } else {
      phase = 'pull_out'
      evaluateTargetAlignment(lastPoint.x, lastPoint.y, lastRadius, false)
    }
  }

  /**
   * 检查当前 settleRing 窗口是否满足稳定条件；若不稳定则从头部滑动收缩
   */
  function stabilizeSettleWindow(): void {
    const rSq = settings.stabilityRadius * settings.stabilityRadius
    const spikeLimitSq = Math.max(rSq * 9, 0.08 * 0.08)

    for (let iter = 0; iter < 8 && settleRing.count >= 2; iter++) {
      const count = settleRing.count
      const maxOutliers = Math.floor(count * settings.settleSpikeTolerance)

      // 小样本阶段（count < 8 且未触发毛刺配额）用包围盒中点作为窗口中心，避免奇数帧对称交替抖动拉偏质心
      let cx = settleRing.sumX / count
      let cy = settleRing.sumY / count
      if (count < 8 && maxOutliers === 0) {
        let minX = Infinity
        let maxX = -Infinity
        let minY = Infinity
        let maxY = -Infinity
        for (let i = 0; i < count; i++) {
          const idx = ringIndex(settleRing, i)
          const px = settleRing.xs[idx]
          const py = settleRing.ys[idx]
          if (px < minX) minX = px
          if (px > maxX) maxX = px
          if (py < minY) minY = py
          if (py > maxY) maxY = py
        }
        cx = (minX + maxX) * 0.5
        cy = (minY + maxY) * 0.5
      }

      let outliers = 0
      let oldestOutlierOffset = -1
      for (let i = 0; i < count; i++) {
        const idx = ringIndex(settleRing, i)
        const dx = settleRing.xs[idx] - cx
        const dy = settleRing.ys[idx] - cy
        if (dx * dx + dy * dy > rSq) {
          outliers++
          if (oldestOutlierOffset < 0) {
            oldestOutlierOffset = i
          }
        }
      }

      let tailDrifted = false
      if (count >= 6) {
        const tailLen = Math.max(2, Math.floor(count * 0.15))
        let tx = 0
        let ty = 0
        let tailOutliers = 0
        for (let i = count - tailLen; i < count; i++) {
          const idx = ringIndex(settleRing, i)
          const px = settleRing.xs[idx]
          const py = settleRing.ys[idx]
          tx += px
          ty += py
          const dx = px - cx
          const dy = py - cy
          if (dx * dx + dy * dy > rSq) {
            tailOutliers++
          }
        }
        tx /= tailLen
        ty /= tailLen
        const tdx = tx - cx
        const tdy = ty - cy
        if (
          tdx * tdx + tdy * tdy > rSq &&
          tailOutliers >= Math.max(2, Math.ceil(tailLen * 0.6))
        ) {
          tailDrifted = true
        }
      }

      const lastIdx = ringIndex(settleRing, count - 1)
      const ldx = settleRing.xs[lastIdx] - cx
      const ldy = settleRing.ys[lastIdx] - cy
      const severeLatestJump =
        ldx * ldx + ldy * ldy > spikeLimitSq && (maxOutliers === 0 || outliers >= 2)

      const isStable = outliers <= maxOutliers && !tailDrifted && !severeLatestJump
      if (isStable) {
        return
      }

      if (oldestOutlierOffset >= 0) {
        ringDropHead(settleRing, Math.min(count - 1, oldestOutlierOffset + 1))
      } else {
        ringDropHead(settleRing, Math.max(1, Math.floor(count / 4)))
      }
    }

    // 若多轮收缩后仍无法收敛，保留最新帧作为新窗口起点
    if (settleRing.count >= 2) {
      const count = settleRing.count
      const cx = settleRing.sumX / count
      const cy = settleRing.sumY / count
      let outliers = 0
      for (let i = 0; i < count; i++) {
        const idx = ringIndex(settleRing, i)
        const dx = settleRing.xs[idx] - cx
        const dy = settleRing.ys[idx] - cy
        if (dx * dx + dy * dy > rSq) outliers++
      }
      if (outliers > Math.floor(count * settings.settleSpikeTolerance)) {
        ringKeepLastOne(settleRing)
      }
    }
  }

  function evaluateSettling(nowMs: number): void {
    const elapsed = Math.max(0, nowMs - ringFirstT(settleRing))
    settleProgress = clamp(elapsed / settings.settleDurationMs, 0, 1)
    settlingElapsedMs = Math.max(0, nowMs - settleEnterMs)

    if (elapsed >= settings.settleDurationMs) {
      finalizeSettledSample(nowMs, false)
      return
    }

    if (settings.settleTimeoutMs > 0 && settlingElapsedMs >= settings.settleTimeoutMs) {
      finalizeSettledSample(nowMs, true)
    }
  }

  function updateSettings(next: DeadzoneSettings) {
    const normalized = normalizeSettings(next)
    const structuralChanged =
      normalized.stick !== settings.stick ||
      normalized.directionCount !== settings.directionCount ||
      normalized.repeatsPerDirection !== settings.repeatsPerDirection ||
      normalized.sequenceMode !== settings.sequenceMode

    settings = normalized

    if (structuralChanged || phase === 'idle') {
      plan = buildTestPlan(
        settings.directionCount,
        settings.repeatsPerDirection,
        settings.sequenceMode,
      )
      if (structuralChanged && phase !== 'idle') {
        phase = 'idle'
        currentStepIndex = 0
        samples = []
        lastCapturedSampleId = null
        clearTransientState()
        clearCenterMonitoring()
      }
    }
  }

  function start() {
    plan = buildTestPlan(
      settings.directionCount,
      settings.repeatsPerDirection,
      settings.sequenceMode,
    )
    samples = []
    nextSampleId = 1
    lastCapturedSampleId = null
    currentStepIndex = 0
    clearTransientState()
    phase = plan.length > 0 ? 'pull_out' : 'completed'
    evaluateTargetAlignment(lastPoint.x, lastPoint.y, lastRadius, false)
  }

  function reset() {
    phase = 'idle'
    currentStepIndex = 0
    samples = []
    lastCapturedSampleId = null
    clearTransientState()
    clearCenterMonitoring()
    inOuterRing = false
    inTargetSector = false
  }

  function undoLast(): boolean {
    if (samples.length === 0) return false
    samples = samples.slice(0, -1)
    currentStepIndex = samples.length
    lastCapturedSampleId = samples.length > 0 ? samples[samples.length - 1].id : null
    clearTransientState()
    phase = 'pull_out'
    evaluateTargetAlignment(lastPoint.x, lastPoint.y, lastRadius, false)
    return true
  }

  function forceSettle(nowMs?: number): boolean {
    if (phase !== 'settling') return false
    const t =
      typeof nowMs === 'number' && Number.isFinite(nowMs)
        ? nowMs
        : lastTimestampMs || ringLastT(settleRing) || settleEnterMs
    finalizeSettledSample(t, true)
    return true
  }

  function setConnected(connected: boolean) {
    if (connected) return
    clearCenterMonitoring()
    if (
      phase === 'pull_out' ||
      phase === 'hold_outer' ||
      phase === 'wait_release' ||
      phase === 'settling'
    ) {
      clearTransientState()
      phase = 'paused_disconnected'
    }
  }

  function resume() {
    if (phase !== 'paused_disconnected') return
    clearTransientState()
    clearCenterMonitoring()
    phase = currentStepIndex < plan.length ? 'pull_out' : 'completed'
    evaluateTargetAlignment(lastPoint.x, lastPoint.y, lastRadius, false)
  }

  function pushSample(input: TimedStickInput) {
    const x = Number.isFinite(input.x) ? clamp(input.x, -1.5, 1.5) : 0
    const y = Number.isFinite(input.y) ? clamp(input.y, -1.5, 1.5) : 0
    const t = Number.isFinite(input.t) ? input.t : 0
    const r = Math.hypot(x, y)

    lastPoint = { x, y }
    lastRadius = r
    lastTimestampMs = t

    if (phase === 'paused_disconnected') {
      inOuterRing = false
      inTargetSector = false
      return
    }

    // 独立追踪中心区采样以实时测量摇杆静止抖动幅度
    if (r < ENGINE_CONSTANTS.releaseThreshold) {
      ringPush(recentRing, x, y, t, false)
      const windowMs = Math.max(400, settings.settleDurationMs)
      ringTrimOlderThan(recentRing, t - windowMs)
      if (!inBatch) {
        recomputeLiveJitter()
      }
    } else {
      clearCenterMonitoring()
    }

    if (phase === 'idle' || phase === 'completed') {
      inOuterRing = false
      inTargetSector = false
      return
    }

    if (phase === 'pull_out') {
      evaluateTargetAlignment(x, y, r, false)
      if (inOuterRing && inTargetSector) {
        phase = 'hold_outer'
        holdStartMs = t
        holdProgress = 0
        peakOuterRadius = r
      }
      return
    }

    if (phase === 'hold_outer') {
      if (r > peakOuterRadius) peakOuterRadius = r
      evaluateTargetAlignment(x, y, r, true)
      if (!inOuterRing || !inTargetSector) {
        phase = 'pull_out'
        holdStartMs = 0
        holdProgress = 0
        peakOuterRadius = 0
        return
      }
      const elapsed = Math.max(0, t - holdStartMs)
      holdProgress = clamp(elapsed / ENGINE_CONSTANTS.holdDurationMs, 0, 1)
      if (elapsed >= ENGINE_CONSTANTS.holdDurationMs) {
        phase = 'wait_release'
        holdProgress = 1
      }
      return
    }

    if (phase === 'wait_release') {
      if (r > peakOuterRadius) peakOuterRadius = r
      evaluateTargetAlignment(x, y, r, false)
      if (r < ENGINE_CONSTANTS.releaseThreshold) {
        beginSettling(x, y, t)
      }
      return
    }

    if (phase === 'settling') {
      if (r >= ENGINE_CONSTANTS.releaseThreshold) {
        phase = 'wait_release'
        clearSettlingState()
        return
      }

      ringPush(settleRing, x, y, t, true)
      stabilizeSettleWindow()
      evaluateSettling(t)
    }
  }

  function pushBatch(inputs: readonly TimedStickInput[]) {
    if (inputs.length === 0) return
    inBatch = true
    try {
      for (let i = 0; i < inputs.length; i++) {
        pushSample(inputs[i])
      }
    } finally {
      inBatch = false
    }
    if (recentRing.count > 0 && phase !== 'paused_disconnected') {
      recomputeLiveJitter()
    }
  }

  function tick(nowMs: number) {
    if (!Number.isFinite(nowMs)) return
    lastTimestampMs = Math.max(lastTimestampMs, nowMs)

    if (phase === 'hold_outer') {
      const elapsed = Math.max(0, nowMs - holdStartMs)
      holdProgress = clamp(elapsed / ENGINE_CONSTANTS.holdDurationMs, 0, 1)
      if (elapsed >= ENGINE_CONSTANTS.holdDurationMs) {
        phase = 'wait_release'
        holdProgress = 1
      }
      return
    }

    if (phase === 'settling') {
      evaluateSettling(nowMs)
    }
  }

  function getSnapshot(): DeadzoneSessionSnapshot {
    return {
      phase,
      currentStepIndex,
      totalSteps: plan.length,
      currentStep: getCurrentStep(),
      holdProgress,
      settleProgress,
      liveJitterRadius,
      settlingElapsedMs,
      inTargetSector,
      inOuterRing,
      lastPoint: { ...lastPoint },
      lastRadius,
      samples,
      lastCapturedSampleId,
    }
  }

  return {
    getSettings: () => ({ ...settings }),
    getSnapshot,
    updateSettings,
    start,
    reset,
    undoLast,
    forceSettle,
    setConnected,
    resume,
    pushSample,
    pushBatch,
    tick,
  }
}
