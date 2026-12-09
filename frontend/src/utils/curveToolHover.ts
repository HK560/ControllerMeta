import type { CurvePoint } from '../types/curveTool'

export interface HoveredPolylinePoint {
  index: number
  point: CurvePoint
}

export interface ClientPoint {
  clientX: number
  clientY: number
}

export interface SvgViewportRect {
  left: number
  top: number
  width: number
  height: number
}

export interface SvgViewBox {
  minX: number
  minY: number
  width: number
  height: number
}

export interface CurveChartLayout {
  padding: {
    top: number
    right: number
    bottom: number
    left: number
  }
}

const defaultSvgViewBox: SvgViewBox = Object.freeze({
  minX: 0,
  minY: 0,
  width: 100,
  height: 100,
})

interface CenteredSvgViewport {
  scale: number
  left: number
  top: number
}

function resolveCenteredSvgViewport(
  containerWidth: number,
  containerHeight: number,
  viewBox: SvgViewBox,
): CenteredSvgViewport | null {
  if (
    containerWidth <= 0
    || containerHeight <= 0
    || viewBox.width <= 0
    || viewBox.height <= 0
  ) {
    return null
  }

  const scale = Math.min(containerWidth / viewBox.width, containerHeight / viewBox.height)
  if (!Number.isFinite(scale) || scale <= 0) {
    return null
  }

  return {
    scale,
    left: (containerWidth - viewBox.width * scale) / 2,
    top: (containerHeight - viewBox.height * scale) / 2,
  }
}

function clampPercent(value: number) {
  return Math.min(100, Math.max(0, value))
}

function stabilizePercent(value: number) {
  const stable = Number(value.toFixed(6))
  return Object.is(stable, -0) ? 0 : stable
}

export function clientPointToSvgViewBoxPoint(
  point: ClientPoint,
  rect: SvgViewportRect,
  viewBox: SvgViewBox = defaultSvgViewBox,
): CurvePoint | null {
  const viewport = resolveCenteredSvgViewport(rect.width, rect.height, viewBox)
  if (!viewport) return null

  const viewportLeft = rect.left + viewport.left
  const viewportTop = rect.top + viewport.top

  return {
    x: viewBox.minX + (point.clientX - viewportLeft) / viewport.scale,
    y: viewBox.minY + (point.clientY - viewportTop) / viewport.scale,
  }
}

export function svgViewBoxPointToContainerPoint(
  point: CurvePoint,
  container: { width: number; height: number },
  viewBox: SvgViewBox = defaultSvgViewBox,
): CurvePoint | null {
  const viewport = resolveCenteredSvgViewport(container.width, container.height, viewBox)
  if (!viewport) return null

  return {
    x: viewport.left + (point.x - viewBox.minX) * viewport.scale,
    y: viewport.top + (point.y - viewBox.minY) * viewport.scale,
  }
}

export function clientPointToCurveChartPoint(
  point: ClientPoint,
  rect: SvgViewportRect,
  layout: CurveChartLayout,
  viewBox: SvgViewBox = defaultSvgViewBox,
): CurvePoint | null {
  const svgPoint = clientPointToSvgViewBoxPoint(point, rect, viewBox)
  if (!svgPoint) return null

  const plotSize = viewBox.width - layout.padding.left - layout.padding.right
  const chartBottom = viewBox.minY + viewBox.height - layout.padding.bottom
  if (plotSize <= 0) return null

  return {
    x: stabilizePercent(clampPercent(((svgPoint.x - layout.padding.left) / plotSize) * 100)),
    y: stabilizePercent(clampPercent(((chartBottom - svgPoint.y) / plotSize) * 100)),
  }
}

export function findHoveredPolylinePoint(
  points: CurvePoint[],
  hoverPoint: CurvePoint | null,
  hitRadius = 2.25,
): HoveredPolylinePoint | null {
  if (!hoverPoint || !points.length || hitRadius <= 0) {
    return null
  }

  let nearest: HoveredPolylinePoint | null = null
  let nearestDistance = Number.POSITIVE_INFINITY

  for (let index = 0; index < points.length; index += 1) {
    const point = points[index]
    const distance = Math.hypot(point.x - hoverPoint.x, point.y - hoverPoint.y)
    if (distance > hitRadius || distance >= nearestDistance) {
      continue
    }

    nearest = {
      index,
      point,
    }
    nearestDistance = distance
  }

  return nearest
}
