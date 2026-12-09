export const DISPLAY_METRICS_REFRESH_OPTIONS = [0, 100, 250, 500, 1000] as const
export const DEFAULT_DISPLAY_METRICS_REFRESH_MS = 0
export const DISPLAY_METRICS_REFRESH_STORAGE_KEY = 'display-metrics-refresh-ms'
export const DISPLAY_METRICS_STALE_TIMEOUT_MS = 3000

export interface DisplayMetricsSnapshot {
  reportRate: number
  latency: number
  jitter: number
}

export interface RawDisplayMetricsSnapshot extends DisplayMetricsSnapshot {
  connected: boolean
}

interface Scheduler {
  schedule(delayMs: number, cb: () => void): number
  cancel(handle: number): void
}

interface DisplayMetricsControllerOptions extends Partial<Scheduler> {
  onDisplayMetricsChange?: (snapshot: DisplayMetricsSnapshot) => void
  onStaleReset?: () => void
}

function createEmptyDisplayMetrics(): DisplayMetricsSnapshot {
  return {
    reportRate: 0,
    latency: 0,
    jitter: 0,
  }
}

export function normalizeDisplayMetricsRefreshMs(value: number): number {
  return DISPLAY_METRICS_REFRESH_OPTIONS.includes(value as (typeof DISPLAY_METRICS_REFRESH_OPTIONS)[number])
    ? value
    : DEFAULT_DISPLAY_METRICS_REFRESH_MS
}

export function createDisplayMetricsController(options: DisplayMetricsControllerOptions = {}) {
  const scheduler: Scheduler = {
    schedule: options.schedule ?? ((delayMs, cb) => globalThis.setTimeout(cb, delayMs) as unknown as number),
    cancel: options.cancel ?? ((handle) => globalThis.clearTimeout(handle)),
  }
  const onDisplayMetricsChange = options.onDisplayMetricsChange ?? (() => {})
  const onStaleReset = options.onStaleReset ?? (() => {})

  let refreshMs = DEFAULT_DISPLAY_METRICS_REFRESH_MS
  let timerHandle: number | null = null
  let staleTimerHandle: number | null = null
  let latestRawMetrics: RawDisplayMetricsSnapshot = {
    ...createEmptyDisplayMetrics(),
    connected: false,
  }
  let displayMetrics = createEmptyDisplayMetrics()
  let hasRecentData = false

  const emitDisplayMetricsChange = () => {
    onDisplayMetricsChange(displayMetrics)
  }

  const flush = () => {
    timerHandle = null
    displayMetrics = {
      reportRate: latestRawMetrics.reportRate,
      latency: latestRawMetrics.latency,
      jitter: latestRawMetrics.jitter,
    }
    emitDisplayMetricsChange()
  }

  const clearDisplayedMetrics = () => {
    displayMetrics = createEmptyDisplayMetrics()
  }

  const cancelTimer = () => {
    if (timerHandle === null) return
    scheduler.cancel(timerHandle)
    timerHandle = null
  }

  const cancelStaleTimer = () => {
    if (staleTimerHandle === null) return
    scheduler.cancel(staleTimerHandle)
    staleTimerHandle = null
  }

  const ensureTimer = () => {
    if (refreshMs === 0 || timerHandle !== null) return
    timerHandle = scheduler.schedule(refreshMs, flush)
  }

  const ensureStaleTimer = () => {
    cancelStaleTimer()
    staleTimerHandle = scheduler.schedule(DISPLAY_METRICS_STALE_TIMEOUT_MS, () => {
      staleTimerHandle = null
      if (!hasRecentData) return

      hasRecentData = false
      cancelTimer()
      clearDisplayedMetrics()
      emitDisplayMetricsChange()
      onStaleReset()
    })
  }

  return {
    dispose() {
      cancelTimer()
      cancelStaleTimer()
    },
    getDisplayMetrics(): DisplayMetricsSnapshot {
      return displayMetrics
    },
    getRefreshMs(): number {
      return refreshMs
    },
    hasRecentData(): boolean {
      return hasRecentData
    },
    pushRawMetrics(nextRawMetrics: RawDisplayMetricsSnapshot) {
      latestRawMetrics = nextRawMetrics

      if (!nextRawMetrics.connected) {
        cancelTimer()
        cancelStaleTimer()
        hasRecentData = false
        clearDisplayedMetrics()
        emitDisplayMetricsChange()
        return
      }

      ensureStaleTimer()

      if (!hasRecentData) {
        hasRecentData = true
        cancelTimer()
        flush()
        return
      }

      if (refreshMs === 0) {
        cancelTimer()
        flush()
        return
      }

      ensureTimer()
    },
    setRefreshMs(nextValue: number) {
      refreshMs = normalizeDisplayMetricsRefreshMs(nextValue)
      cancelTimer()

      if (refreshMs === 0 && hasRecentData) {
        flush()
      }
    },
  }
}
