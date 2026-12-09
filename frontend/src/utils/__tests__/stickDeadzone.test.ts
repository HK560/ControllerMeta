import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

import {
  DEFAULT_DEADZONE_SETTINGS,
  type DeadzoneSample,
} from '../../tools/items/stick-deadzone/types.ts'
import { createDeadzoneSession } from '../../tools/items/stick-deadzone/engine.ts'
import {
  buildDeadzoneReportJson,
  formatExportFilename,
} from '../../tools/items/stick-deadzone/exportReport.ts'
import {
  angularDistanceDeg,
  buildTestPlan,
  computeAutoViewRadius,
  computeConvexHull,
  computeDeadzoneSummary,
  computePercentile,
  computePolygonArea,
  computeRecommendedStabilityRadius,
  computeWeightedSettledPoint,
  generateDirections,
  loadDeadzoneSettings,
  normalizeSettings,
  saveDeadzoneSettings,
} from '../../tools/items/stick-deadzone/math.ts'

test('generateDirections produces clockwise clock-face angles starting from 12 oclock (90 deg)', () => {
  const dirs4 = generateDirections(4)
  assert.deepEqual(
    dirs4.map((d) => d.angleDeg),
    [90, 0, 270, 180],
  )
  assert.equal(dirs4[0].toleranceDeg, 25)

  const dirs8 = generateDirections(8)
  assert.deepEqual(
    dirs8.map((d) => d.angleDeg),
    [90, 45, 0, 315, 270, 225, 180, 135],
  )
  assert.equal(dirs8[0].toleranceDeg, 18)

  const dirs12 = generateDirections(12)
  assert.deepEqual(
    dirs12.map((d) => d.angleDeg),
    [90, 60, 30, 0, 330, 300, 270, 240, 210, 180, 150, 120],
  )
  assert.equal(dirs12[0].toleranceDeg, 12)
})

test('angularDistanceDeg handles 0/360 wrap-around safely', () => {
  assert.equal(angularDistanceDeg(0, 359), 1)
  assert.equal(angularDistanceDeg(355, 10), 15)
  assert.equal(angularDistanceDeg(90, 270), 180)
  assert.equal(angularDistanceDeg(-10, 10), 20)
})

test('buildTestPlan supports round-robin and per-direction ordering', () => {
  const rr = buildTestPlan(4, 2, 'round-robin')
  assert.equal(rr.length, 8)
  assert.deepEqual(
    rr.map((s) => `${s.roundIndex}:${s.directionIndex}`),
    ['0:0', '0:1', '0:2', '0:3', '1:0', '1:1', '1:2', '1:3'],
  )

  const pd = buildTestPlan(4, 2, 'per-direction')
  assert.equal(pd.length, 8)
  assert.deepEqual(
    pd.map((s) => `${s.roundIndex}:${s.directionIndex}`),
    ['0:0', '1:0', '0:1', '1:1', '0:2', '1:2', '0:3', '1:3'],
  )
})

test('DEFAULT_DEADZONE_SETTINGS matches expected defaults', () => {
  assert.deepEqual(DEFAULT_DEADZONE_SETTINGS, {
    stick: 'left',
    directionCount: 8,
    repeatsPerDirection: 2,
    sequenceMode: 'round-robin',
    outerThreshold: 0.9,
    settleDurationMs: 400,
    stabilityRadius: 0.012,
    settleSpikeTolerance: 0.05,
    settleTimeoutMs: 0,
    safetyMargin: 0.005,
    showAxialBox: true,
    showTrail: true,
  })
})

test('normalizeSettings clamps out-of-range fields, supports legacy JSON, and persists cleanly', () => {
  const normalized = normalizeSettings({
    stick: 'right',
    directionCount: 99,
    repeatsPerDirection: 42,
    sequenceMode: 'per-direction',
    outerThreshold: 0.2,
    settleDurationMs: 5000,
    stabilityRadius: 0.5,
    settleSpikeTolerance: 0.9,
    settleTimeoutMs: 99999,
    safetyMargin: -1,
    showAxialBox: false,
    showTrail: false,
  })
  assert.equal(normalized.stick, 'right')
  assert.equal(normalized.directionCount, DEFAULT_DEADZONE_SETTINGS.directionCount)
  assert.equal(normalized.repeatsPerDirection, 10)
  assert.equal(normalized.sequenceMode, 'per-direction')
  assert.equal(normalized.outerThreshold, 0.8)
  assert.equal(normalized.settleDurationMs, 1500)
  assert.equal(normalized.stabilityRadius, 0.1)
  assert.equal(normalized.settleSpikeTolerance, 0.25)
  assert.equal(normalized.settleTimeoutMs, 5000)
  assert.equal(normalized.safetyMargin, 0)
  assert.equal(normalized.showAxialBox, false)
  assert.equal(normalized.showTrail, false)

  // 向后兼容缺少新字段的旧版存储对象，且 <= 0 的超时配置归为关闭 (0)
  const legacy = normalizeSettings({
    stick: 'left',
    directionCount: 8,
    repeatsPerDirection: 2,
    sequenceMode: 'round-robin',
    outerThreshold: 0.9,
    settleDurationMs: 100,
    stabilityRadius: 0.008,
    settleTimeoutMs: 0,
    safetyMargin: 0.005,
  })
  assert.equal(legacy.settleDurationMs, 150)
  assert.equal(legacy.stabilityRadius, 0.008)
  assert.equal(legacy.settleSpikeTolerance, DEFAULT_DEADZONE_SETTINGS.settleSpikeTolerance)
  assert.equal(legacy.settleTimeoutMs, 0)

  const smallTimeout = normalizeSettings({ settleTimeoutMs: 500 })
  assert.equal(smallTimeout.settleTimeoutMs, 1000)

  const backing = new Map<string, string>()
  const fakeStorage = {
    getItem: (k: string) => backing.get(k) ?? null,
    setItem: (k: string, v: string) => {
      backing.set(k, v)
    },
  }
  saveDeadzoneSettings(normalized, fakeStorage)
  const reloaded = loadDeadzoneSettings(fakeStorage)
  assert.deepEqual(reloaded, normalized)
})

test('computeConvexHull handles empty, single, duplicate, collinear, and polygon point sets', () => {
  assert.deepEqual(computeConvexHull([]), [])
  assert.deepEqual(computeConvexHull([{ x: 0.01, y: 0.02 }]), [{ x: 0.01, y: 0.02 }])
  assert.deepEqual(
    computeConvexHull([
      { x: 0.01, y: 0.01 },
      { x: 0.01, y: 0.01 },
    ]),
    [{ x: 0.01, y: 0.01 }],
  )

  // 共线点集：只保留两端点，不产出 NaN
  const collinear = computeConvexHull([
    { x: 0, y: 0 },
    { x: 0.02, y: 0.02 },
    { x: 0.05, y: 0.05 },
  ])
  assert.equal(collinear.length, 2)
  assert.equal(computePolygonArea(collinear), 0)

  // 含内部点的正方形
  const squareWithInterior = computeConvexHull([
    { x: 0, y: 0 },
    { x: 0.1, y: 0 },
    { x: 0.1, y: 0.1 },
    { x: 0, y: 0.1 },
    { x: 0.05, y: 0.05 },
    { x: 0.02, y: 0.08 },
  ])
  assert.equal(squareWithInterior.length, 4)
  assert.ok(Math.abs(computePolygonArea(squareWithInterior) - 0.01) < 1e-9)
})

test('computeDeadzoneSummary computes rMax, rRecommended, centroid, axial, P95, and per-direction metrics', () => {
  const samples: DeadzoneSample[] = [
    { id: 1, directionIndex: 0, roundIndex: 0, targetAngleDeg: 90, x: 0.03, y: 0.04, r: 0.05, timestampMs: 100, peakOuterRadius: 0.99 },
    { id: 2, directionIndex: 1, roundIndex: 0, targetAngleDeg: 0, x: 0.06, y: 0.0, r: 0.06, timestampMs: 200, peakOuterRadius: 0.98 },
    { id: 3, directionIndex: 2, roundIndex: 0, targetAngleDeg: 270, x: -0.02, y: -0.04, r: Math.hypot(-0.02, -0.04), timestampMs: 300, peakOuterRadius: 0.97 },
    { id: 4, directionIndex: 3, roundIndex: 0, targetAngleDeg: 180, x: -0.01, y: 0.0, r: 0.01, timestampMs: 400, peakOuterRadius: 0.99 },
  ]

  const summary = computeDeadzoneSummary(samples, {
    directionCount: 4,
    repeatsPerDirection: 1,
    safetyMargin: 0.01,
  })

  assert.equal(summary.sampleCount, 4)
  assert.ok(Math.abs(summary.rMax - 0.06) < 1e-9)
  assert.ok(Math.abs(summary.rRecommended - 0.07) < 1e-9)
  assert.ok(Math.abs(summary.axialX - 0.06) < 1e-9)
  assert.ok(Math.abs(summary.axialY - 0.04) < 1e-9)
  assert.ok(Math.abs(summary.centroid.x - 0.015) < 1e-9)
  assert.ok(Math.abs(summary.centroid.y - 0.0) < 1e-9)
  assert.ok(Math.abs(summary.centroid.offset - 0.015) < 1e-9)
  assert.equal(summary.convexHull.length, 4)
  assert.equal(summary.directions.length, 4)
  assert.equal(summary.directions[1].completedCount, 1)
  assert.ok(Math.abs(summary.directions[1].rMax - 0.06) < 1e-9)

  // 安全余量叠加不得超过 1.0
  const extreme = computeDeadzoneSummary(
    [{ id: 1, directionIndex: 0, roundIndex: 0, targetAngleDeg: 90, x: 0.99, y: 0, r: 0.99, timestampMs: 1, peakOuterRadius: 1 }],
    { directionCount: 4, repeatsPerDirection: 1, safetyMargin: 0.05 },
  )
  assert.equal(extreme.rRecommended, 1)

  // 自动缩放下限为 0.05
  assert.equal(computeAutoViewRadius({ rMax: 0.01, rRecommended: 0.02 }), 0.05)
  assert.ok(Math.abs(computeAutoViewRadius({ rMax: 0.06, rRecommended: 0.07 }) - 0.07 * 1.35) < 1e-9)
  assert.ok(Math.abs(computePercentile([0.01, 0.02, 0.05, 0.1], 0.95) - 0.0925) < 1e-12)
})

test('deadzone engine completes full multi-direction cycle with anti-sweep and springback rejection', () => {
  const session = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    outerThreshold: 0.9,
    settleDurationMs: 400,
    stabilityRadius: 0.005,
  })

  session.start()
  assert.equal(session.getSnapshot().phase, 'pull_out')
  assert.equal(session.getSnapshot().currentStep?.targetAngleDeg, 90)

  // 1. 拉向错误方向（正右 0°）不应进入 hold_outer
  session.pushSample({ x: 0.95, y: 0, t: 100 })
  assert.equal(session.getSnapshot().phase, 'pull_out')

  // 2. 正上（90°）短暂扫过 80ms (< 120ms) 退出应回退至 pull_out
  session.pushSample({ x: 0, y: 0.95, t: 200 })
  assert.equal(session.getSnapshot().phase, 'hold_outer')
  session.pushSample({ x: 0, y: 0.95, t: 280 })
  assert.equal(session.getSnapshot().phase, 'hold_outer')
  session.pushSample({ x: 0, y: 0.6, t: 290 })
  assert.equal(session.getSnapshot().phase, 'pull_out')

  // 3. 完整保持 >= 120ms 进入 wait_release
  session.pushSample({ x: 0.02, y: 0.96, t: 400 })
  session.pushSample({ x: 0.01, y: 0.98, t: 530 })
  assert.equal(session.getSnapshot().phase, 'wait_release')

  // 4. 松手弹回出现反向过冲震荡：超过 stabilityRadius 时应重置计时
  session.pushSample({ x: 0, y: -0.18, t: 600 })
  assert.equal(session.getSnapshot().phase, 'settling')
  session.pushSample({ x: 0, y: 0.08, t: 700 }) // 震荡位移 0.26 > 0.005，重置起点为 700
  assert.equal(session.getSnapshot().settleProgress, 0)
  session.pushSample({ x: 0.01, y: 0.02, t: 800 }) // 重置起点为 800

  // 5. 真正稳定 400ms（抖动 <= 0.005）后取三因子加权平均坐标记录
  session.pushSample({ x: 0.012, y: 0.021, t: 1000 })
  assert.equal(session.getSnapshot().phase, 'settling')
  session.pushSample({ x: 0.011, y: 0.019, t: 1200 })

  const afterFirst = session.getSnapshot()
  assert.equal(afterFirst.samples.length, 1)
  assert.equal(afterFirst.phase, 'pull_out')
  assert.equal(afterFirst.currentStep?.targetAngleDeg, 0) // 下一方向：正右 0°
  const expectedWeighted = computeWeightedSettledPoint(
    [
      { x: 0.01, y: 0.02, t: 800 },
      { x: 0.012, y: 0.021, t: 1000 },
      { x: 0.011, y: 0.019, t: 1200 },
    ],
    1200,
    0.005,
  )
  assert.ok(Math.abs(afterFirst.samples[0].x - expectedWeighted.x) < 1e-12)
  assert.ok(Math.abs(afterFirst.samples[0].y - expectedWeighted.y) < 1e-12)
  // 末尾稳定帧 (0.011, 0.019) 权重大于起始帧 (0.010, 0.020)
  const plainAvgX = (0.01 + 0.012 + 0.011) / 3
  assert.ok(afterFirst.samples[0].x >= plainAvgX - 1e-4)

  // 6. 零噪声静止手柄：仅发送进入点，后续无新报文时由 tick(nowMs) 推动完成
  const remainingDirs: Array<{ x: number; y: number; restX: number; restY: number }> = [
    { x: 0.98, y: 0, restX: 0.03, restY: 0.0 },     // 右 0°
    { x: 0, y: -0.97, restX: 0.0, restY: -0.04 },   // 下 270°
    { x: -0.96, y: 0, restX: -0.02, restY: 0.01 },  // 左 180°
  ]
  let t = 2000
  for (const dir of remainingDirs) {
    session.pushSample({ x: dir.x, y: dir.y, t })
    session.tick(t + 130) // 零噪声拉满靠 tick 完成 hold_outer
    assert.equal(session.getSnapshot().phase, 'wait_release')
    session.pushSample({ x: dir.restX, y: dir.restY, t: t + 200 })
    assert.equal(session.getSnapshot().phase, 'settling')
    session.tick(t + 605) // 零噪声静止靠 tick 完成 settling
    t += 1000
  }

  const finalSnap = session.getSnapshot()
  assert.equal(finalSnap.phase, 'completed')
  assert.equal(finalSnap.samples.length, 4)

  // 7. 完成后撤销最后一条，回到第 4 步（左 180°）重新采样
  assert.equal(session.undoLast(), true)
  const afterUndo = session.getSnapshot()
  assert.equal(afterUndo.phase, 'pull_out')
  assert.equal(afterUndo.samples.length, 3)
  assert.equal(afterUndo.currentStep?.targetAngleDeg, 180)
})

test('deadzone engine pauses on disconnect preserving samples and resumes cleanly', () => {
  const session = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 300,
  })
  session.start()
  session.pushSample({ x: 0, y: 0.95, t: 100 })
  session.tick(250)
  session.pushSample({ x: 0.01, y: 0.01, t: 300 })
  session.tick(620)
  assert.equal(session.getSnapshot().samples.length, 1)

  // 第二步中途断连
  session.pushSample({ x: 0.95, y: 0, t: 700 })
  assert.equal(session.getSnapshot().phase, 'hold_outer')
  session.setConnected(false)
  assert.equal(session.getSnapshot().phase, 'paused_disconnected')
  assert.equal(session.getSnapshot().samples.length, 1)

  // 断连期间输入被忽略
  session.pushSample({ x: 0.95, y: 0, t: 900 })
  assert.equal(session.getSnapshot().phase, 'paused_disconnected')

  // 重连恢复到第 2 步 pull_out
  session.resume()
  assert.equal(session.getSnapshot().phase, 'pull_out')
  assert.equal(session.getSnapshot().currentStepIndex, 1)
  assert.equal(session.getSnapshot().samples.length, 1)
})

test('deadzone engine handles symmetric oscillation without ping-pong resets', () => {
  const session = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 400,
    stabilityRadius: 0.012,
    settleSpikeTolerance: 0,
  })
  session.start()
  session.pushSample({ x: 0, y: 0.96, t: 100 })
  session.tick(240)
  assert.equal(session.getSnapshot().phase, 'wait_release')

  // 围绕 (0.01, 0.02) 以 ±0.010（峰峰值 0.020）高频交替抖动：
  // 相对单点锚点会不断触发 0.020 > 0.012 的乒乓重置，但基于质心应稳定过检
  const batch = []
  for (let i = 0; i <= 42; i++) {
    const sign = i % 2 === 0 ? 1 : -1
    batch.push({
      x: 0.01 + sign * 0.008,
      y: 0.02 + sign * 0.006, // 半径 sqrt(0.008^2 + 0.006^2) = 0.010 <= 0.012
      t: 300 + i * 10,
    })
  }
  session.pushBatch(batch)

  const snap = session.getSnapshot()
  assert.equal(snap.samples.length, 1)
  assert.equal(snap.phase, 'pull_out')
  assert.ok(Math.abs(snap.samples[0].x - 0.01) < 0.002)
  assert.ok(Math.abs(snap.samples[0].y - 0.02) < 0.002)
})

test('deadzone engine tolerates isolated ADC spikes while blocking tail finger drift', () => {
  const pushOuterAndRelease = (session: ReturnType<typeof createDeadzoneSession>, startT: number) => {
    session.pushSample({ x: 0, y: 0.96, t: startT })
    session.tick(startT + 140)
    assert.equal(session.getSnapshot().phase, 'wait_release')
  }

  // 1. 允许 5% 毛刺：41 帧中出现 1 帧单点尖峰（约 2.4%）不应重置计时
  const tolerant = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 400,
    stabilityRadius: 0.01,
    settleSpikeTolerance: 0.05,
  })
  tolerant.start()
  pushOuterAndRelease(tolerant, 100)

  const noisyFrames = []
  for (let i = 0; i <= 40; i++) {
    const isSpike = i === 25
    noisyFrames.push({
      x: isSpike ? 0.045 : 0.005,
      y: isSpike ? 0.045 : 0.005,
      t: 300 + i * 10,
    })
  }
  tolerant.pushBatch(noisyFrames)
  assert.equal(tolerant.getSnapshot().samples.length, 1)

  // 2. 毛刺容忍为 0 时：同款单帧尖峰会重置窗口导致 300~700ms 内无法完成
  const strict = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 400,
    stabilityRadius: 0.01,
    settleSpikeTolerance: 0,
  })
  strict.start()
  pushOuterAndRelease(strict, 100)
  strict.pushBatch(noisyFrames)
  assert.equal(strict.getSnapshot().samples.length, 0)
  assert.equal(strict.getSnapshot().phase, 'settling')

  // 3. 收尾阶段尾部持续漂移（如手指再次碰推摇杆）应被尾部均值守卫拦截
  const tailDrift = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 400,
    stabilityRadius: 0.01,
    settleSpikeTolerance: 0.25,
  })
  tailDrift.start()
  pushOuterAndRelease(tailDrift, 100)
  const driftFrames = []
  for (let i = 0; i <= 40; i++) {
    const drifting = i >= 35 // 最后 6 帧发生整体偏移，即使 <= 25% 比例也不得放行
    driftFrames.push({
      x: drifting ? 0.04 : 0.0,
      y: drifting ? 0.04 : 0.0,
      t: 300 + i * 10,
    })
  }
  tailDrift.pushBatch(driftFrames)
  assert.equal(tailDrift.getSnapshot().samples.length, 0)
  assert.equal(tailDrift.getSnapshot().phase, 'settling')
})

test('deadzone engine supports settleTimeoutMs auto-pass and manual forceSettle()', () => {
  // 1. 开启超时自动过检：持续剧烈抖动在达到 settleTimeoutMs 后应取最近窗口均值落盘
  const autoPass = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 400,
    stabilityRadius: 0.004,
    settleSpikeTolerance: 0,
    settleTimeoutMs: 1200,
  })
  autoPass.start()
  autoPass.pushSample({ x: 0, y: 0.96, t: 100 })
  autoPass.tick(240)

  const heavyJitter = []
  for (let i = 0; i <= 65; i++) {
    const sign = i % 2 === 0 ? 1 : -1
    heavyJitter.push({
      x: 0.02 + sign * 0.02,
      y: -0.01 + sign * 0.015,
      t: 300 + i * 20, // 持续到 1600ms (> 300 + 1200)
    })
  }
  autoPass.pushBatch(heavyJitter)
  const autoSnap = autoPass.getSnapshot()
  assert.equal(autoSnap.samples.length, 1)
  assert.equal(autoSnap.phase, 'pull_out')
  assert.ok(Math.abs(autoSnap.samples[0].x - 0.02) < 0.01)
  assert.ok(Math.abs(autoSnap.samples[0].y - -0.01) < 0.01)

  // 2. 关闭超时时保持 settling 并累积 settlingElapsedMs，手动 forceSettle() 立即记录
  const manual = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 400,
    stabilityRadius: 0.004,
    settleSpikeTolerance: 0,
    settleTimeoutMs: 0,
  })
  manual.start()
  manual.pushSample({ x: 0, y: 0.96, t: 100 })
  manual.tick(240)
  manual.pushBatch(heavyJitter)

  const stalledSnap = manual.getSnapshot()
  assert.equal(stalledSnap.samples.length, 0)
  assert.equal(stalledSnap.phase, 'settling')
  assert.ok(stalledSnap.settlingElapsedMs >= 1200)
  assert.ok(stalledSnap.liveJitterRadius > 0.015)

  const recommended = computeRecommendedStabilityRadius(stalledSnap.liveJitterRadius)
  assert.ok(recommended >= Math.ceil(stalledSnap.liveJitterRadius * 1.35 * 1000) / 1000 - 1e-9)
  assert.equal(computeRecommendedStabilityRadius(0), DEFAULT_DEADZONE_SETTINGS.stabilityRadius)

  assert.equal(manual.forceSettle(1700), true)
  const forcedSnap = manual.getSnapshot()
  assert.equal(forcedSnap.samples.length, 1)
  assert.equal(forcedSnap.phase, 'pull_out')
  assert.equal(forcedSnap.currentStep?.targetAngleDeg, 0)
  // 非 settling 阶段调用 forceSettle 应安全返回 false
  assert.equal(manual.forceSettle(1800), false)
})

test('computeWeightedSettledPoint applies duration, recency, and robust spike suppression', () => {
  // 1. 退化边界：空集、单点、零跨度时间戳均应无 NaN
  assert.deepEqual(computeWeightedSettledPoint([], 1000, 0.01), { x: 0, y: 0 })
  assert.deepEqual(computeWeightedSettledPoint([{ x: 0.02, y: -0.01, t: 500 }], 900, 0.01), {
    x: 0.02,
    y: -0.01,
  })
  const sameTime = computeWeightedSettledPoint(
    [
      { x: 0.01, y: 0.01, t: 500 },
      { x: 0.02, y: 0.02, t: 500 },
      { x: 0.015, y: 0.015, t: 500 },
    ],
    500,
    0.01,
  )
  assert.ok(Number.isFinite(sameTime.x) && Number.isFinite(sameTime.y))

  // 2. 停留时长加权：前期 50ms 密集微抖 + 后期 350ms 静默停报，结果应贴近长期静止点
  const durationWeighted = computeWeightedSettledPoint(
    [
      { x: 0.03, y: 0.03, t: 0 },
      { x: 0.03, y: 0.03, t: 10 },
      { x: 0.03, y: 0.03, t: 20 },
      { x: 0.03, y: 0.03, t: 30 },
      { x: 0.03, y: 0.03, t: 40 },
      { x: 0.01, y: 0.01, t: 50 },
    ],
    400,
    0.012,
  )
  assert.ok(durationWeighted.x < 0.013, `expected durationWeighted.x < 0.013, got ${durationWeighted.x}`)
  assert.ok(durationWeighted.y < 0.013, `expected durationWeighted.y < 0.013, got ${durationWeighted.y}`)

  // 3. 稳态时序加权：等间隔单调微敛序列，加权中心更靠近末尾坐标
  const recencyWeighted = computeWeightedSettledPoint(
    [
      { x: 0.03, y: 0.0, t: 0 },
      { x: 0.025, y: 0.0, t: 100 },
      { x: 0.02, y: 0.0, t: 200 },
      { x: 0.015, y: 0.0, t: 300 },
      { x: 0.01, y: 0.0, t: 400 },
    ],
    400,
    0.02,
  )
  assert.ok(recencyWeighted.x < 0.0195, `expected recencyWeighted.x < 0.0195, got ${recencyWeighted.x}`)

  // 4. 抗毛刺鲁棒核：状态机在允许 5% 毛刺时，单帧尖峰对最终记录点的影响显著小于等权均值 (< 0.0002)
  const session = createDeadzoneSession({
    ...DEFAULT_DEADZONE_SETTINGS,
    directionCount: 4,
    repeatsPerDirection: 1,
    settleDurationMs: 400,
    stabilityRadius: 0.01,
    settleSpikeTolerance: 0.05,
  })
  session.start()
  session.pushSample({ x: 0, y: 0.96, t: 100 })
  session.tick(240)
  const spikeBatch = []
  for (let i = 0; i <= 40; i++) {
    const isSpike = i === 25
    spikeBatch.push({
      x: isSpike ? 0.055 : 0.005,
      y: isSpike ? 0.055 : 0.005,
      t: 300 + i * 10,
    })
  }
  session.pushBatch(spikeBatch)
  const snap = session.getSnapshot()
  assert.equal(snap.samples.length, 1)
  assert.ok(Math.abs(snap.samples[0].x - 0.005) < 0.0002)
  assert.ok(Math.abs(snap.samples[0].y - 0.005) < 0.0002)
})

test('buildDeadzoneReportJson produces schemaVersion 1 report and formatted filename', () => {
  const samples: DeadzoneSample[] = [
    { id: 1, directionIndex: 0, roundIndex: 0, targetAngleDeg: 90, x: 0.02, y: 0.04, r: Math.hypot(0.02, 0.04), timestampMs: 1000.4, peakOuterRadius: 0.985 },
    { id: 2, directionIndex: 1, roundIndex: 0, targetAngleDeg: 0, x: 0.05, y: -0.01, r: Math.hypot(0.05, -0.01), timestampMs: 2000.7, peakOuterRadius: 0.992 },
  ]
  const settings = { ...DEFAULT_DEADZONE_SETTINGS, directionCount: 4 as const, repeatsPerDirection: 1 }
  const summary = computeDeadzoneSummary(samples, settings)
  const report = buildDeadzoneReportJson({
    device: { id: 'dev-1', name: 'DualSense', dataSource: 'auto' },
    settings,
    summary,
    samples,
    generatedAt: '2026-12-03T12:00:00.000Z',
  })

  assert.equal(report.schemaVersion, 1)
  assert.equal(report.tool, 'stick-deadzone')
  assert.equal(report.device.name, 'DualSense')
  assert.equal(report.summary.sampleCount, 2)
  assert.ok(report.summary.rMax > 0.05)
  assert.ok(report.summary.rRecommended > report.summary.rMax)
  assert.equal(report.directions.length, 4)
  assert.equal(report.samples.length, 2)
  assert.equal(report.samples[0].timestampMs, 1000)

  const filename = formatExportFilename('right', new Date(2026, 11, 3, 9, 5, 7))
  assert.equal(filename, 'stick-deadzone-right-20261203-090507.png')
})

test('stick-deadzone i18n keys match across zh, en, and ja and cover all UI references', () => {
  const __dirname = path.dirname(fileURLToPath(import.meta.url))
  const localesDir = path.resolve(__dirname, '../../i18n/locales')
  const toolDir = path.resolve(__dirname, '../../tools/items/stick-deadzone')

  const zh = JSON.parse(fs.readFileSync(path.join(localesDir, 'zh.json'), 'utf8'))
  const en = JSON.parse(fs.readFileSync(path.join(localesDir, 'en.json'), 'utf8'))
  const ja = JSON.parse(fs.readFileSync(path.join(localesDir, 'ja.json'), 'utf8'))

  const zhKeys = Object.keys(zh.tools?.items?.stick_deadzone ?? {}).sort()
  const enKeys = Object.keys(en.tools?.items?.stick_deadzone ?? {}).sort()
  const jaKeys = Object.keys(ja.tools?.items?.stick_deadzone ?? {}).sort()

  assert.ok(zhKeys.length > 40, 'expected stick_deadzone i18n keys to be populated')
  assert.deepEqual(enKeys, zhKeys, 'en.json stick_deadzone keys must match zh.json')
  assert.deepEqual(jaKeys, zhKeys, 'ja.json stick_deadzone keys must match zh.json')

  // 校验代码中静态引用的 tools.items.stick_deadzone.<key> 全部存在于三语字典
  const filesToScan = [
    path.join(toolDir, 'manifest.ts'),
    path.join(toolDir, 'StickDeadzoneTool.vue'),
    path.join(toolDir, 'components/StickDeadzoneCanvas.vue'),
  ]
  const zhKeySet = new Set(zhKeys)
  for (const file of filesToScan) {
    const src = fs.readFileSync(file, 'utf8')
    for (const match of src.matchAll(/tools\.items\.stick_deadzone\.([a-z0-9_]+)/g)) {
      const key = match[1]
      assert.ok(zhKeySet.has(key), `Missing i18n key tools.items.stick_deadzone.${key} referenced in ${path.basename(file)}`)
    }
    // 校验所有方向 labelKey 均存在
    if (file.endsWith('.vue')) {
      assert.doesNotMatch(src, /\s:?title=/, `${path.basename(file)} must use CsTooltip instead of native title attribute`)
    }
  }
})

test('stick-deadzone frontend registry and C++ ToolRegistry whitelist are synchronized', () => {
  const __dirname = path.dirname(fileURLToPath(import.meta.url))
  const frontendRegistryPath = path.resolve(__dirname, '../../tools/registry.ts')
  const manifestPath = path.resolve(__dirname, '../../tools/items/stick-deadzone/manifest.ts')
  const backendRegistryPath = path.resolve(__dirname, '../../../../src/tools/ToolRegistry.cpp')
  const toolWindowManagerPath = path.resolve(__dirname, '../../../../src/tools/ToolWindowManager.cpp')

  const feSrc = fs.readFileSync(frontendRegistryPath, 'utf8')
  const manifestSrc = fs.readFileSync(manifestPath, 'utf8')
  const beSrc = fs.readFileSync(backendRegistryPath, 'utf8')
  const mgrSrc = fs.readFileSync(toolWindowManagerPath, 'utf8')

  assert.match(feSrc, /stickDeadzoneManifest/, 'frontend registry must include stickDeadzoneManifest')
  assert.match(beSrc, /id\s*=\s*"stick-deadzone"/, 'C++ ToolRegistry must register stick-deadzone')
  assert.match(beSrc, /kToolSubGamepadStream/, 'C++ ToolRegistry must allow kToolSubGamepadStream for stick-deadzone')
  assert.match(manifestSrc, /defaultWidth:\s*960/, 'manifest defaultWidth should be 960')
  assert.match(manifestSrc, /defaultHeight:\s*640/, 'manifest defaultHeight should be 640')
  assert.match(beSrc, /stickDeadzone\.defaultWidth\s*=\s*960/, 'C++ ToolRegistry defaultWidth should match manifest')
  assert.match(beSrc, /stickDeadzone\.defaultHeight\s*=\s*640/, 'C++ ToolRegistry defaultHeight should match manifest')
  assert.match(mgrSrc, /AdjustWindowRectExForDpi/, 'ToolWindowManager must scale tool window dimensions for DPI and frame')
})
