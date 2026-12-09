import assert from 'node:assert/strict'
import test from 'node:test'

import { CM_BTN } from '../GamepadButtons.ts'
import {
  getButtonToken,
  getPressedButtonTokens,
  getTriggerToken,
  resolveControllerLayout,
} from '../buttonPresentation.ts'

test('explicit valid layout takes priority, including generic', () => {
  assert.equal(
    resolveControllerLayout('generic', 'DualSense Wireless Controller', 'Nintendo Switch'),
    'generic',
  )
  assert.equal(resolveControllerLayout('xbox', 'PlayStation 5'), 'xbox')
})

test('infers controller layout from profile and device names', () => {
  assert.equal(resolveControllerLayout(undefined, 'DualShock 4'), 'playstation')
  assert.equal(resolveControllerLayout('', undefined, 'PS5 Controller'), 'playstation')
  assert.equal(resolveControllerLayout(undefined, 'PlayStation 3'), 'playstation')
  assert.equal(resolveControllerLayout(undefined, 'Nintendo Switch Pro Controller'), 'nintendo')
  assert.equal(resolveControllerLayout(undefined, undefined, 'Steam Deck Controller'), 'xbox')
  assert.equal(resolveControllerLayout(undefined, undefined, 'Steam Controller'), 'xbox')
  assert.equal(resolveControllerLayout(undefined, undefined, 'Steam Input Controller'), 'xbox')
  assert.equal(resolveControllerLayout(undefined, undefined, 'Xbox One / Series (Steam Input)'), 'xbox')
  assert.equal(resolveControllerLayout(undefined, undefined, 'PlayStation 5 (Steam Input)'), 'playstation')
  assert.equal(resolveControllerLayout(undefined, undefined, 'Switch Pro Controller (Steam Input)'), 'nintendo')
  assert.equal(resolveControllerLayout(undefined, 'Unknown USB Gamepad'), 'generic')
})

test('does not treat a generic Dual USB gamepad as PlayStation', () => {
  assert.equal(resolveControllerLayout(undefined, 'Dual USB Gamepad'), 'generic')
})

test('does not treat an Xbox Pro Controller as Nintendo', () => {
  assert.equal(resolveControllerLayout(undefined, 'Xbox Pro Controller'), 'xbox')
})

test('uses Nintendo physical face-button labels in canonical mask order', () => {
  const tokens = getPressedButtonTokens(
    CM_BTN.A | CM_BTN.B | CM_BTN.X | CM_BTN.Y,
    'nintendo',
  )

  assert.deepEqual(
    tokens.map(({ label, tone }) => ({ label, tone })),
    [
      { label: 'B', tone: 'orange' },
      { label: 'A', tone: 'red' },
      { label: 'Y', tone: 'green' },
      { label: 'X', tone: 'blue' },
    ],
  )
})

test('presents PlayStation face, shoulder, trigger, stick, and system labels', () => {
  assert.deepEqual(
    [CM_BTN.A, CM_BTN.B, CM_BTN.X, CM_BTN.Y].map(mask => {
      const token = getButtonToken(mask, 'playstation')
      return { label: token.label, tone: token.tone }
    }),
    [
      { label: '×', tone: 'blue' },
      { label: '○', tone: 'red' },
      { label: '□', tone: 'purple' },
      { label: '△', tone: 'green' },
    ],
  )
  assert.equal(getButtonToken(CM_BTN.LB, 'playstation').label, 'L1')
  assert.equal(getButtonToken(CM_BTN.RB, 'playstation').label, 'R1')
  assert.equal(getTriggerToken('left', 'playstation').label, 'L2')
  assert.equal(getTriggerToken('right', 'playstation').label, 'R2')
  assert.equal(getButtonToken(CM_BTN.L3, 'playstation').label, 'L3')
  assert.equal(getButtonToken(CM_BTN.R3, 'playstation').label, 'R3')
  assert.deepEqual(
    [CM_BTN.BACK, CM_BTN.START, CM_BTN.GUIDE, CM_BTN.TOUCHPAD, CM_BTN.MUTE]
      .map(mask => getButtonToken(mask, 'playstation').label),
    ['Create', 'Options', 'PS', 'Touchpad', 'Mute'],
  )
})

test('presents representative Xbox labels and face-button colors', () => {
  assert.deepEqual(
    [CM_BTN.A, CM_BTN.B, CM_BTN.X, CM_BTN.Y].map(mask => {
      const token = getButtonToken(mask, 'xbox')
      return { label: token.label, tone: token.tone }
    }),
    [
      { label: 'A', tone: 'green' },
      { label: 'B', tone: 'red' },
      { label: 'X', tone: 'blue' },
      { label: 'Y', tone: 'orange' },
    ],
  )
  assert.equal(getButtonToken(CM_BTN.LB, 'xbox').label, 'LB')
  assert.equal(getButtonToken(CM_BTN.R3, 'xbox').label, 'RS')
  assert.equal(getTriggerToken('left', 'xbox').label, 'LT')
  assert.deepEqual(
    [CM_BTN.BACK, CM_BTN.START, CM_BTN.GUIDE]
      .map(mask => getButtonToken(mask, 'xbox').label),
    ['View', 'Menu', 'Xbox'],
  )
})

test('uses neutral category labels for generic unified buttons', () => {
  const tokens = [
    CM_BTN.A,
    CM_BTN.B,
    CM_BTN.X,
    CM_BTN.Y,
    CM_BTN.LB,
    CM_BTN.RB,
    CM_BTN.L3,
    CM_BTN.R3,
    CM_BTN.BACK,
    CM_BTN.START,
    CM_BTN.GUIDE,
  ]
    .map(mask => getButtonToken(mask, 'generic'))

  assert.deepEqual(tokens.map(token => token.label), [
    'Face 1',
    'Face 2',
    'Face 3',
    'Face 4',
    'Shoulder L',
    'Shoulder R',
    'Stick L',
    'Stick R',
    'Back',
    'Start',
    'Home',
  ])
  assert.ok(tokens.every(token => token.tone === 'neutral'))
  assert.equal(getButtonToken(CM_BTN.UP, 'generic').label, 'Up')
  assert.equal(getTriggerToken('left', 'generic').label, 'LT')
  assert.equal(getTriggerToken('right', 'generic').label, 'RT')
})

test('presents DirectInput buttons through bit 31 by raw index from low to high', () => {
  const buttons = (CM_BTN.UP | CM_BTN.BACK | 0x8000_0000) >>> 0
  const tokens = getPressedButtonTokens(buttons, 'xbox', true)

  assert.deepEqual(
    tokens.map(token => token.label),
    ['Button 1', 'Button 6', 'Button 32'],
  )
  assert.ok(tokens.every(token => token.tone === 'neutral'))
})

test('presents extended buttons with stable labels', () => {
  const masks = [
    CM_BTN.PADDLE_1,
    CM_BTN.PADDLE_2,
    CM_BTN.PADDLE_3,
    CM_BTN.PADDLE_4,
    CM_BTN.EXTRA_1,
    CM_BTN.EXTRA_2,
    CM_BTN.MUTE,
  ]

  assert.deepEqual(
    masks.map(mask => getButtonToken(mask, 'xbox').label),
    ['P1', 'P2', 'P3', 'P4', 'M1', 'M2', 'Mute'],
  )
})

test('sorts pressed tokens by presentation group instead of mask bit order', () => {
  const buttons = CM_BTN.PADDLE_1
    | CM_BTN.TOUCHPAD
    | CM_BTN.BACK
    | CM_BTN.L3
    | CM_BTN.LB
    | CM_BTN.A
    | CM_BTN.UP

  assert.deepEqual(
    getPressedButtonTokens(buttons, 'xbox').map(token => token.label),
    ['Up', 'A', 'LB', 'LS', 'View', 'Touchpad', 'P1'],
  )
})

test('keeps every known token mask and key unique in the complete stable order', () => {
  const masks = [
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.LEFT,
    CM_BTN.RIGHT,
    CM_BTN.A,
    CM_BTN.B,
    CM_BTN.X,
    CM_BTN.Y,
    CM_BTN.LB,
    CM_BTN.RB,
    CM_BTN.L3,
    CM_BTN.R3,
    CM_BTN.BACK,
    CM_BTN.START,
    CM_BTN.GUIDE,
    CM_BTN.TOUCHPAD,
    CM_BTN.MUTE,
    CM_BTN.PADDLE_1,
    CM_BTN.PADDLE_2,
    CM_BTN.PADDLE_3,
    CM_BTN.PADDLE_4,
    CM_BTN.EXTRA_1,
    CM_BTN.EXTRA_2,
  ]
  const buttons = masks.reduce((value, mask) => (value | mask) >>> 0, 0)
  const tokens = getPressedButtonTokens(buttons, 'xbox')

  assert.deepEqual(tokens.map(token => token.mask), masks)
  assert.deepEqual(tokens.map(token => token.key), [
    'dpad-up',
    'dpad-down',
    'dpad-left',
    'dpad-right',
    'face-a',
    'face-b',
    'face-x',
    'face-y',
    'shoulder-left',
    'shoulder-right',
    'stick-left',
    'stick-right',
    'system-back',
    'system-start',
    'system-guide',
    'special-touchpad',
    'special-mute',
    'extra-paddle-1',
    'extra-paddle-2',
    'extra-paddle-3',
    'extra-paddle-4',
    'extra-1',
    'extra-2',
  ])
  assert.equal(new Set(tokens.map(token => token.mask)).size, tokens.length)
  assert.equal(new Set(tokens.map(token => token.key)).size, tokens.length)
})

test('returns a safe neutral fallback for unknown button masks', () => {
  const token = getButtonToken(0x8000_0000, 'playstation')

  assert.equal(token.label, 'Unknown 32')
  assert.equal(token.tone, 'neutral')
})

test('keeps unknown pressed bits as neutral extras after known groups', () => {
  const tokens = getPressedButtonTokens(
    (CM_BTN.UP | 0x8000_0000) >>> 0,
    'playstation',
  )

  assert.deepEqual(tokens.map(token => token.label), ['Up', 'Unknown 32'])
})
