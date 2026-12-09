import assert from 'node:assert/strict'
import test from 'node:test'
import { readFileSync } from 'node:fs'
import { runInNewContext } from 'node:vm'
import { applyDeviceListState, applyPendingGamepadData, queueGamepadData, state } from '../../composables/useAppState.ts'

const features = {
  gripRumble: true, leftTriggerRumble: false, rightTriggerRumble: false,
  adaptiveTriggers: true, motion: true, gyroCalibration: true,
  statsOnly: true, rawLatency: true, rumbleReason: ''
}

test('device selection refreshes connection, identity, layout and panels without waiting for an input report', () => {
  state.connected = false
  state.selectedDeviceId = 'old'
  state.deviceName = 'Old controller'
  state.layoutType = 'xbox'
  state.hasMotion = false
  state.reportRate = 1000
  queueGamepadData({ type: 'gamepad_data', deviceName: 'Old controller', buttons: 1, layoutType: 'xbox' })
  applyDeviceListState({ type: 'device_list', selectedId: 'new', rumbleSession: 'new-session', devices: [
    { id: 'new', name: 'Quiet DualSense', connected: true, protocol: 'HID', dataSource: 'auto', layoutType: 'ds5', features }
  ] })
  applyPendingGamepadData(false, false)
  assert.equal(state.connected, true)
  assert.equal(state.deviceName, 'Quiet DualSense')
  assert.equal(state.layoutType, 'ds5')
  assert.equal(state.hasMotion, true)
  assert.equal(state.hasAdaptiveTriggers, true)
  assert.equal(state.buttons, 0)
  assert.equal(state.reportRate, 0)
  queueGamepadData({ type: 'gamepad_data', connected: true, reportRate: 100 })
  applyPendingGamepadData(false, false)
  assert.equal(state.hasMotion, true)
  assert.equal(state.hasAdaptiveTriggers, true)
  assert.equal(state.profileName, 'Quiet DualSense')
})

test('an unchanged list preserves live input, while a source change clears the previous source', () => {
  const device = state.devices[0]
  state.buttons = 12
  state.reportRate = 500
  applyDeviceListState({ type: 'device_list', selectedId: device.id, rumbleSession: state.rumbleSession, devices: [{ ...device }] })
  assert.equal(state.buttons, 12)
  assert.equal(state.reportRate, 500)
  applyDeviceListState({ type: 'device_list', selectedId: device.id, rumbleSession: 'another-session', devices: [
    { ...device, dataSource: 'gameinput', features: { ...features, adaptiveTriggers: false, gyroCalibration: false } }
  ] })
  assert.equal(state.buttons, 0)
  assert.equal(state.hasAdaptiveTriggers, false)
})

test('removing the selected device clears the panels without waiting for a disconnect sample', () => {
  applyDeviceListState({ type: 'device_list', selectedId: '', devices: [] })
  assert.equal(state.connected, false)
  assert.equal(state.hasMotion, false)
  assert.equal(state.hasAdaptiveTriggers, false)
  assert.equal(state.deviceName, '')
})

test('the inspector rejects delayed replies for an old selection or superseded request', () => {
  const source = readFileSync(new URL('../../components/DeviceInspector.vue', import.meta.url), 'utf8')
  const handlerSource = source.slice(source.indexOf('function handleMessage('), source.indexOf('function refreshInfo('))
  const devices = { value: [] as unknown[] }
  const connected = { value: true }
  const context = { devices, connected, selectedDeviceIndex: { value: 0 }, runningReportRate: { value: 0 },
    detailRequestId: 'current-request', debugRequestId: '', globalState: { selectedDeviceId: 'current-device' }, pendingDebugResolve: null }
  const handleMessage = runInNewContext(`${handlerSource}; handleMessage`, context)
  handleMessage({ data: { type: 'device_detail', deviceId: 'old-device', requestId: 'old-request', data: [{ productName: 'Old' }] } })
  assert.equal(devices.value.length, 0)
  handleMessage({ data: { type: 'device_detail', deviceId: 'current-device', requestId: 'old-request', data: [{ productName: 'Old route' }] } })
  assert.equal(devices.value.length, 0)
  handleMessage({ data: { type: 'device_detail', deviceId: 'current-device', requestId: 'current-request', data: [{ productName: 'Current' }] } })
  assert.equal((devices.value[0] as { productName: string }).productName, 'Current')
  handleMessage({ data: { type: 'device_detail', deviceId: 'current-device', requestId: 'current-request', data: [] } })
  assert.equal(connected.value, false)
})
