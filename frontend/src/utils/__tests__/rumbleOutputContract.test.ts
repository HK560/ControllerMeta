import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { runInNewContext } from 'node:vm'
import { reactive, watch } from 'vue'

const root = new URL('../../../../', import.meta.url)
const read = (file: string) => readFileSync(fileURLToPath(new URL(file, root)), 'utf8')

function section(file: string, start: string, end: string) {
  const text = read(file)
  const offset = text.indexOf(start)
  assert.ok(offset >= 0, `Missing ${start}`)
  const limit = text.indexOf(end, offset + start.length)
  assert.ok(limit > offset, `Missing ${end}`)
  return text.slice(offset, limit)
}

test('exact GameInput output survives ambiguous XInput pairing and native split mode', () => {
  const route = section('src/DataPipeline.cpp', 'void DataPipeline::InternalSetVibration', 'void DataPipeline::SetRumbleChannels')
  assert.match(route, /GamepadProtocol::GameInput/)
  assert.match(route, /IsUnifiedDeviceRecognitionEnabled/)
  assert.doesNotMatch(route, /if \(allowCrossProtocolAssists && containerId != GUID_NULL\)/)
  assert.match(route, /filteredTriggerL,\s*filteredTriggerR/)
})

test('GameInput masks unsupported trigger motors to prevent grip emulation', () => {
  const output = section('src/GameInputHelper.cpp', 'bool GameInputHelper::SetRumble', 'bool GameInputHelper::GetTriggers')
  assert.doesNotMatch(output, /IsDualSenseFamily/)
  assert.match(output, /params\.leftTrigger = \(target->supportedRumbleMotors & GameInputRumbleLeftTrigger\)\s*\? std::clamp\(leftTrigger, 0\.0f, 1\.0f\) : 0\.0f/)
  assert.match(output, /params\.rightTrigger = \(target->supportedRumbleMotors & GameInputRumbleRightTrigger\)\s*\? std::clamp\(rightTrigger, 0\.0f, 1\.0f\) : 0\.0f/)
  assert.match(output, /expectedGeneration/)
})

test('ordinary rumble uses the same four-channel change detection as clip playback', () => {
  const update = section('src/DataPipeline.cpp', 'void DataPipeline::UpdateTriggerLinkageState', 'void DataPipeline::UpdateManualRumble')
  assert.match(update, /UpdateManualRumble\(left,\s*right,\s*left,\s*right\)/)
})

test('keep-alive validates its target before considering cached motor values', () => {
  const tick = section('src/DataPipeline.cpp', 'void DataPipeline::TickManualRumbleKeepAlive', 'void DataPipeline::SetLightBar')
  const sync = tick.indexOf('SyncRumbleTarget')
  assert.ok(sync >= 0 && sync < tick.indexOf('m_lastVibLeft == 0.0f'))
  assert.match(read('src/GameInputHelper.cpp'), /entry\.generation\s*=\s*\+\+self->m_nextDeviceGeneration/)
})

test('device selection cancels only the previous output session', () => {
  const stop = section('src/DataPipeline.cpp', 'void DataPipeline::StopAllVibration', 'void DataPipeline::SetGameInputPollingInterval')
  assert.doesNotMatch(stop, /g_gameInputHelper\.StopAll/)
  assert.match(stop, /ResetRumbleOutput/)
  assert.match(read('src/DataPipeline.cpp'), /IsDevicePresent/)
})

test('rumble and linkage IPC require a current device session', () => {
  const ipc = read('src/IpcRouter.cpp')
  for (const command of ['rumble', 'trigger_linkage']) {
    const handler = ipc.slice(ipc.indexOf(`else if (type == "${command}")`))
    assert.match(handler.slice(0, handler.indexOf('\n    else if')), /IsRumbleSessionCurrent/)
  }
  assert.match(read('frontend/src/App.vue'), /rumbleSession/)
  assert.match(read('frontend/src/composables/useIpc.ts'), /state\.rumbleSession/)
})

test('automatic selection and reconnect stop frontend animation synchronously', () => {
  const app = read('frontend/src/App.vue')
  assert.match(app, /watch\(\(\) => state\.rumbleSession/)
  assert.match(app, /flush:\s*'sync'/)
  const reset = section('frontend/src/components/RumbleControl.vue', 'function reset()', 'defineExpose')
  assert.match(reset, /linkageEnabled\.value = false/)
})

test('a session change synchronously cancels playback even when the selected path stays the same', () => {
  const app = read('frontend/src/App.vue')
  const start = app.indexOf('watch(() => state.rumbleSession')
  const endMarker = "}, { flush: 'sync' })"
  const end = app.indexOf(endMarker, start) + endMarker.length
  const state = reactive({ rumbleSession: '7', vibrationLeft: 100, vibrationRight: 200 })
  let cancellations = 0
  const stop = runInNewContext(app.slice(start, end), {
    watch,
    state,
    handleResetRumble: () => { cancellations++ },
  })
  try {
    state.rumbleSession = '8'
    assert.equal(cancellations, 1, 'cancellation must finish before the next animation frame')
    assert.equal(state.vibrationLeft, 0)
    assert.equal(state.vibrationRight, 0)
    state.rumbleSession = '8'
    assert.equal(cancellations, 1, 'an unchanged device list must not interrupt playback')
  } finally {
    stop()
  }
})

test('device reset clears basic linkage and advanced playback without sending to the new target', () => {
  const basic = section('frontend/src/components/RumbleControl.vue', 'function reset()', 'defineExpose')
  const advanced = section('frontend/src/components/AdvancedRumbleControl.vue', 'function reset()', 'watch(currentClip')
  let cancelledBasic = false
  let advancedSendOutput: boolean | undefined
  const linkageEnabled = { value: true }
  const leftMotor = { value: 123 }
  const rightMotor = { value: 456 }
  const advancedReset = runInNewContext(`${advanced}; reset`, {
    stopPlayback: (sendOutput: boolean) => { advancedSendOutput = sendOutput },
  })
  const basicReset = runInNewContext(`${basic}; reset`, {
    clearSim: () => { cancelledBasic = true },
    linkageEnabled,
    leftMotor,
    rightMotor,
    advancedRef: { value: { reset: advancedReset } },
  })
  basicReset()
  assert.equal(cancelledBasic, true)
  assert.equal(linkageEnabled.value, false)
  assert.equal(leftMotor.value, 0)
  assert.equal(rightMotor.value, 0)
  assert.equal(advancedSendOutput, false)
})
