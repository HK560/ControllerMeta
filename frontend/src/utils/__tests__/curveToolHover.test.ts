import test from 'node:test'
import assert from 'node:assert/strict'

import type { CurvePoint } from '../../types/curveTool.ts'
import { clientPointToCurveChartPoint, findHoveredPolylinePoint } from '../curveToolHover.ts'

const points: CurvePoint[] = [
  { x: 0, y: 0 },
  { x: 24, y: 18 },
  { x: 52, y: 61 },
  { x: 100, y: 100 },
]

test('returns the nearest polyline point when hover is within threshold', () => {
  const hovered = findHoveredPolylinePoint(points, { x: 23.3, y: 18.8 }, 2)

  assert.deepEqual(hovered, {
    index: 1,
    point: points[1],
  })
})

test('returns null when hover is outside the hit radius', () => {
  const hovered = findHoveredPolylinePoint(points, { x: 40, y: 40 }, 2)

  assert.equal(hovered, null)
})

test('prefers the closest point when multiple points are within threshold', () => {
  const hovered = findHoveredPolylinePoint(
    [
      { x: 10, y: 10 },
      { x: 12, y: 12 },
    ],
    { x: 11.6, y: 11.6 },
    3,
  )

  assert.deepEqual(hovered, {
    index: 1,
    point: { x: 12, y: 12 },
  })
})

test('maps pointer coordinates through the centered SVG meet viewport', () => {
  const rect = {
    left: 0,
    top: 0,
    width: 676,
    height: 426,
  }
  const scale = rect.height / 100
  const horizontalInset = (rect.width - rect.height) / 2
  const svgX = 8 + 0.6 * 88
  const svgY = 92 - 0.4 * 88

  const point = clientPointToCurveChartPoint(
    {
      clientX: horizontalInset + svgX * scale,
      clientY: svgY * scale,
    },
    rect,
    {
      padding: {
        top: 4,
        right: 4,
        bottom: 8,
        left: 8,
      },
    },
  )

  assert.deepEqual(point, { x: 60, y: 40 })
})
