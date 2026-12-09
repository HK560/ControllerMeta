import test from 'node:test'
import assert from 'node:assert/strict'

import type { CurveModel } from '../../types/curveTool.ts'
import {
  getCurveEditorPoints,
  getCurvePointCount,
  roundBezierControlPointsToIntegers,
} from '../curveTool.ts'

function createBezier(name = 'Test Bezier'): CurveModel {
  const now = new Date().toISOString()

  return {
    id: 'curve_bezier',
    name,
    kind: 'bezier',
    color: '#34d399',
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: {
      kind: 'manual',
      description: 'Test bezier',
    },
    innerDeadzone: 0,
    outerDeadzone: 0,
    deadzoneAdjustMode: 'compress',
    bezier: {
      p1: { x: 12.4, y: 88.6 },
      p2: { x: 76.2, y: 24.8 },
    },
  }
}

test('bezier curves expose their two control points in the editor list', () => {
  const curve = createBezier()

  assert.equal(getCurvePointCount(curve), 2)
  assert.deepEqual(getCurveEditorPoints(curve), [
    { x: 12.4, y: 88.6 },
    { x: 76.2, y: 24.8 },
  ])

  const points = getCurveEditorPoints(curve)
  points[0]!.x = 1
  assert.equal(curve.bezier?.p1.x, 12.4)
})

test('bezier control point rounding snaps both handles to integer coordinates', () => {
  const rounded = roundBezierControlPointsToIntegers({
    p1: { x: 12.6, y: 88.4 },
    p2: { x: 101.2, y: -0.6 },
  })

  assert.deepEqual(rounded, {
    p1: { x: 13, y: 88 },
    p2: { x: 100, y: 0 },
  })
})
