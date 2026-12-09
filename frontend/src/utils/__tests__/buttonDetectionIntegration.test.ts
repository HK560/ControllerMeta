import assert from 'node:assert/strict'
import { existsSync, readFileSync } from 'node:fs'
import { registerHooks } from 'node:module'
import path from 'node:path'
import test from 'node:test'
import { fileURLToPath } from 'node:url'

import { isReadonly } from 'vue'

import { CM_BTN } from '../GamepadButtons.ts'
import type { ButtonDetectionSample } from '../buttonDetection.ts'

registerHooks({
  resolve(specifier, context, nextResolve) {
    if (specifier.startsWith('.') && path.extname(specifier) === '') {
      return nextResolve(`${specifier}.ts`, context)
    }
    return nextResolve(specifier, context)
  },
})

const buttonDetectionModule = await import('../../composables/useButtonDetection.ts')
const createButtonDetectionController = (
  buttonDetectionModule as typeof buttonDetectionModule & {
    createButtonDetectionController?: (options?: {
      monotonicNow?: () => number
      epochNow?: () => number
    }) => any
  }
).createButtonDetectionController

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const repoRoot = path.resolve(__dirname, '../../../..')

function readRepoFile(relativePath: string): string {
  const absolutePath = path.join(repoRoot, relativePath)
  assert.equal(existsSync(absolutePath), true, `${relativePath} must exist`)
  return readFileSync(absolutePath, 'utf8')
}

function createController(options: {
  monotonicNow?: () => number
  epochNow?: () => number
} = {}): any {
  assert.equal(
    typeof createButtonDetectionController,
    'function',
    'createButtonDetectionController must be exported',
  )
  return createButtonDetectionController(options)
}

function sample(
  deviceKey: string,
  overrides: Partial<ButtonDetectionSample> = {},
): ButtonDetectionSample {
  return {
    connected: true,
    deviceKey,
    buttons: 0,
    triggerL: 0,
    triggerR: 0,
    layout: 'xbox',
    ...overrides,
  }
}

test('routes raw gamepad data through button detection before RAF queuing', () => {
  const source = readRepoFile('frontend/src/composables/useIPC.ts')
  const guardIndex = source.indexOf("if (msg.type !== 'gamepad_data') return")
  const processIndex = source.indexOf(
    'processButtonDetectionMessage(msg, state.selectedDeviceId)',
  )
  const queueIndex = source.indexOf('queueGamepadData(msg)')

  assert.match(
    source,
    /import\s*\{[^}]*handleButtonDetectionDisconnect[^}]*processButtonDetectionMessage[^}]*\}\s*from ['"]\.\/useButtonDetection['"]/s,
  )
  assert.ok(guardIndex >= 0, 'gamepad_data guard must exist')
  assert.ok(processIndex > guardIndex, 'button detection must run after the gamepad_data guard')
  assert.ok(queueIndex > processIndex, 'button detection must run before queueGamepadData')
})

test('notifies button detection before resetting a disconnected gamepad', () => {
  const source = readRepoFile('frontend/src/composables/useIPC.ts')
  const disconnectBranchIndex = source.indexOf('if (msg.connected === false)')
  const disconnectHandlerIndex = source.indexOf(
    'handleButtonDetectionDisconnect()',
    disconnectBranchIndex,
  )
  const resetIndex = source.indexOf('resetPendingState()', disconnectBranchIndex)
  const disconnectReturnIndex = source.indexOf('return', resetIndex)

  assert.ok(disconnectBranchIndex >= 0, 'disconnect branch must exist')
  assert.ok(
    disconnectHandlerIndex > disconnectBranchIndex,
    'disconnect handler must run inside the disconnect branch',
  )
  assert.ok(
    resetIndex > disconnectHandlerIndex,
    'disconnect handler must run before existing state reset behavior',
  )
  assert.ok(
    disconnectReturnIndex > disconnectHandlerIndex,
    'disconnect handler must run before the disconnect return',
  )
})

test('declares fallback device identity fields in the shared gamepad schema', () => {
  const source = readRepoFile('frontend/src/types/ipc.ts')
  const interfaceStart = source.indexOf('export interface GamepadDataPayload')
  const interfaceEnd = source.indexOf('export interface IMUDataPayload', interfaceStart)
  assert.ok(interfaceStart >= 0 && interfaceEnd > interfaceStart)

  const gamepadPayload = source.slice(interfaceStart, interfaceEnd)
  assert.match(gamepadPayload, /deviceId\?: string;/)
  assert.match(gamepadPayload, /port\?: number;/)
})

test('inherits missing input fields for the same selected device', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.start(sample('selected:device-a'), 0, 1_000)

  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Xbox Controller',
    buttons: CM_BTN.A,
    triggerL: 1,
    triggerR: 1,
  }, 'device-a', 10, 1_010)
  controller.processMessage({
    type: 'gamepad_data',
    buttons: CM_BTN.B,
  }, 'device-a', 20, 1_020)

  const event = controller.historyEntry(0)
  assert.equal(event?.state.buttons, CM_BTN.B)
  assert.equal(event?.triggerLChange, null)
  assert.equal(event?.triggerRChange, null)
})

test('clears partial input state when selected device identity changes', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.start(sample('selected:device-a', { triggerL: 1 }), 0, 1_000)
  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Shared Name',
    triggerL: 1,
  }, 'device-a', 10, 1_010)

  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Shared Name',
  }, 'device-b', 20, 1_020)
  assert.equal(controller.pauseReason.value, 'device_changed')

  controller.start(sample('selected:device-b'), 30, 1_030)
  controller.processMessage({
    type: 'gamepad_data',
    buttons: CM_BTN.A,
  }, 'device-b', 40, 1_040)

  assert.equal(controller.historyEntry(0)?.triggerLChange, null)
})

test('distinguishes same-name devices by Steam handle and port', () => {
  const steamController = createController()
  steamController.setPageActive(true)
  steamController.start(sample('steam:handle-a'), 0, 1_000)
  steamController.processMessage({
    type: 'gamepad_data',
    deviceName: 'Shared Name',
    steamHandle: 'handle-a',
  }, '', 10, 1_010)
  steamController.processMessage({
    type: 'gamepad_data',
    deviceName: 'Shared Name',
    steamHandle: 'handle-b',
  }, '', 20, 1_020)
  assert.equal(steamController.pauseReason.value, 'device_changed')

  const portController = createController()
  portController.setPageActive(true)
  portController.start(sample('port:1'), 0, 1_000)
  portController.processMessage({
    type: 'gamepad_data',
    deviceName: 'Shared Name',
    port: 1,
  }, '', 10, 1_010)
  portController.processMessage({
    type: 'gamepad_data',
    deviceName: 'Shared Name',
    port: 2,
  }, '', 20, 1_020)
  assert.equal(portController.pauseReason.value, 'device_changed')
})

test('applies stable identity fallback and selected-device priority branches', () => {
  const cases = [
    {
      name: 'deviceId fallback changes identity',
      startKey: 'device:device-a',
      selectedDeviceId: '',
      firstIdentity: { deviceId: 'device-a' },
      secondIdentity: { deviceId: 'device-b' },
      expectedStatus: 'paused',
    },
    {
      name: 'selected device overrides Steam handle',
      startKey: 'selected:selected-a',
      selectedDeviceId: 'selected-a',
      firstIdentity: { steamHandle: 'steam-a' },
      secondIdentity: { steamHandle: 'steam-b' },
      expectedStatus: 'recording',
    },
    {
      name: 'selected device overrides deviceId',
      startKey: 'selected:selected-a',
      selectedDeviceId: 'selected-a',
      firstIdentity: { deviceId: 'device-a' },
      secondIdentity: { deviceId: 'device-b' },
      expectedStatus: 'recording',
    },
    {
      name: 'selected device overrides port',
      startKey: 'selected:selected-a',
      selectedDeviceId: 'selected-a',
      firstIdentity: { port: 1 },
      secondIdentity: { port: 2 },
      expectedStatus: 'recording',
    },
  ] as const

  for (const identityCase of cases) {
    const controller = createController()
    controller.setPageActive(true)
    controller.start(sample(identityCase.startKey), 0, 1_000)
    controller.processMessage({
      type: 'gamepad_data',
      deviceName: 'Shared Name',
      ...identityCase.firstIdentity,
    }, identityCase.selectedDeviceId, 10, 1_010)
    controller.processMessage({
      type: 'gamepad_data',
      deviceName: 'Shared Name',
      buttons: CM_BTN.A,
      ...identityCase.secondIdentity,
    }, identityCase.selectedDeviceId, 20, 1_020)

    assert.equal(
      controller.status.value,
      identityCase.expectedStatus,
      identityCase.name,
    )
  }
})

test('does not align a new view session baseline to the previous device cache', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.start(sample('selected:device-a'), 0, 1_000)
  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Controller A',
    buttons: 0,
  }, 'device-a', 10, 1_010)

  controller.setPageActive(false)
  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Controller B',
    buttons: CM_BTN.A,
  }, 'device-b', 20, 1_020)

  controller.setPageActive(true)
  controller.start(sample('selected:device-b'), 30, 1_030)
  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Controller B',
    buttons: CM_BTN.B,
  }, 'device-b', 40, 1_040)

  assert.equal(controller.status.value, 'recording')
  assert.equal(controller.pauseReason.value, null)
  assert.equal(controller.historyLength(), 1)
  assert.equal(controller.historyEntry(0)?.deviceKey, 'selected:device-b')
  assert.equal(controller.historyEntry(0)?.state.buttons, CM_BTN.B)
})

test('ignores disconnects that arrive while the detection page is inactive', () => {
  let monotonicClockReads = 0
  const controller = createController({
    monotonicNow: () => {
      monotonicClockReads += 1
      return 15
    },
  })
  controller.setPageActive(true)
  controller.start(sample('selected:device-a'), 0, 1_000)
  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Controller A',
    buttons: 0,
  }, 'device-a', 10, 1_010)

  controller.setPageActive(false)
  const clockReadsAfterLeave = monotonicClockReads
  const statusAfterLeave = controller.status.value
  const pauseReasonAfterLeave = controller.pauseReason.value
  controller.handleDisconnect()

  assert.equal(monotonicClockReads, clockReadsAfterLeave)
  assert.equal(controller.status.value, statusAfterLeave)
  assert.equal(controller.pauseReason.value, pauseReasonAfterLeave)

  controller.setPageActive(true)
  controller.start(sample('selected:device-b'), 30, 1_030)
  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Controller B',
    buttons: CM_BTN.B,
  }, 'device-b', 40, 1_040)

  assert.equal(controller.status.value, 'recording')
  assert.equal(controller.pauseReason.value, null)
  assert.equal(controller.historyLength(), 1)
  assert.equal(controller.historyEntry(0)?.deviceKey, 'selected:device-b')
  assert.equal(controller.historyEntry(0)?.state.buttons, CM_BTN.B)
})

test('inactive processing returns before clocks or recorder consumption', () => {
  let monotonicClockReads = 0
  let epochClockReads = 0
  const controller = createController({
    monotonicNow: () => {
      monotonicClockReads += 1
      return 10
    },
    epochNow: () => {
      epochClockReads += 1
      return 1_010
    },
  })
  controller.start(sample('selected:device-a'), 0, 1_000)

  controller.processMessage({
    type: 'gamepad_data',
    buttons: CM_BTN.A,
  }, 'device-a')

  assert.equal(monotonicClockReads, 0)
  assert.equal(epochClockReads, 0)
  assert.equal(controller.historyLength(), 0)
  assert.equal(controller.status.value, 'recording')
})

test('increments history version only for events and clear', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.start(sample('selected:device-a'), 0, 1_000)
  assert.equal(controller.historyVersion.value, 0)

  controller.processMessage({
    type: 'gamepad_data',
    buttons: 0,
  }, 'device-a', 10, 1_010)
  assert.equal(controller.historyVersion.value, 0)

  controller.processMessage({
    type: 'gamepad_data',
    buttons: CM_BTN.A,
  }, 'device-a', 20, 1_020)
  assert.equal(controller.historyVersion.value, 1)

  controller.pause('view_left', 30)
  assert.equal(controller.historyVersion.value, 1)
  controller.clear(sample('selected:device-a'), 40, 1_040)
  assert.equal(controller.historyVersion.value, 2)
})

test('records D-pad crosstalk from raw messages before the display queue', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.startDpadCrosstalk(sample('selected:device-a'), 2, true, 0)

  controller.processMessage({
    type: 'gamepad_data',
    buttons: CM_BTN.UP,
  }, 'device-a', 10, 1_010)
  controller.processMessage({
    type: 'gamepad_data',
    reportRate: 250,
  }, 'device-a', 15, 1_015)
  controller.processMessage({
    type: 'gamepad_data',
    buttons: CM_BTN.UP | CM_BTN.RIGHT,
  }, 'device-a', 30, 1_030)

  assert.equal(controller.dpadCrosstalkStatus.value, 'complete')
  assert.deepEqual(controller.dpadCrosstalkEntry(0), {
    id: 1,
    direction: 'up',
    elapsedMs: null,
  })
  assert.deepEqual(controller.dpadCrosstalkEntry(1), {
    id: 2,
    direction: 'up-right',
    elapsedMs: 20,
  })
  assert.equal(controller.dpadCrosstalkSnapshot().total, 2)
})

test('stops an active D-pad crosstalk session on disconnect', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.startDpadCrosstalk(sample('selected:device-a'), 10, true, 0)

  controller.handleDisconnect(10)

  assert.equal(controller.dpadCrosstalkStatus.value, 'idle')
  assert.equal(controller.dpadCrosstalkSnapshot().total, 0)
})

test('passes the diagonal-count option through the raw D-pad recorder', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.startDpadCrosstalk(sample('selected:device-a'), 2, false, 0, true)

  controller.processMessage({ type: 'gamepad_data', buttons: CM_BTN.UP }, 'device-a', 10, 1_010)
  controller.processMessage({ type: 'gamepad_data', buttons: CM_BTN.UP | CM_BTN.RIGHT }, 'device-a', 20, 1_020)
  controller.processMessage({ type: 'gamepad_data', buttons: CM_BTN.RIGHT }, 'device-a', 30, 1_030)

  assert.equal(controller.dpadCrosstalkStatus.value, 'complete')
  assert.equal(controller.dpadCrosstalkEntry(0)?.direction, 'up')
  assert.deepEqual(controller.dpadCrosstalkEntry(1), {
    id: 2,
    direction: 'right',
    elapsedMs: 20,
  })
  assert.equal(controller.dpadCrosstalkSnapshot().counts['up-right'], 0)
})

test('passes non-independent counting through raw messages without counting releases twice', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.startDpadCrosstalk(sample('selected:device-a'), 10, false, 0, false)

  controller.processMessage({ type: 'gamepad_data', buttons: CM_BTN.LEFT }, 'device-a', 10, 1_010)
  controller.processMessage({ type: 'gamepad_data', buttons: CM_BTN.LEFT | CM_BTN.UP }, 'device-a', 20, 1_020)
  controller.processMessage({ type: 'gamepad_data', buttons: CM_BTN.UP }, 'device-a', 30, 1_030)

  assert.equal(controller.dpadCrosstalkSnapshot().total, 2)
  assert.deepEqual(controller.dpadCrosstalkEntry(1), {
    id: 2, direction: 'up', elapsedMs: 10,
  })
})

test('disconnect pauses recording without replacing an existing pause reason', () => {
  const recordingController = createController()
  recordingController.setPageActive(true)
  recordingController.start(sample('selected:device-a'), 0, 1_000)
  recordingController.handleDisconnect(10)
  assert.equal(recordingController.pauseReason.value, 'disconnected')

  const pausedController = createController()
  pausedController.setPageActive(true)
  pausedController.start(sample('selected:device-a'), 0, 1_000)
  pausedController.pause('device_changed', 10)
  pausedController.handleDisconnect(20)
  assert.equal(pausedController.pauseReason.value, 'device_changed')
})

test('re-resolves inferred layouts and preserves the last explicit layout', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.start(sample('selected:device-a', { layout: 'generic' }), 0, 1_000)

  controller.processMessage({
    type: 'gamepad_data',
    deviceName: 'Mystery Pad',
    buttons: CM_BTN.A,
  }, 'device-a', 10, 1_010)
  assert.equal(controller.historyEntry(0)?.layout, 'generic')

  controller.processMessage({
    type: 'gamepad_data',
    profileName: 'Xbox Controller',
    buttons: CM_BTN.B,
  }, 'device-a', 20, 1_020)
  assert.equal(controller.historyEntry(0)?.layout, 'xbox')

  controller.processMessage({
    type: 'gamepad_data',
    layoutType: 'nintendo',
    buttons: 0,
  }, 'device-a', 30, 1_030)
  assert.equal(controller.historyEntry(0)?.layout, 'nintendo')

  controller.processMessage({
    type: 'gamepad_data',
    profileName: 'DualSense',
    buttons: CM_BTN.A,
  }, 'device-a', 40, 1_040)
  assert.equal(controller.historyEntry(0)?.layout, 'nintendo')
})

test('infers Xbox layout for Steam Input when layout is otherwise unknown or generic', () => {
  const controller = createController()
  controller.setPageActive(true)
  controller.start(sample('steam:handle-100', { layout: 'xbox' }), 0, 1_000)

  controller.processMessage({
    type: 'gamepad_data',
    dataSource: 'steaminput',
    steamHandle: 'handle-100',
    buttons: CM_BTN.A,
  }, '', 10, 1_010)
  assert.equal(controller.historyEntry(0)?.layout, 'xbox')

  controller.processMessage({
    type: 'gamepad_data',
    dataSource: 'steaminput',
    steamHandle: 'handle-100',
    steamInputType: 'PlayStation 5',
    buttons: CM_BTN.B,
  }, '', 20, 1_020)
  assert.equal(controller.historyEntry(0)?.layout, 'playstation')
})

test('exposes controller refs as readonly views', () => {
  const controller = createController()

  assert.equal(isReadonly(controller.status), true)
  assert.equal(isReadonly(controller.historyVersion), true)
  assert.equal(isReadonly(controller.pauseReason), true)
})

test('declares the button detection timeline page contract', () => {
  const source = readRepoFile('frontend/src/views/ButtonDetectionView.vue')

  assert.match(source, /data-button-detection-page/)
  assert.match(source, /data-current-input/)
  assert.match(source, /data-button-history/)
  for (const stat of [
    'active-count',
    'frequency',
    'report-rate',
    'total',
    'peak',
    'duration',
  ]) {
    assert.match(source, new RegExp(`data-button-stat=["']${stat}["']`))
  }

  assert.match(source, /import ButtonToken from ['"]\.\.\/components\/ButtonToken\.vue['"]/)
  assert.match(source, /<ButtonToken/)
  assert.match(source, /const ITEM_HEIGHT\s*=/)
  assert.match(source, /const OVERSCAN\s*=/)
  assert.match(source, /getButtonDetectionHistoryLength\(\)/)
  assert.match(source, /getButtonDetectionHistoryEntry\(/)
  assert.match(source, /class=["'][^"']*absolute[^"']*["']/)
  assert.match(source, /top:\s*`\$\{[^}]+\}\s*px`/)

  assert.match(source, /startButtonDetection\(/)
  assert.match(source, /pauseButtonDetection\(/)
  assert.match(source, /clearButtonDetection\(/)
  const reportRateStart = source.indexOf('const reportRateText')
  const reportRateEnd = source.indexOf('const pauseReasonKey', reportRateStart)
  assert.ok(reportRateStart >= 0 && reportRateEnd > reportRateStart)
  const reportRateFormatting = source.slice(reportRateStart, reportRateEnd)
  assert.match(reportRateFormatting, /Math\.round\(props\.state\.reportRate\)/)
  assert.doesNotMatch(reportRateFormatting, /\.toFixed\(/)
  assert.match(source, /onMounted\(\(\)\s*=>\s*\{[\s\S]*setButtonDetectionPageActive\(true\)/)
  assert.match(source, /onUnmounted\(\(\)\s*=>\s*\{[\s\S]*setButtonDetectionPageActive\(false\)/)
  assert.doesNotMatch(source, /window\.open\s*\(/)
  assert.doesNotMatch(source, /<svg\b/i)
})

test('declares the D-pad crosstalk dialog contract', () => {
  const view = readRepoFile('frontend/src/views/ButtonDetectionView.vue')
  const dialog = readRepoFile('frontend/src/components/DpadCrosstalkDialog.vue')

  assert.match(view, /data-dpad-crosstalk-entry/)
  assert.match(view, /<DpadCrosstalkDialog/)
  assert.match(dialog, /role="dialog"/)
  assert.match(dialog, /aria-modal="true"/)
  assert.match(dialog, /type="number"/)
  assert.match(dialog, /<CsSelect/)
  assert.match(dialog, /TARGET_OPTIONS/)
  assert.match(dialog, /:editable="true"/)
  assert.match(dialog, /data-dpad-diagonal-toggle/)
  assert.match(dialog, /data-dpad-independent-toggle/)
  assert.match(dialog, /:disabled="dpadCrosstalkStatus === 'recording'"/)
  assert.match(dialog, /:disabled="includeDiagonals \|\| dpadCrosstalkStatus === 'recording'"/)
  assert.match(dialog, /startDpadCrosstalkDetection\(\s*props\.sample,\s*normalizedTarget\(\),\s*includeDiagonals\.value,\s*undefined,\s*independentCounting\.value,?\s*\)/)
  assert.match(dialog, /data-dpad-history/)
  assert.match(dialog, /data-dpad-statistics/)
  assert.match(dialog, /Array\.from\(\{ length: 4 \}/)
  assert.match(dialog, /@keydown\.esc\.stop="close"/)
  assert.doesNotMatch(dialog, /window\.open\s*\(/)
})

test('declares stable button token markers and static presentation maps', () => {
  const source = readRepoFile('frontend/src/components/ButtonToken.vue')

  assert.match(source, /data-button-token/)
  assert.match(source, /:data-kind=["']token\.kind["']/)
  assert.match(source, /const kindClassMap/)
  assert.match(source, /const toneClassMap/)
  for (const kind of ['face', 'dpad', 'shoulder', 'trigger', 'stick', 'system', 'extra']) {
    assert.match(source, new RegExp(`${kind}:`))
  }
  for (const tone of ['blue', 'green', 'red', 'orange', 'purple', 'neutral']) {
    assert.match(source, new RegExp(`${tone}:`))
  }
  assert.doesNotMatch(source, /window\.open\s*\(/)
})

test('integrates button detection into app navigation and gamepad navigation guards', () => {
  const source = readRepoFile('frontend/src/App.vue')

  assert.match(source, /import ButtonDetectionView from ['"]\.\/views\/ButtonDetectionView\.vue['"]/)
  assert.match(source, /import\s*\{[^}]*isButtonDetectionRecording[^}]*\}\s*from ['"]\.\/composables\/useButtonDetection['"]/s)
  assert.match(source, /ListChecks/)
  assert.match(source, /state\.currentView = ['"]button-detection['"]/)
  assert.match(source, /\$t\(['"]nav\.button_detection['"]\)/)
  assert.match(source, /<ButtonDetectionView(?:\s+key="[^"]+")?\s+v-(?:else-)?if="state\.currentView === 'button-detection'"\s+:state="state"\s*\/>/)
  assert.match(
    source,
    /isDisabled:\s*\(\)\s*=>[\s\S]*state\.currentView === ['"]button-detection['"][\s\S]*isButtonDetectionRecording\(\)/,
  )
})

test('publishes mock controller layouts in gamepad payloads', () => {
  const source = readRepoFile('frontend/src/utils/MockManager.ts')

  assert.match(source, /import type \{ ControllerLayout \} from ['"]\.\/buttonDetection['"]/)
  assert.match(source, /layoutType:\s*ControllerLayout/)
  assert.match(source, /XBOX:\s*\{[\s\S]*?layoutType:\s*['"]xbox['"]/)
  assert.match(source, /DUALSENSE:\s*\{[\s\S]*?layoutType:\s*['"]playstation['"]/)
  assert.match(source, /SWITCH_PRO:\s*\{[\s\S]*?layoutType:\s*['"]nintendo['"]/)
  assert.match(source, /STEAM_INPUT:\s*\{[\s\S]*?layoutType:\s*['"]xbox['"]/)
  assert.match(source, /layoutType:\s*profile\.layoutType/)
})

test('defines complete button detection locales in English, Chinese, and Japanese', () => {
  const localePaths = [
    'frontend/src/i18n/locales/en.json',
    'frontend/src/i18n/locales/zh.json',
    'frontend/src/i18n/locales/ja.json',
  ]
  const requiredKeys = [
    'title',
    'description',
    'disconnected',
    'status_idle',
    'status_recording',
    'status_paused',
    'pause_reason_disconnected',
    'pause_reason_device_changed',
    'pause_reason_view_left',
    'start',
    'continue',
    'pause',
    'clear',
    'current_input',
    'unknown_device',
    'unknown_profile',
    'active_inputs',
    'no_input',
    'timeline',
    'history_limit_hint',
    'pressed',
    'released',
    'empty_history',
    'stat_active_count',
    'stat_frequency',
    'stat_report_rate',
    'stat_total',
    'stat_peak',
    'stat_duration',
    'dpad_crosstalk_entry',
    'dpad_crosstalk_title',
    'dpad_crosstalk_description',
    'dpad_close',
    'dpad_current_state',
    'dpad_neutral',
    'dpad_target_count',
    'dpad_include_diagonals',
    'dpad_independent_counting',
    'dpad_history',
    'dpad_empty_history',
    'dpad_status_idle',
    'dpad_status_recording',
    'dpad_status_complete',
    'dpad_total',
    'dpad_direction_up',
    'dpad_direction_down',
    'dpad_direction_left',
    'dpad_direction_right',
    'dpad_direction_up_left',
    'dpad_direction_up_right',
    'dpad_direction_down_left',
    'dpad_direction_down_right',
  ] as const

  for (const localePath of localePaths) {
    const locale = JSON.parse(readRepoFile(localePath)) as {
      nav?: Record<string, string>
      button_detection?: Record<string, string>
    }
    assert.equal(typeof locale.nav?.button_detection, 'string', `${localePath}: nav.button_detection`)
    for (const key of requiredKeys) {
      assert.equal(
        typeof locale.button_detection?.[key],
        'string',
        `${localePath}: button_detection.${key}`,
      )
    }
  }
})
