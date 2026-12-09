import test from 'node:test'
import assert from 'node:assert/strict'

import { computeCurveChartTooltipAnchor } from '../curveToolChartTooltip.ts'

test('maps a chart point to container-local tooltip anchor coordinates', () => {
  const anchor = computeCurveChartTooltipAnchor(
    { x: 32, y: 18 },
    { width: 400, height: 400 },
  )

  assert.deepEqual(anchor, {
    x: 128,
    y: 72,
  })
})

test('maps tooltip anchor through the centered SVG meet viewport', () => {
  const anchor = computeCurveChartTooltipAnchor(
    { x: 60.8, y: 56.8 },
    { width: 676, height: 426 },
  )

  assert.equal(Number(anchor?.x.toFixed(3)), 384.008)
  assert.equal(Number(anchor?.y.toFixed(3)), 241.968)
})

test('returns null when container dimensions are invalid', () => {
  const anchor = computeCurveChartTooltipAnchor(
    { x: 50, y: 50 },
    { width: 0, height: 320 },
  )

  assert.equal(anchor, null)
})
