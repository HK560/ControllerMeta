import assert from 'node:assert/strict'
import test from 'node:test'

import { CM_BTN } from '../GamepadButtons.ts'
import {
  createButtonDetectionRecorder,
  createDpadCrosstalkRecorder,
  normalizeButtonDetectionState,
  normalizeDpadCrosstalkTarget,
  resolveDpadDirection,
  type ButtonDetectionSample,
} from '../buttonDetection.ts'

const sample = (
  overrides: Partial<ButtonDetectionSample> = {},
): ButtonDetectionSample => ({
  connected: true,
  deviceKey: 'device-a',
  buttons: 0,
  triggerL: 0,
  triggerR: 0,
  layout: 'xbox',
  ...overrides,
})

test('records A+B to B as one change with A released', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample({ buttons: CM_BTN.A | CM_BTN.B }), 100, 1_000)

  const event = recorder.consume(sample({ buttons: CM_BTN.B }), 220, 1_120)

  assert.ok(event)
  assert.equal(event.elapsedMs, 120)
  assert.equal(event.state.buttons, CM_BTN.B)
  assert.equal(event.releasedButtons, CM_BTN.A)
  assert.equal(event.pressedButtons, 0)
  assert.equal(recorder.historyLength, 1)
})

test('treats every positive trigger value as the same pressed state', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)

  assert.equal(
    recorder.consume(sample({ triggerL: 1 }), 10, 1_010)?.triggerLChange,
    'pressed',
  )
  assert.equal(recorder.consume(sample({ triggerL: 128 }), 20, 1_020), null)
  assert.equal(recorder.consume(sample({ triggerL: 255 }), 30, 1_030), null)
  assert.equal(
    recorder.consume(sample({ triggerL: 0 }), 40, 1_040)?.triggerLChange,
    'released',
  )
  assert.equal(recorder.historyLength, 2)
})

test('records no event for an identical complete input state', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample({ buttons: CM_BTN.A, triggerR: 1 }), 0, 1_000)

  assert.equal(
    recorder.consume(sample({ buttons: CM_BTN.A, triggerR: 200 }), 10, 1_010),
    null,
  )
})

test('normalizes the button mask to an unsigned 32-bit integer', () => {
  assert.equal(normalizeButtonDetectionState(sample({ buttons: -1 })).buttons, 0xffff_ffff)
})

test('excludes paused time and rebuilds the baseline on resume', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)
  recorder.consume(sample({ buttons: CM_BTN.A }), 100, 1_100)
  recorder.pause(150)

  assert.equal(recorder.consume(sample({ buttons: CM_BTN.B }), 800, 1_800), null)

  recorder.resume(sample({ buttons: CM_BTN.B }), 1_000, 2_000)
  const event = recorder.consume(sample(), 1_100, 2_100)

  assert.equal(event?.elapsedMs, 100)
  assert.equal(event?.activeTimestampMs, 250)
  assert.equal(recorder.getSnapshot(1_100).activeDurationMs, 250)
  assert.equal(recorder.pauseReason, null)
})

test('clear resets history and statistics without changing recording status', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)
  recorder.consume(sample({ buttons: CM_BTN.A }), 10, 1_010)
  recorder.clear(sample({ buttons: CM_BTN.A }), 20, 1_020)

  assert.equal(recorder.status, 'recording')
  assert.equal(recorder.historyLength, 0)
  assert.equal(recorder.getSnapshot(20).totalChanges, 0)
  assert.equal(recorder.getSnapshot(20).peakActiveCount, 0)
  assert.equal(recorder.getSnapshot(20).frequencyHz, 0)
  assert.equal(recorder.getSnapshot(20).activeDurationMs, 0)
  assert.equal(recorder.consume(sample(), 30, 1_030)?.elapsedMs, 10)
})

test('pauses when the connected device changes', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)

  assert.equal(
    recorder.consume(sample({ deviceKey: 'device-b' }), 10, 1_010),
    null,
  )
  assert.equal(recorder.status, 'paused')
  assert.equal(recorder.pauseReason, 'device_changed')
  assert.equal(recorder.historyLength, 0)
})

test('pauses when the current device disconnects', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)

  assert.equal(recorder.consume(sample({ connected: false }), 25, 1_025), null)
  assert.equal(recorder.status, 'paused')
  assert.equal(recorder.pauseReason, 'disconnected')
  assert.equal(recorder.getSnapshot(500).activeDurationMs, 25)
})

test('supports explicit view-left pauses without recording an event', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)

  recorder.pause(40, 'view_left')

  assert.equal(recorder.status, 'paused')
  assert.equal(recorder.pauseReason, 'view_left')
  assert.equal(recorder.historyLength, 0)
})

test('keeps only the newest events up to the configured capacity', () => {
  const recorder = createButtonDetectionRecorder({ maxHistory: 3 })
  recorder.start(sample(), 0, 1_000)
  recorder.consume(sample({ buttons: CM_BTN.A }), 10, 1_010)
  recorder.consume(sample(), 20, 1_020)
  recorder.consume(sample({ buttons: CM_BTN.B }), 30, 1_030)
  recorder.consume(sample(), 40, 1_040)

  assert.equal(recorder.historyLength, 3)
  assert.equal(recorder.historyAtNewest(0)?.id, 4)
  assert.equal(recorder.historyAtNewest(2)?.id, 2)
  assert.equal(recorder.historyAtNewest(3), undefined)
})

test('calculates current count, peak count, frequency, and active duration', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)
  recorder.consume(sample({ buttons: CM_BTN.A }), 100, 1_100)
  recorder.consume(sample({ buttons: CM_BTN.A | CM_BTN.B }), 200, 1_200)
  recorder.consume(sample(), 1_000, 2_000)

  const snapshot = recorder.getSnapshot(1_100)

  assert.equal(snapshot.currentActiveCount, 0)
  assert.equal(snapshot.peakActiveCount, 2)
  assert.equal(snapshot.totalChanges, 3)
  assert.equal(snapshot.activeDurationMs, 1_100)
  assert.equal(snapshot.frequencyHz, 2.7)
  assert.equal(snapshot.status, 'recording')
  assert.equal(snapshot.pauseReason, null)
})

test('uses only the recent active-time frequency window', () => {
  const recorder = createButtonDetectionRecorder({ frequencyWindowMs: 1_000 })
  recorder.start(sample(), 0, 1_000)
  recorder.consume(sample({ buttons: CM_BTN.A }), 100, 1_100)
  recorder.consume(sample(), 500, 1_500)
  recorder.consume(sample({ buttons: CM_BTN.B }), 1_000, 2_000)

  assert.equal(recorder.getSnapshot(1_500).frequencyHz, 2)
})

test('only pauses from recording and preserves the first pause reason', () => {
  const recorder = createButtonDetectionRecorder()

  recorder.pause(10, 'view_left')
  assert.equal(recorder.status, 'idle')
  assert.equal(recorder.pauseReason, null)

  recorder.start(sample(), 20, 1_020)
  recorder.pause(30, 'device_changed')
  recorder.pause(40, 'view_left')

  assert.equal(recorder.status, 'paused')
  assert.equal(recorder.pauseReason, 'device_changed')
  assert.equal(recorder.getSnapshot(100).activeDurationMs, 10)
})

test('does not share mutable event state with the internal baseline', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)

  const event = recorder.consume(sample({ buttons: CM_BTN.A }), 10, 1_010)
  assert.ok(event)

  ;(event.state as { buttons: number }).buttons = CM_BTN.B

  assert.equal(recorder.consume(sample({ buttons: CM_BTN.A }), 20, 1_020), null)
  assert.equal(recorder.historyLength, 1)

  if (false) {
    // @ts-expect-error Public event fields are immutable.
    event.elapsedMs = 20
    // @ts-expect-error Public state fields are immutable.
    event.state.buttons = CM_BTN.B
  }
})

test('clear rebuilds the current baseline while idle or paused', () => {
  const idleRecorder = createButtonDetectionRecorder()
  idleRecorder.clear(
    sample({ buttons: CM_BTN.A, triggerL: 1, deviceKey: 'device-b' }),
    10,
    1_010,
  )

  assert.equal(idleRecorder.status, 'idle')
  assert.equal(idleRecorder.getSnapshot(10).currentActiveCount, 2)

  const pausedRecorder = createButtonDetectionRecorder()
  pausedRecorder.start(sample(), 0, 1_000)
  pausedRecorder.pause(20, 'view_left')
  pausedRecorder.clear(
    sample({ buttons: CM_BTN.A | CM_BTN.B, deviceKey: 'device-b' }),
    30,
    1_030,
  )

  assert.equal(pausedRecorder.status, 'paused')
  assert.equal(pausedRecorder.pauseReason, 'view_left')
  assert.equal(pausedRecorder.getSnapshot(100).currentActiveCount, 2)
  assert.equal(pausedRecorder.getSnapshot(100).activeDurationMs, 0)
})

test('defaults to a 2000-event ring buffer', () => {
  const recorder = createButtonDetectionRecorder()
  recorder.start(sample(), 0, 1_000)

  for (let id = 1; id <= 2_001; id += 1) {
    recorder.consume(
      sample({ buttons: id % 2 === 0 ? 0 : CM_BTN.A }),
      id,
      1_000 + id,
    )
  }

  assert.equal(recorder.historyLength, 2_000)
  assert.equal(recorder.historyAtNewest(0)?.id, 2_001)
  assert.equal(recorder.historyAtNewest(1_999)?.id, 2)
})

test('resolves the eight valid D-pad directions and rejects conflicts', () => {
  assert.equal(resolveDpadDirection(CM_BTN.UP), 'up')
  assert.equal(resolveDpadDirection(CM_BTN.DOWN | CM_BTN.RIGHT), 'down-right')
  assert.equal(resolveDpadDirection(CM_BTN.A | CM_BTN.LEFT), 'left')
  assert.equal(resolveDpadDirection(0), null)
  assert.equal(resolveDpadDirection(CM_BTN.UP | CM_BTN.DOWN), null)
})

test('records D-pad direction changes with timing and stops exactly at the target', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample({ buttons: CM_BTN.UP }), 2, 100)

  assert.equal(recorder.consume(sample({ buttons: CM_BTN.UP }), 110), null)
  assert.equal(recorder.consume(sample(), 120), null)
  assert.deepEqual(recorder.consume(sample({ buttons: CM_BTN.RIGHT }), 150), {
    id: 1,
    direction: 'right',
    elapsedMs: null,
  })
  assert.deepEqual(
    recorder.consume(sample({ buttons: CM_BTN.RIGHT | CM_BTN.UP }), 185),
    { id: 2, direction: 'up-right', elapsedMs: 35 },
  )
  assert.equal(recorder.status, 'complete')
  assert.equal(recorder.consume(sample({ buttons: CM_BTN.LEFT }), 200), null)
  assert.equal(recorder.getSnapshot().counts.right, 1)
  assert.equal(recorder.getSnapshot().counts['up-right'], 1)
})

test('records a cardinal direction when a diagonal rolls back to it', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample(), 10, 0)

  recorder.consume(sample({ buttons: CM_BTN.UP }), 10)
  recorder.consume(sample({ buttons: CM_BTN.UP | CM_BTN.RIGHT }), 20)
  const rolledBack = recorder.consume(sample({ buttons: CM_BTN.RIGHT }), 30)

  assert.deepEqual(rolledBack, {
    id: 3,
    direction: 'right',
    elapsedMs: 10,
  })
  assert.equal(recorder.getSnapshot().counts.right, 1)
})

test('can exclude diagonal states without losing later cardinal transitions', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample(), 10, 0, false, true)

  recorder.consume(sample({ buttons: CM_BTN.UP }), 10)
  recorder.consume(sample({ buttons: CM_BTN.UP | CM_BTN.RIGHT }), 20)
  recorder.consume(sample({ buttons: CM_BTN.RIGHT }), 30)

  assert.equal(recorder.historyLength, 2)
  assert.equal(recorder.historyAt(0)?.direction, 'up')
  assert.deepEqual(recorder.historyAt(1), {
    id: 2,
    direction: 'right',
    elapsedMs: 20,
  })
  assert.equal(recorder.getSnapshot().counts['up-right'], 0)
})

test('counts newly pressed directions immediately when independent counting is off', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample(), 10, 0, false, false)

  recorder.consume(sample({ buttons: CM_BTN.LEFT }), 10)
  assert.deepEqual(recorder.consume(sample({ buttons: CM_BTN.LEFT | CM_BTN.UP }), 20), {
    id: 2, direction: 'up', elapsedMs: 10,
  })
  assert.equal(recorder.consume(sample({ buttons: CM_BTN.LEFT | CM_BTN.UP }), 25), null)
  assert.equal(recorder.consume(sample({ buttons: CM_BTN.UP }), 30), null)
  recorder.consume(sample({ buttons: CM_BTN.UP | CM_BTN.LEFT }), 40)

  assert.equal(recorder.historyLength, 3)
  assert.equal(recorder.getSnapshot().counts.left, 2)
  assert.equal(recorder.getSnapshot().counts.up, 1)
})

test('defaults to independent counting off', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample(), 10, 0, false)

  recorder.consume(sample({ buttons: CM_BTN.LEFT }), 10)
  assert.deepEqual(recorder.consume(sample({ buttons: CM_BTN.LEFT | CM_BTN.UP }), 20), {
    id: 2, direction: 'up', elapsedMs: 10,
  })
})

test('waits for a single held direction when independent counting is on', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample(), 10, 0, false, true)

  recorder.consume(sample({ buttons: CM_BTN.LEFT }), 10)
  assert.equal(recorder.consume(sample({ buttons: CM_BTN.LEFT | CM_BTN.UP }), 20), null)
  assert.deepEqual(recorder.consume(sample({ buttons: CM_BTN.UP }), 30), {
    id: 2, direction: 'up', elapsedMs: 20,
  })
})

test('ignores independent counting when diagonal counting is enabled', () => {
  for (const independentCounting of [false, true]) {
    const recorder = createDpadCrosstalkRecorder()
    recorder.start(sample(), 10, 0, true, independentCounting)
    recorder.consume(sample({ buttons: CM_BTN.LEFT }), 10)
    recorder.consume(sample({ buttons: CM_BTN.LEFT | CM_BTN.UP }), 20)
    recorder.consume(sample({ buttons: CM_BTN.UP }), 30)
    assert.deepEqual([0, 1, 2].map(index => recorder.historyAt(index)?.direction), [
      'left', 'up-left', 'up',
    ])
  }
})

test('counts simultaneous new directions and respects the target in non-independent mode', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample(), 3, 0, false, false)
  recorder.consume(sample({ buttons: CM_BTN.UP | CM_BTN.LEFT }), 10)
  assert.equal(recorder.historyLength, 2)
  assert.equal(recorder.getSnapshot().counts.up, 1)
  assert.equal(recorder.getSnapshot().counts.left, 1)
  recorder.consume(sample({ buttons: CM_BTN.DOWN | CM_BTN.RIGHT }), 20)
  assert.equal(recorder.historyLength, 3)
  assert.equal(recorder.status, 'complete')
})

test('does not count directions already held at start in non-independent mode', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample({ buttons: CM_BTN.LEFT }), 10, 0, false, false)
  assert.equal(recorder.consume(sample({ buttons: CM_BTN.LEFT }), 10), null)
  assert.equal(recorder.consume(sample({ buttons: CM_BTN.LEFT | CM_BTN.UP }), 20)?.direction, 'up')
  assert.equal(recorder.consume(sample(), 30), null)
  assert.equal(recorder.consume(sample({ buttons: CM_BTN.UP }), 40)?.direction, 'up')
  assert.equal(recorder.historyLength, 2)
})

test('ignores unrelated input, resets cleanly, and stops on device changes', () => {
  const recorder = createDpadCrosstalkRecorder()
  recorder.start(sample(), 10, 0)

  assert.equal(recorder.consume(sample({ buttons: CM_BTN.A }), 10), null)
  recorder.consume(sample({ buttons: CM_BTN.LEFT }), 20)
  recorder.consume(sample({ deviceKey: 'device-b', buttons: CM_BTN.RIGHT }), 30)
  assert.equal(recorder.status, 'idle')
  assert.equal(recorder.historyLength, 1)

  recorder.reset()
  assert.equal(recorder.historyLength, 0)
  assert.equal(recorder.getSnapshot().total, 0)
  assert.deepEqual(Object.values(recorder.getSnapshot().counts), Array(8).fill(0))
})

test('normalizes custom D-pad targets to a bounded positive integer', () => {
  assert.equal(normalizeDpadCrosstalkTarget(Number.NaN), 100)
  assert.equal(normalizeDpadCrosstalkTarget(0), 1)
  assert.equal(normalizeDpadCrosstalkTarget(-5), 1)
  assert.equal(normalizeDpadCrosstalkTarget(10.9), 10)
  assert.equal(normalizeDpadCrosstalkTarget(99_999), 2_000)
})
