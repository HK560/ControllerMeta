import { CM_BTN } from './GamepadButtons.ts'

export type ButtonDetectionStatus = 'idle' | 'recording' | 'paused'
export type ButtonDetectionPauseReason =
  | 'disconnected'
  | 'device_changed'
  | 'view_left'
  | null
export type ControllerLayout = 'xbox' | 'playstation' | 'ds4' | 'ds5' | 'dse' | 'nintendo' | 'generic'
export type TriggerChange = 'pressed' | 'released' | null

export interface ButtonDetectionSample {
  readonly connected: boolean
  readonly deviceKey: string
  readonly buttons: number
  readonly triggerL: number
  readonly triggerR: number
  readonly layout: ControllerLayout
}

export interface ButtonDetectionState {
  readonly buttons: number
  readonly triggerLPressed: boolean
  readonly triggerRPressed: boolean
}

export interface ButtonDetectionEvent {
  readonly id: number
  readonly timestampEpochMs: number
  readonly elapsedMs: number
  readonly activeTimestampMs: number
  readonly state: ButtonDetectionState
  readonly pressedButtons: number
  readonly releasedButtons: number
  readonly triggerLChange: TriggerChange
  readonly triggerRChange: TriggerChange
  readonly layout: ControllerLayout
  readonly deviceKey: string
}

export interface ButtonDetectionRecorderOptions {
  readonly maxHistory?: number
  readonly frequencyWindowMs?: number
}

export interface ButtonDetectionSnapshot {
  readonly currentActiveCount: number
  readonly peakActiveCount: number
  readonly totalChanges: number
  readonly activeDurationMs: number
  readonly frequencyHz: number
  readonly status: ButtonDetectionStatus
  readonly pauseReason: ButtonDetectionPauseReason
}

export interface ButtonDetectionRecorder {
  readonly status: ButtonDetectionStatus
  readonly pauseReason: ButtonDetectionPauseReason
  readonly historyLength: number
  historyAtNewest(index: number): ButtonDetectionEvent | undefined
  start(sample: ButtonDetectionSample, nowMs: number, epochMs: number): void
  consume(
    sample: ButtonDetectionSample,
    nowMs: number,
    epochMs: number,
  ): ButtonDetectionEvent | null
  pause(nowMs: number, reason?: ButtonDetectionPauseReason): void
  resume(sample: ButtonDetectionSample, nowMs: number, epochMs: number): void
  clear(sample: ButtonDetectionSample, nowMs: number, epochMs: number): void
  getSnapshot(nowMs: number): ButtonDetectionSnapshot
}

export function normalizeButtonDetectionState(
  sample: ButtonDetectionSample,
): ButtonDetectionState {
  return {
    buttons: sample.buttons >>> 0,
    triggerLPressed: sample.triggerL > 0,
    triggerRPressed: sample.triggerR > 0,
  }
}

function normalizePositiveInteger(value: number | undefined, fallback: number): number {
  if (value === undefined || !Number.isFinite(value)) {
    return fallback
  }

  return Math.max(1, Math.trunc(value))
}

function countActiveInputs(state: ButtonDetectionState | null): number {
  if (state === null) {
    return 0
  }

  let buttons = state.buttons >>> 0
  let count = 0
  while (buttons !== 0) {
    buttons = (buttons & (buttons - 1)) >>> 0
    count += 1
  }

  return count
    + Number(state.triggerLPressed)
    + Number(state.triggerRPressed)
}

export function createButtonDetectionRecorder(
  options: ButtonDetectionRecorderOptions = {},
): ButtonDetectionRecorder {
  const maxHistory = normalizePositiveInteger(options.maxHistory, 2_000)
  const frequencyWindowMs = normalizePositiveInteger(options.frequencyWindowMs, 5_000)
  const history = new Array<ButtonDetectionEvent>(maxHistory)
  const recentEventActiveTimestamps: number[] = []
  let historyStart = 0
  let historyLength = 0
  let recentEventStart = 0
  let nextEventId = 1
  let baseline: ButtonDetectionState | null = null
  let segmentStartedAtMs: number | null = null
  let accumulatedActiveMs = 0
  let lastChangeActiveTimestampMs = 0
  let deviceKey = ''
  let status: ButtonDetectionStatus = 'idle'
  let pauseReason: ButtonDetectionPauseReason = null
  let totalChanges = 0
  let peakActiveCount = 0

  const activeDurationAt = (nowMs: number): number => {
    if (status !== 'recording' || segmentStartedAtMs === null) {
      return accumulatedActiveMs
    }

    return accumulatedActiveMs + Math.max(0, nowMs - segmentStartedAtMs)
  }

  const pruneRecentEvents = (activeDurationMs: number): void => {
    const cutoff = activeDurationMs - frequencyWindowMs
    while (
      recentEventStart < recentEventActiveTimestamps.length
      && recentEventActiveTimestamps[recentEventStart] < cutoff
    ) {
      recentEventStart += 1
    }

    if (
      recentEventStart >= 256
      && recentEventStart * 2 >= recentEventActiveTimestamps.length
    ) {
      recentEventActiveTimestamps.splice(0, recentEventStart)
      recentEventStart = 0
    }
  }

  const establishBaseline = (
    sample: ButtonDetectionSample,
    nowMs: number,
  ): void => {
    baseline = normalizeButtonDetectionState(sample)
    deviceKey = sample.deviceKey
    segmentStartedAtMs = nowMs
    lastChangeActiveTimestampMs = accumulatedActiveMs
    status = 'recording'
    pauseReason = null
  }

  const pauseRecording = (
    nowMs: number,
    reason: ButtonDetectionPauseReason,
  ): void => {
    if (status !== 'recording') {
      return
    }
    if (segmentStartedAtMs !== null) {
      accumulatedActiveMs = activeDurationAt(nowMs)
    }
    segmentStartedAtMs = null
    status = 'paused'
    pauseReason = reason
  }

  const appendHistory = (event: ButtonDetectionEvent): void => {
    if (historyLength < maxHistory) {
      history[(historyStart + historyLength) % maxHistory] = event
      historyLength += 1
      return
    }

    history[historyStart] = event
    historyStart = (historyStart + 1) % maxHistory
  }

  return {
    get status(): ButtonDetectionStatus {
      return status
    },

    get pauseReason(): ButtonDetectionPauseReason {
      return pauseReason
    },

    get historyLength(): number {
      return historyLength
    },

    historyAtNewest(index: number): ButtonDetectionEvent | undefined {
      if (!Number.isInteger(index) || index < 0 || index >= historyLength) {
        return undefined
      }

      const historyIndex = (historyStart + historyLength - 1 - index) % maxHistory
      return history[historyIndex]
    },

    start(sample: ButtonDetectionSample, nowMs: number, _epochMs: number): void {
      if (status === 'recording' && segmentStartedAtMs !== null) {
        accumulatedActiveMs = activeDurationAt(nowMs)
      }
      establishBaseline(sample, nowMs)
    },

    consume(
      sample: ButtonDetectionSample,
      nowMs: number,
      epochMs: number,
    ): ButtonDetectionEvent | null {
      if (status !== 'recording' || baseline === null) {
        return null
      }

      if (!sample.connected) {
        pauseRecording(nowMs, 'disconnected')
        return null
      }
      if (sample.deviceKey !== deviceKey) {
        pauseRecording(nowMs, 'device_changed')
        return null
      }

      const buttons = sample.buttons >>> 0
      const triggerLPressed = sample.triggerL > 0
      const triggerRPressed = sample.triggerR > 0

      if (
        buttons === baseline.buttons
        && triggerLPressed === baseline.triggerLPressed
        && triggerRPressed === baseline.triggerRPressed
      ) {
        return null
      }

      const previous = baseline
      const state: ButtonDetectionState = {
        buttons,
        triggerLPressed,
        triggerRPressed,
      }
      const eventState: ButtonDetectionState = {
        buttons,
        triggerLPressed,
        triggerRPressed,
      }
      const activeTimestampMs = activeDurationAt(nowMs)
      const elapsedMs = Math.max(
        0,
        activeTimestampMs - lastChangeActiveTimestampMs,
      )
      const event: ButtonDetectionEvent = {
        id: nextEventId,
        timestampEpochMs: epochMs,
        elapsedMs,
        activeTimestampMs,
        state: eventState,
        pressedButtons: (buttons & ~previous.buttons) >>> 0,
        releasedButtons: (previous.buttons & ~buttons) >>> 0,
        triggerLChange: triggerLPressed === previous.triggerLPressed
          ? null
          : triggerLPressed ? 'pressed' : 'released',
        triggerRChange: triggerRPressed === previous.triggerRPressed
          ? null
          : triggerRPressed ? 'pressed' : 'released',
        layout: sample.layout,
        deviceKey: sample.deviceKey,
      }

      nextEventId += 1
      baseline = state
      lastChangeActiveTimestampMs = activeTimestampMs
      totalChanges += 1
      peakActiveCount = Math.max(peakActiveCount, countActiveInputs(state))
      recentEventActiveTimestamps.push(activeTimestampMs)
      pruneRecentEvents(activeTimestampMs)
      appendHistory(event)
      return event
    },

    pause(nowMs: number, reason: ButtonDetectionPauseReason = null): void {
      pauseRecording(nowMs, reason)
    },

    resume(
      sample: ButtonDetectionSample,
      nowMs: number,
      _epochMs: number,
    ): void {
      establishBaseline(sample, nowMs)
    },

    clear(
      sample: ButtonDetectionSample,
      nowMs: number,
      _epochMs: number,
    ): void {
      historyStart = 0
      historyLength = 0
      recentEventActiveTimestamps.length = 0
      recentEventStart = 0
      nextEventId = 1
      totalChanges = 0
      peakActiveCount = 0
      accumulatedActiveMs = 0
      lastChangeActiveTimestampMs = 0
      baseline = normalizeButtonDetectionState(sample)
      deviceKey = sample.deviceKey

      if (status === 'recording') {
        segmentStartedAtMs = nowMs
      } else {
        segmentStartedAtMs = null
      }
    },

    getSnapshot(nowMs: number): ButtonDetectionSnapshot {
      const activeDurationMs = activeDurationAt(nowMs)
      pruneRecentEvents(activeDurationMs)
      const frequencyDurationMs = Math.min(
        activeDurationMs,
        frequencyWindowMs,
      )
      const recentEventCount = recentEventActiveTimestamps.length - recentEventStart
      const frequencyHz = frequencyDurationMs > 0
        ? Math.round((recentEventCount * 1_000 / frequencyDurationMs) * 10) / 10
        : 0

      return {
        currentActiveCount: countActiveInputs(baseline),
        peakActiveCount,
        totalChanges,
        activeDurationMs,
        frequencyHz,
        status,
        pauseReason,
      }
    },
  }
}

export const DPAD_CROSSTALK_MAX_TARGET = 2_000
export const DPAD_DIRECTIONS = [
  'up',
  'down',
  'left',
  'right',
  'up-left',
  'up-right',
  'down-left',
  'down-right',
] as const

export type DpadDirection = typeof DPAD_DIRECTIONS[number]
export type DpadCrosstalkStatus = 'idle' | 'recording' | 'complete'

export interface DpadCrosstalkEntry {
  readonly id: number
  readonly direction: DpadDirection
  readonly elapsedMs: number | null
}

export interface DpadCrosstalkSnapshot {
  readonly status: DpadCrosstalkStatus
  readonly target: number
  readonly total: number
  readonly counts: Readonly<Record<DpadDirection, number>>
}

export interface DpadCrosstalkRecorder {
  readonly status: DpadCrosstalkStatus
  readonly historyLength: number
  start(
    sample: ButtonDetectionSample,
    target: number,
    nowMs: number,
    includeDiagonals?: boolean,
    independentCounting?: boolean,
  ): void
  consume(sample: ButtonDetectionSample, nowMs: number): DpadCrosstalkEntry | null
  stop(): void
  reset(): void
  historyAt(index: number): DpadCrosstalkEntry | undefined
  getSnapshot(): DpadCrosstalkSnapshot
}

const DPAD_MASK = CM_BTN.UP | CM_BTN.DOWN | CM_BTN.LEFT | CM_BTN.RIGHT

export function normalizeDpadCrosstalkTarget(value: number, fallback = 100): number {
  const normalizedFallback = Math.min(
    DPAD_CROSSTALK_MAX_TARGET,
    Math.max(1, Math.trunc(Number.isFinite(fallback) ? fallback : 100)),
  )
  if (!Number.isFinite(value)) {
    return normalizedFallback
  }
  return Math.min(DPAD_CROSSTALK_MAX_TARGET, Math.max(1, Math.trunc(value)))
}

export function resolveDpadDirection(buttons: number): DpadDirection | null {
  const mask = buttons & DPAD_MASK
  const vertical = mask & (CM_BTN.UP | CM_BTN.DOWN)
  const horizontal = mask & (CM_BTN.LEFT | CM_BTN.RIGHT)
  if (
    vertical === (CM_BTN.UP | CM_BTN.DOWN)
    || horizontal === (CM_BTN.LEFT | CM_BTN.RIGHT)
  ) {
    return null
  }

  switch (mask) {
    case CM_BTN.UP: return 'up'
    case CM_BTN.DOWN: return 'down'
    case CM_BTN.LEFT: return 'left'
    case CM_BTN.RIGHT: return 'right'
    case CM_BTN.UP | CM_BTN.LEFT: return 'up-left'
    case CM_BTN.UP | CM_BTN.RIGHT: return 'up-right'
    case CM_BTN.DOWN | CM_BTN.LEFT: return 'down-left'
    case CM_BTN.DOWN | CM_BTN.RIGHT: return 'down-right'
    default: return null
  }
}

function emptyDpadCounts(): Record<DpadDirection, number> {
  return Object.fromEntries(
    DPAD_DIRECTIONS.map(direction => [direction, 0]),
  ) as Record<DpadDirection, number>
}

export function createDpadCrosstalkRecorder(): DpadCrosstalkRecorder {
  const history: DpadCrosstalkEntry[] = []
  let counts = emptyDpadCounts()
  let status: DpadCrosstalkStatus = 'idle'
  let target = 100
  let deviceKey = ''
  let previousMask = 0
  let lastRecordedAtMs: number | null = null
  let includeDiagonals = true
  let independentCounting = false

  const clear = (): void => {
    history.length = 0
    counts = emptyDpadCounts()
    lastRecordedAtMs = null
  }

  return {
    get status(): DpadCrosstalkStatus {
      return status
    },

    get historyLength(): number {
      return history.length
    },

    start(sample, requestedTarget, nowMs, shouldIncludeDiagonals = true, shouldCountIndependently = false): void {
      clear()
      target = normalizeDpadCrosstalkTarget(requestedTarget)
      deviceKey = sample.deviceKey
      previousMask = sample.buttons & DPAD_MASK
      lastRecordedAtMs = nowMs
      includeDiagonals = shouldIncludeDiagonals
      independentCounting = shouldCountIndependently
      status = sample.connected ? 'recording' : 'idle'
    },

    consume(sample, nowMs): DpadCrosstalkEntry | null {
      if (status !== 'recording') {
        return null
      }
      if (!sample.connected || sample.deviceKey !== deviceKey) {
        status = 'idle'
        return null
      }

      const currentMask = sample.buttons & DPAD_MASK
      const hasDirectionChange = currentMask !== previousMask
      const pressedMask = currentMask & ~previousMask
      previousMask = currentMask
      if (!hasDirectionChange) {
        return null
      }

      // 非独立模式只记录新增按下的方向，松开组合中的旧方向不会重复计入。
      const masks = !includeDiagonals && !independentCounting
        ? [CM_BTN.UP, CM_BTN.DOWN, CM_BTN.LEFT, CM_BTN.RIGHT].filter(mask => (pressedMask & mask) !== 0)
        : [currentMask]
      let lastEntry: DpadCrosstalkEntry | null = null
      for (const mask of masks) {
        const direction = resolveDpadDirection(mask)
        if (direction === null || (!includeDiagonals && direction.includes('-'))) {
          continue
        }

        const entry: DpadCrosstalkEntry = {
          id: history.length + 1,
          direction,
          elapsedMs: history.length === 0 || lastRecordedAtMs === null
            ? null
            : Math.max(0, nowMs - lastRecordedAtMs),
        }
        history.push(entry)
        counts[direction] += 1
        lastRecordedAtMs = nowMs
        lastEntry = entry
        if (history.length >= target) {
          status = 'complete'
          break
        }
      }
      return lastEntry
    },

    stop(): void {
      if (status === 'recording') {
        status = 'idle'
      }
    },

    reset(): void {
      clear()
      status = 'idle'
    },

    historyAt(index): DpadCrosstalkEntry | undefined {
      return history[index]
    },

    getSnapshot(): DpadCrosstalkSnapshot {
      return {
        status,
        target,
        total: history.length,
        counts: { ...counts },
      }
    },
  }
}
