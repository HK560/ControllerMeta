import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import {
  AUTO_SCALE_MAX_SAMPLES,
  AUTO_SCALE_SAMPLE_INTERVAL_MS,
  AVG_LINE_SAMPLE_INTERVAL_MS,
  applyLatencyDotSizeWheel,
  applyLatencyPan,
  applyLatencyResetView,
  applyLatencyWheelX,
  applyLatencyWheelY,
  computeAutoHzRangeFromSamples,
  computeLatencyAxisTicks,
  computeLatencyAxisZones,
  computeWindowAutoHzRange,
  computeWindowAverageHz,
  createLatencyViewportState,
  createStabilizedAutoHzState,
  createStabilizedAvgHzState,
  formatLatencyAvgHz,
  formatLatencyHzSpan,
  formatLatencyHzTick,
  formatLatencyRelativeOffset,
  formatLatencyTimeTick,
  formatLatencyWindowDuration,
  requestImmediateAutoHzSample,
  requestImmediateAvgHzSample,
  resetStabilizedAutoHzState,
  resetStabilizedAvgHzState,
  stepLatencyViewport,
  stepStabilizedAutoHzRange,
  stepStabilizedAvgHz,
  transitionStabilizedAutoHzFrom,
  type LatencyRingBufferLike,
} from '../latencyPlotScale.ts'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const repoRoot = path.resolve(__dirname, '../../../..')

function makeRingBuffer(
  entries: Array<{ t: number; v: number }>,
  capacity = Math.max(entries.length, 16),
  headOffset = 0
): LatencyRingBufferLike {
  const t = new Float64Array(capacity)
  const v = new Float64Array(capacity)
  const head = ((headOffset % capacity) + capacity) % capacity
  for (let i = 0; i < entries.length; i++) {
    const idx = (head + i) % capacity
    t[idx] = entries[i].t
    v[idx] = entries[i].v
  }
  return { t, v, head, count: entries.length, capacity }
}

test('ignores rare high-frequency spikes when auto-scaling 1000Hz stream', () => {
  const entries: Array<{ t: number; v: number }> = []
  for (let i = 0; i < 500; i++) {
    // 大部分样本在 990Hz ~ 1010Hz（约 1.0ms）
    const hz = 990 + (i % 21)
    entries.push({ t: 1000 + i, v: 1000 / hz })
  }
  // 注入 2 个 30,000Hz（~0.033ms）的极端毛刺点（占 0.4%，低于 1%）
  entries[100].v = 1000 / 30000
  entries[350].v = 1000 / 30000

  const buf = makeRingBuffer(entries, 1024)
  const range = computeWindowAutoHzRange(buf, 1500, 5000, new Float64Array(AUTO_SCALE_MAX_SAMPLES))

  assert.ok(range)
  assert.ok(range.maxHz < 1200, `expected spike-resistant maxHz < 1200, got ${range.maxHz}`)
  assert.ok(range.maxHz > 1010, `expected maxHz above main band, got ${range.maxHz}`)
  assert.ok(range.minHz < 990 && range.minHz >= 800, `unexpected minHz: ${range.minHz}`)
})

test('preserves 8000Hz jitter band while filtering extreme catch-up spikes', () => {
  const entries: Array<{ t: number; v: number }> = []
  for (let i = 0; i < 1000; i++) {
    // 8000Hz 手柄正常调度抖动分布在 7200Hz ~ 9000Hz
    const hz = 7200 + ((i * 37) % 1801)
    entries.push({ t: 5000 + i * 0.125, v: 1000 / hz })
  }
  // 注入少量 28,000Hz 毛刺
  entries[200].v = 1000 / 28000
  entries[700].v = 1000 / 28000

  const buf = makeRingBuffer(entries, 2048)
  const range = computeWindowAutoHzRange(buf, 5125, 5000, new Float64Array(AUTO_SCALE_MAX_SAMPLES))

  assert.ok(range)
  const span = range.maxHz - range.minHz
  const bandRatio = 1800 / span
  assert.ok(range.minHz >= 0 && range.minHz < 7200, `unexpected 8k minHz: ${range.minHz}`)
  assert.ok(range.maxHz > 9000 && range.maxHz < 16000, `unexpected 8k maxHz: ${range.maxHz}`)
  assert.ok(bandRatio >= 0.12 && bandRatio <= 0.35, `expected centered compact band ratio [0.12, 0.35], got ${bandRatio.toFixed(3)}`)
})

test('scales smoothly for 16000Hz streams without artificial ceiling', () => {
  const entries: Array<{ t: number; v: number }> = []
  for (let i = 0; i < 200; i++) {
    const hz = 15800 + (i % 401)
    entries.push({ t: 1000 + i * 0.0625, v: 1000 / hz })
  }

  const buf = makeRingBuffer(entries, 512)
  const range = computeWindowAutoHzRange(buf, 1020, 5000)

  assert.ok(range)
  assert.ok(range.maxHz > 16200 && range.maxHz < 18000, `unexpected 16k maxHz: ${range.maxHz}`)
  assert.ok(range.minHz < 15800 && range.minHz > 13000, `unexpected 16k minHz: ${range.minHz}`)
})

test('handles wrapped ring buffers and respects the active time window', () => {
  const entries: Array<{ t: number; v: number }> = []
  // 旧窗口外的数据：200Hz
  for (let i = 0; i < 60; i++) {
    entries.push({ t: i * 100, v: 5 })
  }
  // 当前窗口内 [10000, 15000] 的数据：4000Hz
  for (let i = 0; i < 60; i++) {
    entries.push({ t: 10000 + i * 50, v: 0.25 })
  }
  // 未来（超过 now）的数据：500Hz
  for (let i = 0; i < 20; i++) {
    entries.push({ t: 16000 + i * 50, v: 2 })
  }

  // 故意让 ring buffer 跨越数组末尾回绕
  const buf = makeRingBuffer(entries, 160, 120)
  const range = computeWindowAutoHzRange(buf, 15000, 5000)

  assert.ok(range)
  assert.ok(range.maxHz > 4000 && range.maxHz < 4500, `expected ~4200Hz, got ${range.maxHz}`)
  assert.ok(range.minHz > 3500 && range.minHz < 4000, `expected ~3700Hz, got ${range.minHz}`)
})

test('falls back to exact min/max for small sample counts and returns null when empty', () => {
  const small = new Float64Array([1000, 1100, 900, 1050])
  const range = computeAutoHzRangeFromSamples(small, 4)
  assert.ok(range)
  assert.ok(range.maxHz > 1100)
  assert.ok(range.minHz < 900)

  assert.equal(computeAutoHzRangeFromSamples(new Float64Array(4), 0), null)
  assert.equal(computeWindowAutoHzRange(null, 1000, 5000), null)
})

test('handles large visible windows with strided sampling inside fixed scratch buffer', () => {
  const entries: Array<{ t: number; v: number }> = []
  for (let i = 0; i < 10000; i++) {
    entries.push({ t: i * 0.5, v: 0.5 }) // 2000Hz
  }
  // 极少数毛刺点
  entries[5000].v = 1000 / 25000

  const buf = makeRingBuffer(entries, 10000)
  const scratch = new Float64Array(256)
  const range = computeWindowAutoHzRange(buf, 5000, 5000, scratch)

  assert.ok(range)
  assert.ok(range.maxHz > 2000 && range.maxHz < 2200, `expected ~2100Hz, got ${range.maxHz}`)
  assert.ok(range.minHz > 1800 && range.minHz < 2000, `expected ~1850Hz, got ${range.minHz}`)
})

test('GamepadHID uses unified minimum interval guard across stats and raw latency recording', () => {
  const hidCpp = fs.readFileSync(path.join(repoRoot, 'src/GamepadHID.cpp'), 'utf8')
  assert.match(hidCpp, /kMinValidReportIntervalUs\s*=\s*30\.0/)
  assert.doesNotMatch(hidCpp, /1000\.0\s*\/\s*12000\.0/)
  assert.doesNotMatch(hidCpp, /iv\s*>\s*50\s*&&\s*iv\s*<\s*100000/)
  const matches = hidCpp.match(/kMinValidReportIntervalUs/g) ?? []
  // 1 declaration + 1 static_assert + 3 filter sites (UpdatePollingStats, raw sample, stats-only window)
  assert.ok(matches.length >= 5, `expected unified guard usage, found ${matches.length} references`)
})

test('stabilized auto-Hz snaps on init/reset and absorbs minor steady-state jitter via deadband', () => {
  const state = createStabilizedAutoHzState()

  // 首帧应立即对齐，避免从默认 0..2000Hz 缓慢爬升
  const initial = stepStabilizedAutoHzRange(state, 1000, () => ({ minHz: 6500, maxHz: 9500 }))
  assert.deepEqual(initial, { minHz: 6500, maxHz: 9500 })

  // 稳态微小波动（在扩展 8% / 收缩 22% 死区内）不应引起任何坐标轴跳动
  let calls = 0
  for (let t = 1016; t <= 3000; t += 16) {
    const jitteredMin = 6500 + Math.sin(t * 0.05) * 180
    const jitteredMax = 9500 + Math.cos(t * 0.07) * 180
    const stepped = stepStabilizedAutoHzRange(state, t, () => {
      calls++
      return { minHz: jitteredMin, maxHz: jitteredMax }
    })
    assert.deepEqual(stepped, { minHz: 6500, maxHz: 9500 })
  }

  // 采样应被节流，约 2 秒内只触发 ~11 次而非 120+ 次
  assert.ok(calls <= 13, `expected throttled sample calls <= 13, got ${calls}`)

  // 重置后下一次采样应再次立即对齐
  resetStabilizedAutoHzState(state)
  const afterReset = stepStabilizedAutoHzRange(state, 3016, () => ({ minHz: 900, maxHz: 1100 }))
  assert.deepEqual(afterReset, { minHz: 900, maxHz: 1100 })
})

test('stabilized auto-Hz interpolates smoothly on real shifts and supports immediate re-sample', () => {
  const state = createStabilizedAutoHzState()
  stepStabilizedAutoHzRange(state, 0, () => ({ minHz: 6500, maxHz: 9500 }))

  // 先按 16ms 帧率推进到采样周期前，保证真实帧间隔 dtMs = 16ms
  for (let t = 16; t < AUTO_SCALE_SAMPLE_INTERVAL_MS; t += 16) {
    stepStabilizedAutoHzRange(state, t, () => ({ minHz: 6500, maxHz: 9500 }))
  }

  // 真实抖动放大（超出死区）：单帧只移动一小步（~5%），而非瞬跳到位
  const firstExpand = stepStabilizedAutoHzRange(state, AUTO_SCALE_SAMPLE_INTERVAL_MS, () => ({
    minHz: 5000,
    maxHz: 11500
  }))
  assert.ok(firstExpand)
  assert.ok(firstExpand.maxHz > 9500 && firstExpand.maxHz < 9750, `expected gradual expand, got ${firstExpand.maxHz}`)
  assert.ok(firstExpand.minHz < 6500 && firstExpand.minHz > 6300, `expected gradual expand, got ${firstExpand.minHz}`)

  // 持续推进约 2.5 秒后应收敛到新目标
  let settled = firstExpand
  for (let t = AUTO_SCALE_SAMPLE_INTERVAL_MS + 16; t <= 2500; t += 16) {
    settled = stepStabilizedAutoHzRange(state, t, () => ({ minHz: 5000, maxHz: 11500 }))!
  }
  assert.ok(Math.abs(settled.minHz - 5000) < 20, `expected settled minHz near 5000, got ${settled.minHz}`)
  assert.ok(Math.abs(settled.maxHz - 11500) < 20, `expected settled maxHz near 11500, got ${settled.maxHz}`)

  // requestImmediateAutoHzSample 应绕过采样节流立即感知变化（如 X 轴缩放）
  requestImmediateAutoHzSample(state)
  let sampledImmediately = false
  stepStabilizedAutoHzRange(state, 2505, () => {
    sampledImmediately = true
    return { minHz: 800, maxHz: 1200 }
  })
  assert.equal(sampledImmediately, true)
})

test('strided auto-Hz sampling stays aligned across small window shifts on power-of-2 ring buffers', () => {
  const capacity = 16384
  const entries: Array<{ t: number; v: number }> = []
  for (let i = 0; i < 12000; i++) {
    // 构造带明显分布特征的数据流
    const hz = 7500 + ((i * 97) % 1001)
    entries.push({ t: i * 0.5, v: 1000 / hz })
  }
  const buf = makeRingBuffer(entries, capacity, 0)
  const scratch = new Float64Array(AUTO_SCALE_MAX_SAMPLES)

  const r1 = computeWindowAutoHzRange(buf, 5990, 5000, scratch)
  const r2 = computeWindowAutoHzRange(buf, 5991.5, 5000, scratch)
  assert.ok(r1 && r2)
  assert.ok(Math.abs(r1.minHz - r2.minHz) < 5, `expected phase-aligned minHz stability: ${r1.minHz} vs ${r2.minHz}`)
  assert.ok(Math.abs(r1.maxHz - r2.maxHz) < 5, `expected phase-aligned maxHz stability: ${r1.maxHz} vs ${r2.maxHz}`)
})

test('computeLatencyAxisTicks produces ordered unit-labeled ticks and standard polling rate reference lines', () => {
  for (const [cssWidth, cssHeight] of [
    [900, 480],
    [480, 280],
  ]) {
    const layout = computeLatencyAxisTicks({
      cssWidth,
      cssHeight,
      windowMs: 5000,
      offsetXMs: 0,
      minHz: 0,
      maxHz: 2000,
    })

    assert.equal(layout.useSeconds, true)
    assert.equal(layout.useKHz, false)
    assert.ok(layout.xTicks.length >= 3)
    assert.ok(layout.yTicks.length >= 3)

    // X 轴刻度按屏幕从左到右严格升序，且带 s 单位
    for (let i = 1; i < layout.xTicks.length; i++) {
      assert.ok(layout.xTicks[i].pos > layout.xTicks[i - 1].pos)
      assert.ok(layout.xTicks[i].value > layout.xTicks[i - 1].value)
      assert.match(layout.xTicks[i].label, /s$/)
    }

    // Y 轴刻度按屏幕从上到下（pos 升序、Hz 降序），非负且带 Hz 单位
    for (let i = 0; i < layout.yTicks.length; i++) {
      assert.ok(layout.yTicks[i].value >= 0)
      assert.match(layout.yTicks[i].label, /Hz$/)
      if (i > 0) {
        assert.ok(layout.yTicks[i].pos > layout.yTicks[i - 1].pos)
        assert.ok(layout.yTicks[i].value < layout.yTicks[i - 1].value)
      }
    }

    // 标准回报率参考线及刻度标记
    const refRates = layout.referenceLines.map((r) => r.hz)
    assert.ok(refRates.includes(125))
    assert.ok(refRates.includes(500))
    assert.ok(refRates.includes(1000))
    assert.ok(refRates.includes(2000))
    if (cssWidth === 900) {
      assert.ok(layout.yTicks.some((t) => t.value === 1000 && t.isReference))
    }
  }
})

test('wide zoom and pan sweeps maintain clean core tick density and switch ms/s and Hz/kHz units cleanly', () => {
  const scenarios = [
    { windowMs: 10, offsetXMs: 0, minHz: 990, maxHz: 1010, expectSec: false, expectKHz: false },
    { windowMs: 250, offsetXMs: 120, minHz: 750, maxHz: 1250, expectSec: false, expectKHz: false },
    { windowMs: 5000, offsetXMs: 2000, minHz: 7000, maxHz: 9000, expectSec: true, expectKHz: false },
    { windowMs: 30000, offsetXMs: 5000, minHz: 0, maxHz: 16000, expectSec: true, expectKHz: true },
  ]

  for (const [cssWidth, cssHeight] of [
    [900, 480],
    [480, 280],
  ]) {
    const zones = computeLatencyAxisZones(cssWidth, cssHeight)
    const yMinTicks = Math.max(3, Math.min(5, Math.floor(zones.yCoreSpanPx / 100)))
    const maxExpectedY = yMinTicks * 2 + 1

    for (const s of scenarios) {
      const layout = computeLatencyAxisTicks({
        cssWidth,
        cssHeight,
        windowMs: s.windowMs,
        offsetXMs: s.offsetXMs,
        minHz: s.minHz,
        maxHz: s.maxHz,
      })

      assert.equal(layout.useSeconds, s.expectSec)
      assert.equal(layout.useKHz, s.expectKHz)

      const coreX = layout.xTicks.filter((t) => t.inCore)
      const coreY = layout.yTicks.filter((t) => t.inCore)
      assert.ok(coreX.length >= 3, `expected >= 3 core X ticks, got ${coreX.length}`)
      assert.ok(coreY.length >= 3 && coreY.length <= maxExpectedY, `unexpected core Y tick count ${coreY.length}`)

      for (const tick of [...layout.xTicks, ...layout.yTicks]) {
        assert.notEqual(tick.label, '-0ms')
        assert.notEqual(tick.label, '-0s')
        assert.notEqual(tick.label, '-0Hz')
      }
    }
  }

  assert.equal(formatLatencyTimeTick(-1e-9, 10, false), '0ms')
  assert.equal(formatLatencyTimeTick(-1e-9, 1000, true), '0s')
  assert.equal(formatLatencyHzTick(8000, 2000, true), '8kHz')
  assert.equal(formatLatencyHzTick(1000, 250, false), '1000Hz')
  assert.equal(formatLatencyWindowDuration(5000), '5.0s')
  assert.equal(formatLatencyWindowDuration(15000), '15s')
  assert.equal(formatLatencyWindowDuration(250), '250ms')
  assert.equal(formatLatencyWindowDuration(8.46), '8.5ms')
  assert.equal(formatLatencyHzSpan(2500), '2.5kHz')
  assert.equal(formatLatencyHzSpan(480), '480Hz')
  assert.equal(formatLatencyRelativeOffset(-1250), '-1.25s')
  assert.equal(formatLatencyRelativeOffset(-245.34), '-245.3ms')
  assert.equal(formatLatencyRelativeOffset(0), '0ms')
})

test('viewport smooth zoom, cursor anchor preservation, pan freeze and reset convergence work as expected', () => {
  const vp = createLatencyViewportState(5000, 0, 2000)

  // 光标位于左侧 25%（对应相对时间 -3750ms），放大后该锚点相对时间在每一步动画中保持不变
  applyLatencyWheelX(vp, {
    deltaY: -120,
    cursorX: 225,
    cssWidth: 900,
    defaultWindowMs: 5000,
  })
  assert.ok(vp.targetWindowMs < 5000)
  assert.equal(vp.animating, true)

  const anchorRatio = 1 - 225 / 900
  for (let i = 0; i < 6; i++) {
    stepLatencyViewport(vp, { dtMs: 16 })
    const relAtCursor = -vp.offsetXMs - anchorRatio * vp.windowMs
    assert.ok(Math.abs(relAtCursor - -3750) < 1e-6, `anchor time drifted to ${relAtCursor}`)
  }

  // Shift+滚轮缩放 Y 轴切换到手动模式，并锚定光标处的 Hz
  applyLatencyWheelY(vp, {
    deltaY: -120,
    cursorY: 120,
    cssHeight: 480,
  })
  assert.equal(vp.isAutoHz, false)
  const expectedAnchorHz = 1500
  stepLatencyViewport(vp, { dtMs: 16 })
  const spanNow = vp.maxHz - vp.minHz
  const hzAtCursor = vp.minHz + (1 - 120 / 480) * spanNow
  assert.ok(Math.abs(hzAtCursor - expectedAnchorHz) < 1e-6, `anchor Hz drifted to ${hzAtCursor}`)

  // 拖拽平移：1:1 更新偏移并冻结 X/Y 缩放动画
  const winBeforePan = vp.windowMs
  applyLatencyPan(vp, { dxCss: 90, dyCss: 48, cssWidth: 900, cssHeight: 480 })
  assert.equal(vp.windowMs, winBeforePan)
  assert.equal(vp.targetWindowMs, winBeforePan)
  assert.equal(vp.anchorXActive, false)
  assert.equal(vp.anchorYActive, false)

  // 平滑调节散点尺寸
  applyLatencyDotSizeWheel(vp, { deltaY: -120 })
  assert.ok(vp.targetDotSize > vp.dotSize)

  // 触发平滑重置并推进至收敛
  applyLatencyResetView(vp, { defaultWindowMs: 5000 })
  assert.equal(vp.isAutoHz, true)
  for (let i = 0; i < 80; i++) {
    stepLatencyViewport(vp, { dtMs: 16 })
  }
  assert.equal(vp.windowMs, 5000)
  assert.equal(vp.offsetXMs, 0)
  assert.equal(vp.animating, false)

  // immediate 模式一步到位且向默认窗口回缩时轻吸附到 5000ms
  applyLatencyWheelX(vp, {
    deltaY: -120,
    cursorX: 450,
    cssWidth: 900,
    defaultWindowMs: 5000,
    immediate: true,
  })
  assert.ok(vp.windowMs < 5000)
  applyLatencyWheelX(vp, {
    deltaY: 120,
    cursorX: 450,
    cssWidth: 900,
    defaultWindowMs: 5000,
    immediate: true,
  })
  assert.equal(vp.windowMs, 5000)
})

test('transitionStabilizedAutoHzFrom smoothly transitions from manual Hz window back to auto range', () => {
  const state = createStabilizedAutoHzState()
  transitionStabilizedAutoHzFrom(state, 400, 600)

  // 首步应向目标 900~1100 平滑迈进一小步，而不是被死区拦截或瞬间跳变
  const firstStep = stepStabilizedAutoHzRange(state, 1000, () => ({ minHz: 900, maxHz: 1100 }))
  assert.ok(firstStep)
  assert.ok(firstStep.minHz >= 400 && firstStep.minHz < 900)
  assert.ok(firstStep.maxHz >= 600 && firstStep.maxHz < 1100)

  let settled = firstStep
  for (let t = 1016; t <= 4000; t += 16) {
    settled = stepStabilizedAutoHzRange(state, t, () => ({ minHz: 900, maxHz: 1100 }))!
  }
  assert.ok(Math.abs(settled.minHz - 900) < 5, `expected settled minHz ~900, got ${settled.minHz}`)
  assert.ok(Math.abs(settled.maxHz - 1100) < 5, `expected settled maxHz ~1100, got ${settled.maxHz}`)
})

test('computeLatencyAxisTicks scrolls X ticks smoothly leftward as endTimeMs advances', () => {
  const layout1 = computeLatencyAxisTicks({
    cssWidth: 900,
    cssHeight: 480,
    windowMs: 5000,
    offsetXMs: 0,
    minHz: 0,
    maxHz: 2000,
    endTimeMs: 5000,
  })
  const layout2 = computeLatencyAxisTicks({
    cssWidth: 900,
    cssHeight: 480,
    windowMs: 5000,
    offsetXMs: 0,
    minHz: 0,
    maxHz: 2000,
    endTimeMs: 5250,
  })
  const layout3 = computeLatencyAxisTicks({
    cssWidth: 900,
    cssHeight: 480,
    windowMs: 5000,
    offsetXMs: 0,
    minHz: 0,
    maxHz: 2000,
    endTimeMs: 12400,
  })

  // 相同绝对时间戳（例如 3000ms = 3s）在推进 250ms 后应向左精确移动 250 / 5000 * 900 = 45px
  const tick3sA = layout1.xTicks.find((t) => Math.abs(t.value - 3000) < 1e-6)
  const tick3sB = layout2.xTicks.find((t) => Math.abs(t.value - 3000) < 1e-6)
  assert.ok(tick3sA && tick3sB)
  assert.equal(tick3sA.label, '3s')
  assert.ok(Math.abs((tick3sA.pos - tick3sB.pos) - 45) < 1e-6)

  // 随着会话进入 12.4s，X 轴刻度应全部进入 8s~12s 区间而非停留在 -5s..0s
  assert.ok(layout3.xTicks.some((t) => t.value >= 10000))
  assert.ok(layout3.xTicks.every((t) => t.value >= 7000))
})

test('clusters realistic 8KHz MAD jitter into a tight centered band despite catch-up spikes', () => {
  // 场景 A：±0.007ms MAD 的 8KHz 主分布 + 0.5% 25kHz 毛刺 -> 聚拢为紧凑中置带
  const entriesA: Array<{ t: number; v: number }> = []
  for (let i = 0; i < 1000; i++) {
    const isSpike = i % 200 === 0
    const intervalMs = isSpike ? 1000 / 25000 : 0.125 + (((i * 19) % 15) - 7) * 0.001
    entriesA.push({ t: 1000 + i * 0.125, v: intervalMs })
  }
  const rangeA = computeWindowAutoHzRange(
    makeRingBuffer(entriesA, 2048),
    1130,
    5000,
    new Float64Array(AUTO_SCALE_MAX_SAMPLES)
  )
  assert.ok(rangeA)
  assert.ok(rangeA.minHz >= 0)
  const spanA = rangeA.maxHz - rangeA.minHz
  const centerA = (rangeA.minHz + rangeA.maxHz) / 2
  assert.ok(Math.abs(centerA - 8000) < 300, `expected centered around 8000Hz, got ${centerA}`)
  assert.ok(spanA >= 3000 && spanA <= 7500, `expected tight centered span for 8kHz, got ${spanA}`)

  // 场景 B：注入 1.5% 25kHz 连续毛刺（越过 P99 门槛），仍应受封顶保护锁在 <= 16000Hz 内，不会压扁主曲线
  const entriesB: Array<{ t: number; v: number }> = []
  for (let i = 0; i < 1000; i++) {
    const isSpike = i % 67 === 0
    const intervalMs = isSpike ? 1000 / 25000 : 0.125 + (((i * 19) % 15) - 7) * 0.001
    entriesB.push({ t: 1000 + i * 0.125, v: intervalMs })
  }
  const rangeB = computeWindowAutoHzRange(
    makeRingBuffer(entriesB, 2048),
    1130,
    5000,
    new Float64Array(AUTO_SCALE_MAX_SAMPLES)
  )
  assert.ok(rangeB)
  assert.ok(rangeB.minHz >= 0)
  const spanB = rangeB.maxHz - rangeB.minHz
  const centerB = (rangeB.minHz + rangeB.maxHz) / 2
  assert.ok(Math.abs(centerB - 8000) < 400, `expected centered around 8000Hz, got ${centerB}`)
  assert.ok(spanB >= 3500 && spanB <= 16000, `expected capped roomy span <= 16000Hz, got ${spanB}`)
})

test('computeWindowAverageHz uses physical mean (1000 / meanIntervalMs) and handles wrapped buffers', () => {
  // 两个同等数量的时间间隔：0.1ms (10000Hz) 与 0.2ms (5000Hz)
  // 物理平均间隔 = 0.15ms => 物理平均回报率 = 1000 / 0.15 = 6666.67Hz（而非算数平均 (10000+5000)/2 = 7500Hz）
  const entries: Array<{ t: number; v: number }> = [
    { t: 100, v: 5.0 }, // 窗口外旧点
  ]
  for (let i = 0; i < 40; i++) {
    entries.push({ t: 2000 + i * 10, v: i % 2 === 0 ? 0.1 : 0.2 })
  }
  entries.push({ t: 8000, v: 1.0 }) // 未来窗口外点

  const buf = makeRingBuffer(entries, 64, 48)
  const avgHz = computeWindowAverageHz(buf, 3000, 1500)
  assert.ok(avgHz !== null)
  assert.ok(Math.abs(avgHz - 1000 / 0.15) < 1e-6, `expected physical harmonic mean 6666.67Hz, got ${avgHz}`)

  assert.equal(computeWindowAverageHz(null, 3000, 1500), null)
})

test('stepStabilizedAvgHz snaps on init/reset, throttles sampling, and smooths transitions', () => {
  const state = createStabilizedAvgHzState()

  // 首帧立即对齐
  const initAvg = stepStabilizedAvgHz(state, 1000, () => 8000)
  assert.equal(initAvg, 8000)

  // 采样周期内不重复拉取
  let calls = 0
  const throttled = stepStabilizedAvgHz(state, 1000 + 30, () => {
    calls++
    return 7500
  })
  assert.equal(calls, 0)
  assert.equal(throttled, 8000)

  // 跨越采样周期后向新目标平滑推进而非瞬间跳变
  const stepped = stepStabilizedAvgHz(state, 1000 + AVG_LINE_SAMPLE_INTERVAL_MS, () => {
    calls++
    return 7600
  })
  assert.equal(calls, 1)
  assert.ok(stepped !== null && stepped < 8000 && stepped > 7600, `expected smooth transition, got ${stepped}`)

  // requestImmediateAvgHzSample + immediate=true 立即吸附
  requestImmediateAvgHzSample(state)
  const snapped = stepStabilizedAvgHz(state, 1200, () => 7997.04, true)
  assert.equal(snapped, 7997.04)

  // 重置与文案格式化
  resetStabilizedAvgHzState(state)
  assert.equal(state.initialized, false)
  assert.equal(formatLatencyAvgHz(7997.04), 'AVG 7997.0Hz')
})
