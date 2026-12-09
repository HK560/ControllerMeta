import test from 'node:test'
import assert from 'node:assert/strict'

import type { CurveModel, CurvePoint } from '../../types/curveTool.ts'
import {
  buildCompensationPreview,
  generateCompensationCurve,
  roundPolylinePointsToIntegers,
} from '../curveTool.ts'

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
  const basePoints = points.map((point) => ({ ...point }))

  return {
    id,
    name,
    kind: 'polyline',
    color: '#4f8cff',
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: {
      kind: 'manual',
      description: 'Compensation test curve',
    },
    innerDeadzone,
    outerDeadzone,
    deadzoneAdjustMode: 'compress',
    points: basePoints.map((point) => ({ ...point })),
    basePoints,
  }
}

test('compensation preview generates the inverse of the source curve when the target feel is linear', () => {
  const source = createPolyline({
    id: 'source_blue_curve',
    name: 'Blue Current Curve',
    points: [
      { x: 0, y: 0 },
      { x: 50, y: 25 },
      { x: 100, y: 100 },
    ],
  })
  const target = createPolyline({
    id: 'target_green_linear',
    name: 'Green Linear Feel',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
  })

  const preview = buildCompensationPreview(source, target, 3, 100)

  assert.deepEqual(preview.compensationPoints, [
    { x: 0, y: 0 },
    { x: 25, y: 50 },
    { x: 100, y: 100 },
  ])
  assert.deepEqual(preview.validatedPoints[25], { x: 25, y: 25 })
  assert.deepEqual(preview.targetPoints[25], { x: 25, y: 25 })
  assert.ok(preview.stats.maxError <= 0.001)
})

test('compensation preview validates the generated curve before the source game curve', () => {
  const source = createPolyline({
    id: 'source_game_b',
    name: 'Game B Curve',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
    innerDeadzone: 10,
  })
  const target = createPolyline({
    id: 'target_game_a',
    name: 'Game A Feel',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
    innerDeadzone: -20,
    outerDeadzone: -10,
  })

  const preview = buildCompensationPreview(source, target, 4, 20)

  assert.deepEqual(preview.targetPoints[0], { x: 0, y: 20 })
  assert.deepEqual(preview.compensationPoints[0], { x: 0, y: 28 })
  assert.deepEqual(preview.compensationPoints.at(-1), { x: 100, y: 91 })
  assert.deepEqual(preview.validatedPoints[0], { x: 0, y: 20 })
  assert.deepEqual(preview.validatedPoints.at(-1), { x: 100, y: 90 })
  assert.ok(preview.stats.maxError <= 0.001)
})

test('generated compensation curve is a controller-side pre-compensation curve for the source game', () => {
  const source = createPolyline({
    id: 'source_game_b',
    name: 'Game B Curve',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
    innerDeadzone: 10,
  })
  const target = createPolyline({
    id: 'target_game_a',
    name: 'Game A Feel',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
    innerDeadzone: -20,
    outerDeadzone: -10,
  })

  const compensation = generateCompensationCurve(source, target, 4, 'Compensation', '#ff4d9d')

  assert.equal(compensation.innerDeadzone, -28)
  assert.equal(compensation.outerDeadzone, -9)
  assert.deepEqual(compensation.points?.[0], { x: 0, y: 28 })
  assert.deepEqual(compensation.points?.at(-1), { x: 100, y: 91 })
  assert.deepEqual(compensation.basePoints?.[0], { x: 0, y: 0 })
  assert.deepEqual(compensation.basePoints?.at(-1), { x: 100, y: 100 })
})

test('compensation preview reports unreachable output when the source game cannot produce the target feel', () => {
  const source = createPolyline({
    id: 'source_high_floor',
    name: 'High Floor Game',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
    innerDeadzone: -20,
  })
  const target = createPolyline({
    id: 'target_low_output',
    name: 'Low Output Feel',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
    outerDeadzone: -70,
  })

  const preview = buildCompensationPreview(source, target, 4, 20)

  assert.deepEqual(preview.compensationPoints[0], { x: 0, y: 0 })
  assert.deepEqual(preview.validatedPoints[0], { x: 0, y: 20 })
  assert.deepEqual(preview.targetPoints[0], { x: 0, y: 0 })
  assert.ok(preview.stats.maxError >= 19.999)
})

test('roundPolylinePointsToIntegers rounds float coordinates to nearest integers', () => {
  const points: CurvePoint[] = [
    { x: 0, y: 0 },
    { x: 0.25, y: 5.958 },
    { x: 2.1, y: 14.802 },
    { x: 8.25, y: 28.881 },
    { x: 23.25, y: 48.099 },
    { x: 51.75, y: 71.839 },
    { x: 100, y: 100 },
  ]
  const rounded = roundPolylinePointsToIntegers(points)
  assert.deepEqual(rounded, [
    { x: 0, y: 0 },
    { x: 0, y: 6 },
    { x: 2, y: 15 },
    { x: 8, y: 29 },
    { x: 23, y: 48 },
    { x: 52, y: 72 },
    { x: 100, y: 100 },
  ])
})

test('compensation preview supports rounding values to integers and updates error statistics', () => {
  const source = createPolyline({
    id: 'source_curve',
    name: 'Source Curve',
    points: [
      { x: 0, y: 0 },
      { x: 30, y: 10 },
      { x: 70, y: 60 },
      { x: 100, y: 100 },
    ],
  })
  const target = createPolyline({
    id: 'target_curve',
    name: 'Target Curve',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
  })

  const previewExact = buildCompensationPreview(source, target, 5, 100, false)
  const previewRounded = buildCompensationPreview(source, target, 5, 100, true)

  for (const point of previewRounded.compensationPoints) {
    assert.equal(point.x, Math.round(point.x))
    assert.equal(point.y, Math.round(point.y))
  }

  assert.ok(previewRounded.stats.sampleCount === previewExact.stats.sampleCount)
  // Rounded errors are computed from the rounded polyline
  assert.ok(typeof previewRounded.stats.maxError === 'number')
  assert.ok(typeof previewRounded.stats.meanError === 'number')
  assert.ok(typeof previewRounded.stats.p95Error === 'number')
})

test('generated compensation curve with roundValues produces integer points and basePoints', () => {
  const source = createPolyline({
    id: 'source_curve',
    name: 'Source Curve',
    points: [
      { x: 0, y: 0 },
      { x: 30, y: 10 },
      { x: 70, y: 60 },
      { x: 100, y: 100 },
    ],
  })
  const target = createPolyline({
    id: 'target_curve',
    name: 'Target Curve',
    points: [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ],
  })

  const compensation = generateCompensationCurve(source, target, 5, 'Rounded Compensation', '#ff4d9d', true)

  for (const point of compensation.points ?? []) {
    assert.equal(point.x, Math.round(point.x))
    assert.equal(point.y, Math.round(point.y))
  }
  for (const point of compensation.basePoints ?? []) {
    assert.equal(point.x, Math.round(point.x))
    assert.equal(point.y, Math.round(point.y))
  }
})
