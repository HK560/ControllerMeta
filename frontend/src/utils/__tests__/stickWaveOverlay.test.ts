import test from 'node:test'
import assert from 'node:assert/strict'

import {
  formatStickWaveAxisValue,
  mapStickValueToY,
  resolveStickWaveOverlayOptions,
} from '../stickWaveOverlay.ts'

test('resolves sensible defaults when no query params are provided', () => {
  const options = resolveStickWaveOverlayOptions('http://localhost:24560/#stick-wave-overlay')

  assert.equal(options.stick, 'left')
  assert.equal(options.axes, 'xy')
  assert.equal(options.timeWindowSec, 3)
  assert.equal(options.range, 1)
  assert.equal(options.showHud, true)
  assert.equal(options.showGrid, true)
  assert.equal(options.showFill, true)
  assert.equal(options.showGlow, true)
  assert.equal(options.transparentBg, false)
  assert.equal(options.lineWidth, null)
  assert.equal(options.xColor, null)
  assert.equal(options.yColor, null)
})

test('parses right stick shorthand, range zoom, window, axes, and visibility flags', () => {
  const options = resolveStickWaveOverlayOptions(
    'http://localhost:24560/#stick-wave-overlay?r&window=5&range=0.25&axes=y&hud=0&grid=0&fill=0&glow=0&bg=transparent&lineWidth=3.5&xColor=00ffcc&yColor=%23ff3366',
  )

  assert.equal(options.stick, 'right')
  assert.equal(options.axes, 'y')
  assert.equal(options.timeWindowSec, 5)
  assert.equal(options.range, 0.25)
  assert.equal(options.showHud, false)
  assert.equal(options.showGrid, false)
  assert.equal(options.showFill, false)
  assert.equal(options.showGlow, false)
  assert.equal(options.transparentBg, true)
  assert.equal(options.lineWidth, 3.5)
  assert.equal(options.xColor, '#00ffcc')
  assert.equal(options.yColor, '#ff3366')
})

test('clamps extreme time window, range, and line width parameters safely', () => {
  const options = resolveStickWaveOverlayOptions(
    'http://localhost:24560/#stick-wave-overlay?stick=left&window=999&range=0.001&lineWidth=50',
  )

  assert.equal(options.stick, 'left')
  assert.equal(options.timeWindowSec, 30)
  assert.equal(options.range, 0.05)
  assert.equal(options.lineWidth, 8)
})

test('maps stick axis values into vertical plot coordinates with range zooming', () => {
  // topInset = 10, plotHeight = 200 -> centerY = 110, top = 10, bottom = 210
  assert.equal(mapStickValueToY(0, 1, 10, 200), 110)
  assert.equal(mapStickValueToY(1, 1, 10, 200), 10)
  assert.equal(mapStickValueToY(-1, 1, 10, 200), 210)
  // 当 range = 0.5 时，+0.5 映射到顶边，+1 被钳位到顶边
  assert.equal(mapStickValueToY(0.5, 0.5, 10, 200), 10)
  assert.equal(mapStickValueToY(1, 0.5, 10, 200), 10)
})

test('formats signed stick axis values with fixed five decimal digits', () => {
  assert.equal(formatStickWaveAxisValue(0), ' 0.00000')
  assert.equal(formatStickWaveAxisValue(0.456), '+0.45600')
  assert.equal(formatStickWaveAxisValue(-0.987654), '-0.98765')
})
