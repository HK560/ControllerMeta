import { test } from 'node:test'
import assert from 'node:assert/strict'
import {
  parseEzvgRumbleClip,
  sampleRumbleAt,
  sampleRumble4At,
  ezvgToGamepadRumble,
  ezvgToGamepadRumble4,
  formatUs,
  formatTimeMMSS
} from '../ezvgRumble.ts'

test('parseEzvgRumbleClip parses valid EZVG json correctly', () => {
  const jsonStr = JSON.stringify({
    format: 'ezvg-rumble',
    version: 1,
    name: 'Test Clip',
    duration_us: 1000000,
    initial_state: { large_motor: 10, small_motor: 20 },
    events: [
      { t_us: 200000, large_motor: 50, small_motor: 60 },
      { t_us: 100000, large_motor: 30, small_motor: 40 }, // out of order
      { t_us: 500000, large_motor: 100, small_motor: 120 }
    ]
  })

  const clip = parseEzvgRumbleClip(jsonStr, 'test_id_1')
  assert.equal(clip.name, 'Test Clip')
  assert.equal(clip.id, 'test_id_1')
  assert.equal(clip.duration_us, 1000000)
  assert.equal(clip.initial_state.large_motor, 10)
  assert.equal(clip.initial_state.small_motor, 20)
  assert.equal(clip.events.length, 3)

  // Verify sorting
  assert.equal(clip.events[0].t_us, 100000)
  assert.equal(clip.events[1].t_us, 200000)
  assert.equal(clip.events[2].t_us, 500000)
})

test('parseEzvgRumbleClip handles missing fields and defaults', () => {
  const parsed = parseEzvgRumbleClip({
    events: [
      { t_us: 500000, large_motor: 200, small_motor: 150 }
    ]
  })

  assert.equal(parsed.name, 'Custom Rumble Clip')
  assert.equal(parsed.duration_us, 500000)
  assert.equal(parsed.initial_state.large_motor, 0)
  assert.equal(parsed.initial_state.small_motor, 0)
  assert.equal(parsed.events.length, 1)
})

test('parseEzvgRumbleClip throws on invalid input', () => {
  assert.throws(() => parseEzvgRumbleClip('not json'), /Invalid JSON/)
  assert.throws(() => parseEzvgRumbleClip({}), /must contain an events array/)
  assert.throws(() => parseEzvgRumbleClip(null), /must be a JSON object/)
})

test('sampleRumbleAt returns step-wise values correctly', () => {
  const clip = parseEzvgRumbleClip({
    duration_us: 1000000,
    initial_state: { large_motor: 5, small_motor: 10 },
    events: [
      { t_us: 100000, large_motor: 50, small_motor: 60 },
      { t_us: 400000, large_motor: 120, small_motor: 140 },
      { t_us: 800000, large_motor: 0, small_motor: 0 }
    ]
  })

  // Before first event -> initial_state
  assert.deepEqual(sampleRumbleAt(clip, 0), { large_motor: 5, small_motor: 10 })
  assert.deepEqual(sampleRumbleAt(clip, 50000), { large_motor: 5, small_motor: 10 })

  // Exactly at first event
  assert.deepEqual(sampleRumbleAt(clip, 100000), { large_motor: 50, small_motor: 60 })
  // Between first and second
  assert.deepEqual(sampleRumbleAt(clip, 250000), { large_motor: 50, small_motor: 60 })

  // At second event
  assert.deepEqual(sampleRumbleAt(clip, 400000), { large_motor: 120, small_motor: 140 })
  assert.deepEqual(sampleRumbleAt(clip, 799999), { large_motor: 120, small_motor: 140 })

  // At third event
  assert.deepEqual(sampleRumbleAt(clip, 800000), { large_motor: 0, small_motor: 0 })
  assert.deepEqual(sampleRumbleAt(clip, 999999), { large_motor: 0, small_motor: 0 })
})

test('ezvgToGamepadRumble maps 0~255 to 0~65535', () => {
  assert.deepEqual(ezvgToGamepadRumble({ large_motor: 0, small_motor: 0 }), { left: 0, right: 0 })
  assert.deepEqual(ezvgToGamepadRumble({ large_motor: 255, small_motor: 255 }), { left: 65535, right: 65535 })
  assert.deepEqual(ezvgToGamepadRumble({ large_motor: 128, small_motor: 64 }), { left: 128 * 257, right: 64 * 257 })
})

test('formatUs and formatTimeMMSS format correctly', () => {
  assert.equal(formatUs(1500000), '1.50s')
  assert.equal(formatUs(20000000), '20.00s')
  assert.equal(formatTimeMMSS(64200000), '01:04.2')
  assert.equal(formatTimeMMSS(4200000), '00:04.2')
})

test('parseEzvgRumbleClip keeps trigger channels when present', () => {
  const clip = parseEzvgRumbleClip({
    name: 'Trigger Clip',
    duration_us: 1000000,
    initial_state: { large_motor: 0, small_motor: 0, left_trigger: 12, right_trigger: 34 },
    events: [
      { t_us: 100000, large_motor: 40, small_motor: 80, left_trigger: 100, right_trigger: 5 },
      { t_us: 500000, large_motor: 0, small_motor: 0, left_trigger: 0, right_trigger: 200 }
    ]
  })

  assert.equal(clip.hasTrigger, true)
  assert.equal(clip.initial_state.left_trigger, 12)
  assert.equal(clip.initial_state.right_trigger, 34)
  assert.equal(clip.events[0].left_trigger, 100)
  assert.equal(clip.events[0].right_trigger, 5)

  assert.deepEqual(sampleRumble4At(clip, 0), {
    large_motor: 0, small_motor: 0, left_trigger: 12, right_trigger: 34
  })
  assert.deepEqual(sampleRumble4At(clip, 300000), {
    large_motor: 40, small_motor: 80, left_trigger: 100, right_trigger: 5
  })
  assert.deepEqual(sampleRumble4At(clip, 900000), {
    large_motor: 0, small_motor: 0, left_trigger: 0, right_trigger: 200
  })
})

test('sparse trigger events carry the last known value forward', () => {
  const clip = parseEzvgRumbleClip({
    duration_us: 900000,
    initial_state: { large_motor: 0, small_motor: 0, left_trigger: 7, right_trigger: 9 },
    events: [
      { t_us: 100000, large_motor: 10, small_motor: 20, left_trigger: 200 },
      { t_us: 200000, large_motor: 30, small_motor: 40 },
      { t_us: 300000, large_motor: 50, small_motor: 60, right_trigger: 150 }
    ]
  })

  assert.equal(clip.hasTrigger, true)
  // 第二帧未写扳机 -> 沿用第一帧的 left_trigger=200 / 初始 right_trigger=9
  assert.equal(sampleRumble4At(clip, 250000).left_trigger, 200)
  assert.equal(sampleRumble4At(clip, 250000).right_trigger, 9)
  // 第三帧只写 right_trigger -> left 继续保持 200
  assert.equal(sampleRumble4At(clip, 800000).left_trigger, 200)
  assert.equal(sampleRumble4At(clip, 800000).right_trigger, 150)
})

test('clips without trigger fields report hasTrigger=false and zero triggers', () => {
  const clip = parseEzvgRumbleClip({
    duration_us: 500000,
    initial_state: { large_motor: 1, small_motor: 2 },
    events: [{ t_us: 100000, large_motor: 3, small_motor: 4 }]
  })

  assert.equal(clip.hasTrigger, false)
  assert.equal(clip.initial_state.left_trigger, 0)
  assert.equal(clip.initial_state.right_trigger, 0)
  assert.deepEqual(sampleRumble4At(clip, 200000), {
    large_motor: 3, small_motor: 4, left_trigger: 0, right_trigger: 0
  })
})

test('parseEzvgRumbleClip accepts trigger_left / trigger_right aliases', () => {
  const clip = parseEzvgRumbleClip({
    duration_us: 100000,
    events: [{ t_us: 0, large_motor: 0, small_motor: 0, trigger_left: 66, trigger_right: 77 }]
  })
  assert.equal(clip.hasTrigger, true)
  assert.equal(clip.events[0].left_trigger, 66)
  assert.equal(clip.events[0].right_trigger, 77)
})

test('ezvgToGamepadRumble4 scales all four channels', () => {
  assert.deepEqual(
    ezvgToGamepadRumble4({ large_motor: 255, small_motor: 0, left_trigger: 128, right_trigger: 1 }),
    { left: 65535, right: 0, triggerLeft: 128 * 257, triggerRight: 257 }
  )
})
