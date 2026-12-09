import test from 'node:test'
import assert from 'node:assert/strict'

import {
  MANUAL_RUMBLE_EMIT_INTERVAL_MS,
  shouldEmitManualRumble
} from '../rumbleCadence.ts'

test('manual rumble cadence matches the 16ms backend tick budget', () => {
  assert.equal(MANUAL_RUMBLE_EMIT_INTERVAL_MS, 16)
})

test('manual rumble emits immediately when forced', () => {
  assert.equal(shouldEmitManualRumble({
    now: 5,
    lastSentAt: 5,
    force: true
  }), true)
})

test('manual rumble emits when the configured interval has elapsed', () => {
  assert.equal(shouldEmitManualRumble({
    now: 32,
    lastSentAt: 16
  }), true)
})

test('manual rumble does not emit early before the interval elapses', () => {
  assert.equal(shouldEmitManualRumble({
    now: 20,
    lastSentAt: 10
  }), false)
})
