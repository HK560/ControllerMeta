import test from 'node:test'
import assert from 'node:assert/strict'

import {
  isDsControllerDevice,
  shouldShowBatteryIndicator,
  getBatteryLevelCategory,
  getBatteryStatusLabel,
  formatBatteryTooltip
} from '../batteryPresentation.ts'

test('isDsControllerDevice correctly identifies PlayStation / DualSense / DualShock devices', () => {
  assert.equal(
    isDsControllerDevice({
      connected: true,
      layoutType: 'playstation',
      deviceName: 'Wireless Controller'
    }),
    true
  )

  assert.equal(
    isDsControllerDevice({
      connected: true,
      layoutType: 'generic',
      deviceName: 'DualSense Wireless Controller'
    }),
    true
  )

  assert.equal(
    isDsControllerDevice({
      connected: true,
      layoutType: 'generic',
      deviceName: 'Sony DualShock 4 Controller'
    }),
    true
  )

  assert.equal(
    isDsControllerDevice({
      connected: true,
      layoutType: 'xbox',
      deviceName: 'Xbox Wireless Controller'
    }),
    false
  )

  assert.equal(
    isDsControllerDevice({
      connected: false,
      layoutType: 'playstation',
      deviceName: 'DualSense'
    }),
    false
  )
})

test('shouldShowBatteryIndicator strictly enforces connection, valid battery percent and DS device criteria', () => {
  // Connected DS with valid battery
  assert.equal(
    shouldShowBatteryIndicator({
      connected: true,
      batteryPercent: 80,
      layoutType: 'playstation',
      deviceName: 'DualSense'
    }),
    true
  )

  // 0% is also a valid battery level
  assert.equal(
    shouldShowBatteryIndicator({
      connected: true,
      batteryPercent: 0,
      layoutType: 'playstation',
      deviceName: 'DualSense'
    }),
    true
  )

  // Negative battery percent (-1: unknown / not supported)
  assert.equal(
    shouldShowBatteryIndicator({
      connected: true,
      batteryPercent: -1,
      layoutType: 'playstation',
      deviceName: 'DualSense'
    }),
    false
  )

  // Undefined battery percent
  assert.equal(
    shouldShowBatteryIndicator({
      connected: true,
      layoutType: 'playstation',
      deviceName: 'DualSense'
    }),
    false
  )

  // Disconnected device
  assert.equal(
    shouldShowBatteryIndicator({
      connected: false,
      batteryPercent: 90,
      layoutType: 'playstation',
      deviceName: 'DualSense'
    }),
    false
  )

  // Non-DS device even if battery is somehow set
  assert.equal(
    shouldShowBatteryIndicator({
      connected: true,
      batteryPercent: 90,
      layoutType: 'xbox',
      deviceName: 'Xbox Wireless Controller'
    }),
    false
  )
})

test('getBatteryLevelCategory resolves categories correctly', () => {
  assert.equal(getBatteryLevelCategory(50, true), 'charging')
  assert.equal(getBatteryLevelCategory(10, true), 'charging')
  assert.equal(getBatteryLevelCategory(10, false), 'critical')
  assert.equal(getBatteryLevelCategory(25, false), 'low')
  assert.equal(getBatteryLevelCategory(60, false), 'medium')
  assert.equal(getBatteryLevelCategory(90, false), 'full')
})

test('getBatteryStatusLabel and formatBatteryTooltip format strings with locale keys', () => {
  const dummyT = (key: string, args?: Record<string, any>) => {
    if (key === 'battery.charging') return '充电中'
    if (key === 'battery.discharging') return '放电中'
    if (key === 'battery.full') return '已充满'
    if (key === 'battery.tooltip') return `DS 手柄电量: ${args?.percent}% (${args?.status})`
    return key
  }

  assert.equal(getBatteryStatusLabel(80, true, dummyT), '充电中')
  assert.equal(getBatteryStatusLabel(100, true, dummyT), '已充满')
  assert.equal(getBatteryStatusLabel(80, false, dummyT), '放电中')

  const tooltip = formatBatteryTooltip(80, true, dummyT)
  assert.equal(tooltip, 'DS 手柄电量: 80% (充电中)')
})
