import test from 'node:test'
import assert from 'node:assert/strict'

import type { BezierControlPoints, CurvePoint } from '../../types/curveTool.ts'
import { projectPolylinePointsOntoBezier, sampleBezierAtX } from '../curveTool.ts'

const testBezier: BezierControlPoints = {
  p1: { x: 18, y: 8 },
  p2: { x: 72, y: 96 },
}

test('projects polyline points onto a bezier while preserving x values', () => {
  const sourcePoints: CurvePoint[] = [
    { x: 0, y: 0 },
    { x: 15, y: 90 },
    { x: 40, y: 12 },
    { x: 67.5, y: 55 },
    { x: 100, y: 100 },
  ]

  const projected = projectPolylinePointsOntoBezier(sourcePoints, testBezier)

  assert.equal(projected.length, sourcePoints.length)

  projected.forEach((point, index) => {
    assert.equal(point.x, sourcePoints[index].x)
    assert.equal(point.y, sampleBezierAtX(testBezier, sourcePoints[index].x))
  })
})

test('reprojection replaces previous y values with the latest bezier sample', () => {
  const sourcePoints: CurvePoint[] = [
    { x: 0, y: 0 },
    { x: 25, y: 25 },
    { x: 50, y: 50 },
    { x: 75, y: 75 },
    { x: 100, y: 100 },
  ]
  const firstProjection = projectPolylinePointsOntoBezier(sourcePoints, testBezier)
  const secondBezier: BezierControlPoints = {
    p1: { x: 28, y: 52 },
    p2: { x: 88, y: 92 },
  }

  const reprojection = projectPolylinePointsOntoBezier(firstProjection, secondBezier)
  const interiorIndices = new Set([1, 2, 3])

  reprojection.forEach((point, index) => {
    assert.equal(point.x, sourcePoints[index].x)
    assert.equal(point.y, sampleBezierAtX(secondBezier, sourcePoints[index].x))
    if (interiorIndices.has(index)) {
      assert.notEqual(point.y, firstProjection[index].y)
    }
  })
})
