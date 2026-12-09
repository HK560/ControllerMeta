import test from 'node:test'
import assert from 'node:assert/strict'

import { getDesktopOverlayTemplates, buildDesktopOverlayRoute, getDesktopOverlayAspectRatio } from '../overlayTemplates.ts'

test('desktop overlay templates expose all current overlay views', () => {
  const templates = getDesktopOverlayTemplates()
  assert.deepEqual(
    templates.map(template => template.id),
    ['gamepad', 'sticks', 'stick-wave', 'stick-step', 'motion', 'stats', 'gyro', 'buttons'],
  )
})

test('desktop overlay route builder preserves template hash routes', () => {
  assert.equal(buildDesktopOverlayRoute('gamepad'), '#gamepad-overlay')
  assert.equal(buildDesktopOverlayRoute('sticks'), '#overlay')
  assert.equal(buildDesktopOverlayRoute('stick-wave'), '#stick-wave-overlay')
  assert.equal(buildDesktopOverlayRoute('stick-step'), '#stick-step-overlay')
  assert.equal(buildDesktopOverlayRoute('motion'), '#motion-overlay')
  assert.equal(buildDesktopOverlayRoute('stats'), '#stats-overlay')
  assert.equal(buildDesktopOverlayRoute('gyro'), '#gyro-overlay')
  assert.equal(buildDesktopOverlayRoute('buttons'), '#button-overlay')
})

test('desktop overlay templates expose stable default aspect ratios', () => {
  assert.equal(getDesktopOverlayAspectRatio('gamepad'), 960 / 540)
  assert.equal(getDesktopOverlayAspectRatio('sticks'), 720 / 420)
  assert.equal(getDesktopOverlayAspectRatio('stick-wave'), 640 / 240)
  assert.equal(getDesktopOverlayAspectRatio('stick-step'), 320 / 184)
  assert.equal(getDesktopOverlayAspectRatio('motion'), 1)
  assert.equal(getDesktopOverlayAspectRatio('stats'), 560 / 320)
  assert.equal(getDesktopOverlayAspectRatio('gyro'), 360 / 480)
  assert.equal(getDesktopOverlayAspectRatio('buttons'), 640 / 180)
})
