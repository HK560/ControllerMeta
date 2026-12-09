import test from 'node:test'
import assert from 'node:assert/strict'
import {
  DISPLAY_METRICS_REFRESH_OPTIONS,
  DEFAULT_DISPLAY_METRICS_REFRESH_MS,
  DISPLAY_METRICS_STALE_TIMEOUT_MS,
  createDisplayMetricsController,
} from '../displayMetrics.ts'

test('defaults to realtime display refresh', () => {
  assert.deepEqual(DISPLAY_METRICS_REFRESH_OPTIONS, [0, 100, 250, 500, 1000])
  assert.equal(DEFAULT_DISPLAY_METRICS_REFRESH_MS, 0)
})

test('realtime mode mirrors raw metrics immediately', () => {
  const scheduled: Array<() => void> = []
  const controller = createDisplayMetricsController({
    schedule(delayMs, cb) {
      if (delayMs === DISPLAY_METRICS_STALE_TIMEOUT_MS) {
        scheduled.push(cb)
        return 1
      }

      assert.equal(delayMs, 0)
      scheduled.push(cb)
      return 1
    },
    cancel() {},
  })

  controller.setRefreshMs(0)
  controller.pushRawMetrics({ reportRate: 1000, latency: 1.25, jitter: 0.2, connected: true })

  assert.deepEqual(controller.getDisplayMetrics(), {
    reportRate: 1000,
    latency: 1.25,
    jitter: 0.2,
  })
})

test('throttled mode updates the first fresh packet immediately and then waits for the refresh timer', () => {
  let pending: (() => void) | null = null
  const controller = createDisplayMetricsController({
    schedule(delayMs, cb) {
      if (delayMs === DISPLAY_METRICS_STALE_TIMEOUT_MS) return 8

      assert.equal(delayMs, 250)
      pending = cb
      return 7
    },
    cancel() {
      pending = null
    },
  })

  controller.setRefreshMs(250)
  controller.pushRawMetrics({ reportRate: 500, latency: 2.0, jitter: 0.4, connected: true })

  assert.deepEqual(controller.getDisplayMetrics(), {
    reportRate: 500,
    latency: 2.0,
    jitter: 0.4,
  })

  controller.pushRawMetrics({ reportRate: 1000, latency: 1.0, jitter: 0.1, connected: true })

  assert.deepEqual(controller.getDisplayMetrics(), {
    reportRate: 500,
    latency: 2.0,
    jitter: 0.4,
  })

  pending?.()

  assert.deepEqual(controller.getDisplayMetrics(), {
    reportRate: 1000,
    latency: 1.0,
    jitter: 0.1,
  })
})

test('disconnect flushes displayed metrics immediately even in throttled mode', () => {
  let pending: (() => void) | null = null
  const controller = createDisplayMetricsController({
    schedule(_delayMs, cb) {
      pending = cb
      return 3
    },
    cancel() {
      pending = null
    },
  })

  controller.setRefreshMs(250)
  controller.pushRawMetrics({ reportRate: 900, latency: 1.1, jitter: 0.1, connected: true })
  pending?.()

  controller.pushRawMetrics({ reportRate: 0, latency: 0, jitter: 0, connected: false })

  assert.deepEqual(controller.getDisplayMetrics(), {
    reportRate: 0,
    latency: 0,
    jitter: 0,
  })
})

test('marks metrics stale and clears displayed values after 3 seconds without new connected data', () => {
  let refreshTimer: (() => void) | null = null
  let staleTimer: (() => void) | null = null
  let nextHandle = 1
  const controller = createDisplayMetricsController({
    schedule(delayMs, cb) {
      if (delayMs === DISPLAY_METRICS_STALE_TIMEOUT_MS) {
        staleTimer = cb
        return nextHandle++
      }

      refreshTimer = cb
      return nextHandle++
    },
    cancel() {},
  })

  controller.pushRawMetrics({ reportRate: 1000, latency: 1.0, jitter: 0.1, connected: true })

  assert.equal(controller.hasRecentData(), true)
  assert.equal(typeof staleTimer, 'function')
  assert.equal(refreshTimer, null)

  staleTimer?.()

  assert.equal(controller.hasRecentData(), false)
  assert.deepEqual(controller.getDisplayMetrics(), {
    reportRate: 0,
    latency: 0,
    jitter: 0,
  })
})

test('receiving a fresh connected packet restores metrics from stale state immediately', () => {
  let staleTimer: (() => void) | null = null
  const controller = createDisplayMetricsController({
    schedule(delayMs, cb) {
      if (delayMs === DISPLAY_METRICS_STALE_TIMEOUT_MS) {
        staleTimer = cb
      }
      return 1
    },
    cancel() {},
  })

  controller.pushRawMetrics({ reportRate: 900, latency: 1.2, jitter: 0.2, connected: true })
  staleTimer?.()

  assert.equal(controller.hasRecentData(), false)

  controller.pushRawMetrics({ reportRate: 950, latency: 1.1, jitter: 0.15, connected: true })

  assert.equal(controller.hasRecentData(), true)
  assert.deepEqual(controller.getDisplayMetrics(), {
    reportRate: 950,
    latency: 1.1,
    jitter: 0.15,
  })
})
