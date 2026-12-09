import test from 'node:test'
import assert from 'node:assert/strict'
import { CM_BTN } from '../GamepadButtons.ts'
import { CONTRA_CODE_SEQUENCE, createContraCodeDetector } from '../frontendAchievements.ts'

test('detects the Contra code from new button presses only once', () => {
  const detector = createContraCodeDetector()
  const sequence = [
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.LEFT,
    CM_BTN.RIGHT,
    CM_BTN.LEFT,
    CM_BTN.RIGHT,
    CM_BTN.B,
    CM_BTN.A,
    CM_BTN.B,
    CM_BTN.A,
  ]

  const matches = sequence.flatMap((button) => [
    detector.processButtons(button),
    detector.processButtons(button),
  ])

  assert.equal(matches.filter(Boolean).length, 1)
  assert.equal(matches[matches.length - 2], true)
  assert.equal(detector.processButtons(0), false)
  assert.equal(detector.processButtons(CM_BTN.A), false)
})

test('keeps overlapping prefix progress after a wrong button', () => {
  const detector = createContraCodeDetector()
  const inputs = [
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.UP,
    CM_BTN.LEFT,
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.LEFT,
    CM_BTN.RIGHT,
    CM_BTN.LEFT,
    CM_BTN.RIGHT,
    CM_BTN.B,
    CM_BTN.A,
    CM_BTN.B,
    CM_BTN.A,
  ]

  const matches = inputs.map((button) => detector.processButtons(button))

  assert.equal(matches.filter(Boolean).length, 1)
  assert.equal(matches[matches.length - 1], true)
})

test('ignores unrelated buttons and simultaneous tracked buttons', () => {
  const detector = createContraCodeDetector()

  assert.equal(detector.processButtons(CM_BTN.START), false)
  assert.equal(detector.processButtons(0), false)
  assert.equal(detector.processButtons(CM_BTN.UP | CM_BTN.DOWN), false)
  assert.equal(detector.processButtons(CM_BTN.UP), false)
  assert.equal(detector.processButtons(CM_BTN.DOWN), false)
})

test('requires the sequence to be consecutive among all new button presses', () => {
  const detector = createContraCodeDetector()
  const inputs = [
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.START,
    CM_BTN.UP,
    CM_BTN.DOWN,
    CM_BTN.LEFT,
    CM_BTN.RIGHT,
    CM_BTN.LEFT,
    CM_BTN.RIGHT,
    CM_BTN.B,
    CM_BTN.A,
    CM_BTN.B,
    CM_BTN.A,
  ]

  const matches = inputs.map((button) => detector.processButtons(button))

  assert.equal(matches.filter(Boolean).length, 0)
})

test('keeps sequence progress across release frames and stick movement payloads', () => {
  const detector = createContraCodeDetector()
  const matches = CONTRA_CODE_SEQUENCE.flatMap((button) => [
    detector.processButtons(button),
    detector.processButtons(0),
    detector.processButtons(0),
  ])

  assert.equal(matches.filter(Boolean).length, 1)
  assert.equal(matches[matches.length - 3], true)
})
