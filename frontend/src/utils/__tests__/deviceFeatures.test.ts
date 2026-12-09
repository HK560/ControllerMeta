import assert from 'node:assert/strict'
import test from 'node:test'
import { readFileSync } from 'node:fs'
import { runInNewContext } from 'node:vm'
import { getDeviceFeatures, filterRumbleFrame, canPlayRumbleClip, getStatsOnlyCommand } from '../deviceFeatures.ts'

const supported = {
  gripRumble: true, leftTriggerRumble: false, rightTriggerRumble: false,
  adaptiveTriggers: false, motion: false, gyroCalibration: false,
  statsOnly: false, rawLatency: true, rumbleReason: ''
} as const

test('features belong to the selected protocol entry, never the device name or layout', () => {
  const devices = [
    { id: 'hid', name: 'DualSense', connected: true, protocol: 'HID', features: { ...supported, adaptiveTriggers: true } },
    { id: 'gi', name: 'DualSense', connected: true, protocol: 'GameInput', features: supported }
  ]
  assert.equal(getDeviceFeatures({ connected: true, selectedDeviceId: 'gi', devices }).adaptiveTriggers, false)
  assert.equal(getDeviceFeatures({ connected: true, selectedDeviceId: 'hid', devices }).adaptiveTriggers, true)
  assert.equal(getDeviceFeatures({ connected: true, selectedDeviceId: 'missing', devices }).rumbleReason, 'waiting')
  assert.equal(getDeviceFeatures({ connected: false, selectedDeviceId: 'hid', devices }).gripRumble, false)
  assert.equal(getDeviceFeatures({ connected: true, selectedDeviceId: 'hid', devices: [{ ...devices[0], connected: false }] }).rumbleReason, 'no_device')
})

test('unknown Steam capabilities remain testable while unsupported channels are zeroed independently', () => {
  const frame = { left: 100, right: 200, triggerLeft: 300, triggerRight: 400 }
  assert.deepEqual(filterRumbleFrame(frame, supported), { left: 100, right: 200, triggerLeft: 0, triggerRight: 0 })
  assert.deepEqual(filterRumbleFrame(frame, { ...supported, gripRumble: false, leftTriggerRumble: true }),
    { left: 0, right: 0, triggerLeft: 300, triggerRight: 0 })
  assert.deepEqual(filterRumbleFrame(frame, { ...supported, leftTriggerRumble: null, rightTriggerRumble: null }), frame)
})

test('clips containing only unsupported or muted channels cannot start playback', () => {
  const clip = { initial_state: { left_trigger: 12, right_trigger: 0, large_motor: 0, small_motor: 0 }, events: [] }
  assert.equal(canPlayRumbleClip(clip, supported), false)
  assert.equal(canPlayRumbleClip(clip, { ...supported, leftTriggerRumble: true }), true)
  assert.equal(canPlayRumbleClip(clip, { ...supported, rightTriggerRumble: true }), false)
  assert.equal(canPlayRumbleClip({ ...clip, events: [{ t_us: 0, large_motor: 12, small_motor: 0 }] }, supported), true)
})

test('stats-only commands use the actual protocol source and skip unsupported providers', () => {
  assert.deepEqual(getStatsOnlyCommand('gameinput', 'GameInput', true), { type: 'set_gameinput_stats_only_mode', enabled: true })
  assert.deepEqual(getStatsOnlyCommand('auto', 'HID', true), { type: 'set_acquisition_mode', mode: 'stats_only' })
  assert.deepEqual(getStatsOnlyCommand('auto', 'HID', false, 'wm_input'), { type: 'set_acquisition_mode', mode: 'wm_input' })
  for (const [source, protocol] of [['xinput', 'XInput'], ['steaminput', 'SteamInput'], ['auto', 'DirectInput']]) {
    assert.equal(getStatsOnlyCommand(source, protocol, true), null)
  }
})

test('a delayed motion model load releases its resources after the feature panel is removed', () => {
  const source = readFileSync(new URL('../../components/MotionOrientation.vue', import.meta.url), 'utf8')
  const loading = source.slice(source.indexOf('function loadModel('), source.indexOf('function init()'))
  let complete: (gltf: unknown) => void = () => {}
  let released = 0
  const context = {
    gamepadGroup: {} as unknown, currentModelInstance: null, modelLoadRevision: 0,
    modelUrls: { ps5: 'fixture.glb' },
    GLTFLoader: class { load(_url: string, callback: typeof complete) { complete = callback } }
  }
  runInNewContext(`${loading}; loadModel('ps5')`, context)
  context.gamepadGroup = null
  assert.doesNotThrow(() => complete({ scene: { traverse(visit: (node: unknown) => void) {
    visit({ geometry: { dispose() { released++ } }, material: { dispose() { released++ } } })
  } } }))
  assert.equal(released, 2)
})
