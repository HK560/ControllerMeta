import test from 'node:test'
import assert from 'node:assert/strict'

import {
  createStatsOverlaySession,
  syncStatsOverlaySession,
  formatStatsDuration,
  formatOverlayMetric,
  resolveStatsOverlayDeviceName,
} from '../statsOverlay.ts'

test('starts timing when a connected device first appears', () => {
  const session = createStatsOverlaySession()
  syncStatsOverlaySession(session, { connected: true, deviceName: 'DualSense' }, 1_000)
  assert.equal(session.connectedDeviceName, 'DualSense')
  assert.equal(session.connectedSinceMs, 1_000)
})

test('resets timing when device name changes', () => {
  const session = createStatsOverlaySession()
  syncStatsOverlaySession(session, { connected: true, deviceName: 'Pad A' }, 1_000)
  syncStatsOverlaySession(session, { connected: true, deviceName: 'Pad B' }, 3_500)
  assert.equal(session.connectedDeviceName, 'Pad B')
  assert.equal(session.connectedSinceMs, 3_500)
})

test('clears timing when disconnected', () => {
  const session = createStatsOverlaySession()
  syncStatsOverlaySession(session, { connected: true, deviceName: 'DualSense' }, 1_000)
  syncStatsOverlaySession(session, { connected: false, deviceName: 'DualSense' }, 2_000)
  assert.equal(session.connectedDeviceName, '')
  assert.equal(session.connectedSinceMs, 0)
})

test('formats short durations as mm:ss', () => {
  assert.equal(formatStatsDuration(24_000), '00:24')
  assert.equal(formatStatsDuration(3_599_000), '59:59')
})

test('formats long durations as hh:mm', () => {
  assert.equal(formatStatsDuration(3_660_000), '01:01')
})

test('formats metrics with precision and fallback placeholders', () => {
  assert.equal(formatOverlayMetric(262.944, 2), '262.94')
  assert.equal(formatOverlayMetric(1.9721, 3), '1.972')
  assert.equal(formatOverlayMetric(undefined, 3), '--')
})

test('resolves device name prioritizing customName when connected', () => {
  // 1. 本地保存的自定义名称优先
  const withCustom = resolveStatsOverlayDeviceName({
    connected: true,
    deviceName: 'Wireless Controller (VID:054C PID:0CE6)',
    customName: '战神专用手柄',
  })
  assert.equal(withCustom.name, '战神专用手柄')
  assert.equal(withCustom.isCustom, true)

  // 2. 无自定义名称时，格式化 VID/PID 后缀为友好名称
  const withVidPid = resolveStatsOverlayDeviceName({
    connected: true,
    deviceName: 'Xbox Wireless Controller (VID:045E PID:02FD)',
  })
  assert.equal(withVidPid.name, 'Xbox Wireless Controller')
  assert.equal(withVidPid.isCustom, false)

  // 3. 不带 VID/PID 后缀的原生名称正常展示
  const plainName = resolveStatsOverlayDeviceName({
    connected: true,
    deviceName: 'Nintendo Switch Pro Controller',
  })
  assert.equal(plainName.name, 'Nintendo Switch Pro Controller')
  assert.equal(plainName.isCustom, false)

  // 4. 未连接时返回空
  const disconnected = resolveStatsOverlayDeviceName({
    connected: false,
    deviceName: 'Xbox Controller',
    customName: '我的手柄',
  })
  assert.equal(disconnected.name, '')
  assert.equal(disconnected.isCustom, false)
})

