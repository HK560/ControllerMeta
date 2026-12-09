import test from 'node:test'
import assert from 'node:assert/strict'

import type { CurveModel, CurvePoint } from '../../types/curveTool.ts'
import { applyDeadzoneToPolyline, buildCurveCompositionPreview, generateComposedCurve, samplePolylineAtX } from '../curveTool.ts'

function createPolyline({
  id,
  name,
  points,
  innerDeadzone = 0,
  outerDeadzone = 0,
}: {
  id: string
  name: string
  points: CurvePoint[]
  innerDeadzone?: number
  outerDeadzone?: number
}): CurveModel {
  const now = new Date().toISOString()
  return {
    id,
    name,
    kind: 'polyline',
    color: '#4f8cff',
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: { kind: 'manual' },
    innerDeadzone,
    outerDeadzone,
    deadzoneAdjustMode: 'compress',
    points: points.map((point) => ({ ...point })),
    basePoints: points.map((point) => ({ ...point })),
  }
}

test('composes curves in first-then-second order', () => {
  const first = createPolyline({
    id: 'first',
    name: 'First',
    points: [{ x: 0, y: 0 }, { x: 50, y: 25 }, { x: 100, y: 100 }],
  })
  const second = createPolyline({
    id: 'second',
    name: 'Second',
    points: [{ x: 0, y: 0 }, { x: 25, y: 75 }, { x: 100, y: 100 }],
  })

  const preview = buildCurveCompositionPreview(first, second, 101, 100)

  assert.equal(samplePolylineAtX(preview.resultPoints, 50), 75)
  assert.notEqual(samplePolylineAtX(preview.resultPoints, 50), 25)
})

test('composition samples effective source curves including deadzones', () => {
  const first = createPolyline({
    id: 'first',
    name: 'First',
    points: [{ x: 0, y: 0 }, { x: 100, y: 100 }],
    innerDeadzone: 20,
  })
  const second = createPolyline({
    id: 'second',
    name: 'Second',
    points: [{ x: 0, y: 0 }, { x: 100, y: 100 }],
    outerDeadzone: -20,
  })

  const preview = buildCurveCompositionPreview(first, second, 101, 100)

  assert.equal(preview.resultPoints[0]?.y, 0)
  assert.equal(samplePolylineAtX(preview.resultPoints, 50), 30)
  assert.equal(preview.resultPoints.at(-1)?.y, 80)
})

test('generated composition preserves provenance and effective result points', () => {
  const first = createPolyline({
    id: 'first',
    name: 'First',
    points: [{ x: 0, y: 0 }, { x: 100, y: 100 }],
    innerDeadzone: -10,
  })
  const second = createPolyline({
    id: 'second',
    name: 'Second',
    points: [{ x: 0, y: 0 }, { x: 100, y: 100 }],
    outerDeadzone: -10,
  })

  const curve = generateComposedCurve(first, second, 8, 'Combined', '#22c55e')
  const preview = buildCurveCompositionPreview(first, second, 8)

  assert.equal(curve.kind, 'polyline')
  assert.equal(curve.sourceMeta.kind, 'composition')
  assert.deepEqual(curve.sourceMeta.sourceCurveIds, ['first', 'second'])
  assert.deepEqual(curve.points, preview.resultPoints)
  assert.deepEqual(
    applyDeadzoneToPolyline(curve.basePoints ?? [], curve.innerDeadzone, curve.outerDeadzone, curve.deadzoneAdjustMode),
    preview.resultPoints,
  )
  assert.equal(curve.points?.[0]?.y, 9)
  assert.equal(curve.points?.at(-1)?.y, 90)
})
