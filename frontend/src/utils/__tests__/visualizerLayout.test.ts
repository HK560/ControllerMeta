import test from 'node:test'
import assert from 'node:assert/strict'
import {
  isManualVisualizerLayout,
  normalizeManualVisualizerLayout,
  resolveGamepadOverlayForcedLayout,
  resolveVisualizerLayout,
  VISUALIZER_LAYOUT_OPTIONS,
} from '../visualizerLayout.ts'

test('resolveVisualizerLayout honors manual override and ignores device type', () => {
  assert.equal(resolveVisualizerLayout('xbox-sym', 'ds5', 'DualSense Wireless Controller', 1, 2), 'xbox-sym')
  assert.equal(resolveVisualizerLayout('switch', 'xbox', 'Xbox Wireless Controller'), 'switch')
  assert.equal(resolveVisualizerLayout('ds4', 'nintendo', 'Switch Pro Controller'), 'ds4')
  assert.equal(resolveVisualizerLayout('xbox', 'dse', 'DualSense Edge', 2, 2), 'xbox')
})

test('resolveVisualizerLayout falls back to device auto-detection when manualLayout is auto', () => {
  assert.equal(resolveVisualizerLayout('auto', 'xbox', 'Xbox Wireless Controller'), 'xbox')
  assert.equal(resolveVisualizerLayout('auto', 'nintendo', 'Switch Pro Controller'), 'switch')
  assert.equal(resolveVisualizerLayout('auto', 'playstation', 'DualSense Wireless Controller'), 'ds5')
  assert.equal(resolveVisualizerLayout('auto', 'playstation', 'DualShock 4'), 'ds4')
  assert.equal(resolveVisualizerLayout('auto', 'xbox', 'DualSense Edge', 1, 1), 'dse')
})

test('VISUALIZER_LAYOUT_OPTIONS includes auto and xbox-sym', () => {
  assert.ok(VISUALIZER_LAYOUT_OPTIONS.includes('auto'))
  assert.ok(VISUALIZER_LAYOUT_OPTIONS.includes('xbox-sym'))
  assert.equal(isManualVisualizerLayout('xbox-sym'), true)
  assert.equal(isManualVisualizerLayout('invalid-layout'), false)
})

test('resolveGamepadOverlayForcedLayout parses hash and search layout query parameters', () => {
  assert.equal(
    resolveGamepadOverlayForcedLayout('http://localhost:24560/#gamepad-overlay?layout=xbox-sym'),
    'xbox-sym',
  )
  assert.equal(
    resolveGamepadOverlayForcedLayout('http://localhost:24560/?layout=ds5#gamepad-overlay'),
    'ds5',
  )
  assert.equal(
    resolveGamepadOverlayForcedLayout('http://localhost:24560/#gamepad-overlay?layout=nintendo'),
    'switch',
  )
  assert.equal(
    resolveGamepadOverlayForcedLayout('http://localhost:24560/#gamepad-overlay?layout=auto'),
    'auto',
  )
  assert.equal(
    resolveGamepadOverlayForcedLayout('http://localhost:24560/#gamepad-overlay'),
    null,
  )
  assert.equal(
    resolveGamepadOverlayForcedLayout('http://localhost:24560/#gamepad-overlay?layout=unknown'),
    null,
  )
  assert.equal(normalizeManualVisualizerLayout(' XBOX_SYM '), 'xbox-sym')
})
