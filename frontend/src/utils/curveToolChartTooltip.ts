import { svgViewBoxPointToContainerPoint } from './curveToolHover.ts'

export interface ChartTooltipAnchor {
  x: number
  y: number
}

export function computeCurveChartTooltipAnchor(
  svgPoint: { x: number; y: number },
  container: { width: number; height: number },
): ChartTooltipAnchor | null {
  if (!container.width || !container.height) {
    return null
  }

  return svgViewBoxPointToContainerPoint(svgPoint, container)
}
