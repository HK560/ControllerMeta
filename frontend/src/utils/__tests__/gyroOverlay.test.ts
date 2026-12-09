import test from 'node:test'
import assert from 'node:assert/strict'

import {
  createEmptyGyroOverlayState,
  applyImuOverlayEvent,
  formatGyroOverlayValue,
  formatGyroOverlaySampleRate,
  resolveGyroOverlayViewOptions,
  resetGyroOverlayState,
} from '../gyroOverlay.ts'

test('fills current gyro and accel values from imu_data samples', () => {
  const state = createEmptyGyroOverlayState()
  applyImuOverlayEvent(state, {
    type: 'imu_data',
    samples: [
      { gx: 1, gy: 2, gz: 3, ax: 0.1, ay: 0.2, az: 0.3, t: 10 },
      { gx: 4, gy: 5, gz: 6, ax: 0.4, ay: 0.5, az: 0.6, t: 20 },
    ],
  })

  assert.deepEqual(state.gyro, { x: 4, y: 5, z: 6 })
  assert.deepEqual(state.accel, { x: 0.4, y: 0.5, z: 0.6 })
  assert.equal(state.hasSample, true)
})

test('normalizes imu_state frames into current gyro and accel values', () => {
  const state = createEmptyGyroOverlayState()
  applyImuOverlayEvent(state, {
    type: 'imu_state',
    quaternion: [0, 0, 0, 1],
    accelerometer: [0.7, 0.8, 0.9],
    gyroscope: [7, 8, 9],
  })

  assert.deepEqual(state.gyro, { x: 7, y: 8, z: 9 })
  assert.deepEqual(state.accel, { x: 0.7, y: 0.8, z: 0.9 })
  assert.equal(state.hasSample, true)
})

test('clears to placeholder state when no valid sample has been received', () => {
  const state = createEmptyGyroOverlayState()
  applyImuOverlayEvent(state, {
    type: 'imu_data',
    samples: [{ gx: 2, gy: 3, gz: 4, ax: 1, ay: 1, az: 1, t: 1 }],
  })

  state.hasSample = false

  assert.equal(formatGyroOverlayValue(state.gyro.x, state.hasSample), '--')
  assert.equal(formatGyroOverlaySampleRate(0, state.hasSample), '--')
})

test('formats numeric values and sample rate for the hud', () => {
  assert.equal(formatGyroOverlayValue(12.345, true), '12.35')
  assert.equal(formatGyroOverlayValue(-0.1234, true), '-0.12')
  assert.equal(formatGyroOverlaySampleRate(997.4, true), '997')
})

test('resets overlay state back to the empty placeholder state', () => {
  const state = createEmptyGyroOverlayState()
  applyImuOverlayEvent(state, {
    type: 'imu_data',
    samples: [{ gx: 9, gy: 8, gz: 7, ax: 0.9, ay: 0.8, az: 0.7, t: 1 }],
  })

  resetGyroOverlayState(state)

  assert.deepEqual(state.gyro, { x: 0, y: 0, z: 0 })
  assert.deepEqual(state.accel, { x: 0, y: 0, z: 0 })
  assert.equal(state.hasSample, false)
})

test('detects the status-only overlay mode and optional style params from query params', () => {
  assert.deepEqual(
    resolveGyroOverlayViewOptions('http://localhost:24560/#gyro-overlay?s'),
    { statusOnly: true, transparentBg: false, xColor: null, yColor: null, zColor: null },
  )

  assert.deepEqual(
    resolveGyroOverlayViewOptions('http://localhost:24560/?desktop-overlay=1&overlay-id=abc#gyro-overlay'),
    { statusOnly: false, transparentBg: false, xColor: null, yColor: null, zColor: null },
  )

  assert.deepEqual(
    resolveGyroOverlayViewOptions('http://localhost:24560/?desktop-overlay=1&overlay-id=abc#gyro-overlay?s&bg=0&xColor=ff0000&yColor=00ff00&zColor=0000ff'),
    { statusOnly: true, transparentBg: true, xColor: '#ff0000', yColor: '#00ff00', zColor: '#0000ff' },
  )
})
