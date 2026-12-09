import test from 'node:test'
import assert from 'node:assert/strict'

import type { CurveModel, CurvePoint } from '../../types/curveTool.ts'
import { convertPolylineToBezier, sampleBezierAtX } from '../curveTool.ts'

function createPolyline(points: CurvePoint[]): CurveModel {
  const now = new Date().toISOString()
  return {
    id: 'test_polyline',
    name: 'Test Polyline',
    kind: 'polyline',
    color: '#4f8cff',
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: {
      kind: 'manual',
      description: 'Test polyline',
    },
    innerDeadzone: 0,
    outerDeadzone: 0,
    deadzoneAdjustMode: 'compress',
    points,
    basePoints: points,
  }
}

test('fits a linear polyline with near-zero error', () => {
  const curve = createPolyline([
    { x: 0, y: 0 },
    { x: 25, y: 25 },
    { x: 50, y: 50 },
    { x: 75, y: 75 },
    { x: 100, y: 100 },
  ])

  const result = convertPolylineToBezier(curve)
  const sampled = sampleBezierAtX(result.bezier, 50)

  assert.equal(result.fitQuality, 'good')
  assert.ok(result.stats.maxError <= 0.5)
  assert.ok(Math.abs(sampled - 50) <= 0.5)
})

test('warns when fitting a sharp-corner polyline', () => {
  const curve = createPolyline([
    { x: 0, y: 0 },
    { x: 20, y: 0 },
    { x: 21, y: 60 },
    { x: 22, y: 100 },
    { x: 100, y: 100 },
  ])

  const result = convertPolylineToBezier(curve)

  assert.equal(result.fitQuality, 'warning')
  assert.ok(result.stats.maxError > 4)
})
