import test from 'node:test'
import assert from 'node:assert/strict'
import { CM_BTN } from '../GamepadButtons.ts'
import {
  createButtonSequenceTrigger,
  createFrontendAchievementBridge,
  createFrontendAchievementDefinitions,
  CONTRA_CODE_SEQUENCE,
  CONTRA_CODE_SEQUENCE_NINTENDO_PHYSICAL,
} from '../frontendAchievements.ts'

test('sends a generic unlock request when a registered sequence achievement matches', () => {
  const posted: unknown[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: [
      {
        id: 'contra_code',
        trigger: createButtonSequenceTrigger(CONTRA_CODE_SEQUENCE),
      },
    ],
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  for (const button of CONTRA_CODE_SEQUENCE) {
    bridge.processGamepadData({ connected: true, buttons: button })
    bridge.processGamepadData({ connected: true, buttons: button })
  }

  assert.deepEqual(posted, [
    {
      type: 'unlock_frontend_achievement',
      achievement: 'contra_code',
    },
  ])
})

test('keeps bridge-level unlock dedupe separate from trigger matching', () => {
  const posted: unknown[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: [
      {
        id: 'always_true',
        trigger: { processGamepadData: () => true },
      },
    ],
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  bridge.processGamepadData({ connected: true, buttons: CM_BTN.A })
  bridge.processGamepadData({ connected: true, buttons: CM_BTN.B })

  assert.equal(posted.length, 1)
  assert.deepEqual(posted[0], {
    type: 'unlock_frontend_achievement',
    achievement: 'always_true',
  })
})

test('can disable frontend achievement unlocks for mock mode or missing WebView2', () => {
  const posted: unknown[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: [
      {
        id: 'always_true',
        trigger: { processGamepadData: () => true },
      },
    ],
    isDisabled: () => true,
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  bridge.processGamepadData({ connected: true, buttons: CM_BTN.A })

  assert.deepEqual(posted, [])
})

test('logs when the frontend sends an achievement unlock request', () => {
  const logs: string[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: [
      {
        id: 'always_true',
        trigger: { processGamepadData: () => true },
      },
    ],
    log: (message) => logs.push(message),
    postMessage: () => {},
  })

  bridge.processGamepadData({ connected: true, buttons: CM_BTN.A })

  assert.deepEqual(logs, [
    '[Steam] Frontend achievement unlock requested: always_true',
  ])
})

test('accepts the Nintendo physical B/A face-button order for Contra code', () => {
  const posted: unknown[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: [
      {
        id: 'contra_code',
        trigger: createButtonSequenceTrigger([
          CONTRA_CODE_SEQUENCE,
          CONTRA_CODE_SEQUENCE_NINTENDO_PHYSICAL,
        ]),
      },
    ],
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  for (const button of CONTRA_CODE_SEQUENCE_NINTENDO_PHYSICAL) {
    bridge.processGamepadData({ connected: true, buttons: button })
    bridge.processGamepadData({ connected: true, buttons: 0 })
  }

  assert.deepEqual(posted, [
    {
      type: 'unlock_frontend_achievement',
      achievement: 'contra_code',
    },
  ])
})

test('can opt into left-stick cardinal directions for reusable sequence triggers', () => {
  const posted: unknown[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: [
      {
        id: 'contra_code',
        trigger: createButtonSequenceTrigger(CONTRA_CODE_SEQUENCE, {
          includeLeftStickDirections: true,
        }),
      },
    ],
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  const stickDirections = [
    { x: 0, y: 1 },
    { x: 0, y: -1 },
    { x: 0, y: 1 },
    { x: 0, y: -1 },
    { x: -1, y: 0 },
    { x: 1, y: 0 },
    { x: -1, y: 0 },
    { x: 1, y: 0 },
  ]

  for (const point of stickDirections) {
    bridge.processGamepadData({ connected: true, buttons: 0, leftStick: [point] })
    bridge.processGamepadData({ connected: true, buttons: 0, leftStick: [{ x: 0, y: 0 }] })
  }
  for (const button of [CM_BTN.B, CM_BTN.A, CM_BTN.B, CM_BTN.A]) {
    bridge.processGamepadData({ connected: true, buttons: button })
    bridge.processGamepadData({ connected: true, buttons: 0 })
  }

  assert.deepEqual(posted, [
    {
      type: 'unlock_frontend_achievement',
      achievement: 'contra_code',
    },
  ])
})

test('Contra code ignores stick-only frames without resetting button sequence progress', () => {
  const posted: unknown[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: createFrontendAchievementDefinitions(),
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  for (const button of CONTRA_CODE_SEQUENCE) {
    bridge.processGamepadData({ connected: true, buttons: button })
    bridge.processGamepadData({ connected: true, buttons: 0, leftStick: [{ x: 0, y: -1 }] })
    bridge.processGamepadData({ connected: true, leftStick: [{ x: 0, y: 1 }] })
    bridge.processGamepadData({ connected: true, buttons: 0 })
  }

  assert.deepEqual(posted, [
    {
      type: 'unlock_frontend_achievement',
      achievement: 'contra_code',
    },
  ])
})

test('Contra code accepts duplicate D-pad frames like raw WebView input logs', () => {
  const posted: unknown[] = []
  const logs: string[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: createFrontendAchievementDefinitions({
      log: (message) => logs.push(message),
    }),
    log: (message) => logs.push(message),
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  for (const button of CONTRA_CODE_SEQUENCE) {
    bridge.processGamepadData({ connected: true, buttons: button })
    bridge.processGamepadData({ connected: true, buttons: button })
    bridge.processGamepadData({ connected: true, buttons: 0 })
    bridge.processGamepadData({ connected: true, buttons: 0 })
  }

  assert.deepEqual(posted, [
    {
      type: 'unlock_frontend_achievement',
      achievement: 'contra_code',
    },
  ])
  assert.ok(logs.some((message) => message === '[Steam] Achievement input contra_code: UP (1/12)'))
  assert.ok(logs.some((message) => message === '[Steam] Frontend achievement unlock requested: contra_code'))
})

test('Contra code treats omitted connected field as an active gamepad frame', () => {
  const posted: unknown[] = []
  const logs: string[] = []
  const bridge = createFrontendAchievementBridge({
    achievements: createFrontendAchievementDefinitions({
      log: (message) => logs.push(message),
    }),
    log: (message) => logs.push(message),
    postMessage: (message) => posted.push(JSON.parse(message)),
  })

  for (const button of CONTRA_CODE_SEQUENCE) {
    bridge.processGamepadData({ buttons: button })
    bridge.processGamepadData({ buttons: 0 })
  }

  assert.deepEqual(posted, [
    {
      type: 'unlock_frontend_achievement',
      achievement: 'contra_code',
    },
  ])
  assert.ok(logs.some((message) => message === '[Steam] Achievement input contra_code: UP (1/12)'))
})
