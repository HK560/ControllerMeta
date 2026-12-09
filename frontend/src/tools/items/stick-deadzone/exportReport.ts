import type {
  DeadzoneDeviceMeta,
  DeadzoneReportJson,
  DeadzoneSample,
  DeadzoneSettings,
  DeadzoneSummary,
  DirectionSpec,
  StickSide,
} from './types.ts'
import { computeAutoViewRadius, roundMetric } from './math.ts'

export interface BuildReportParams {
  device: DeadzoneDeviceMeta
  settings: DeadzoneSettings
  summary: DeadzoneSummary
  samples: readonly DeadzoneSample[]
  generatedAt?: string
}

/**
 * 构建带版本号的结构化 JSON 诊断报告（schemaVersion: 1）
 */
export function buildDeadzoneReportJson(params: BuildReportParams): DeadzoneReportJson {
  const { device, settings, summary, samples } = params
  return {
    schemaVersion: 1,
    tool: 'stick-deadzone',
    generatedAt: params.generatedAt ?? new Date().toISOString(),
    device: {
      id: device.id,
      name: device.name,
      dataSource: device.dataSource,
    },
    settings: { ...settings },
    summary: {
      sampleCount: summary.sampleCount,
      rMax: roundMetric(summary.rMax, 5),
      rRecommended: roundMetric(summary.rRecommended, 5),
      rAvg: roundMetric(summary.rAvg, 5),
      rP95: roundMetric(summary.rP95, 5),
      centroid: {
        x: roundMetric(summary.centroid.x, 5),
        y: roundMetric(summary.centroid.y, 5),
        offset: roundMetric(summary.centroid.offset, 5),
        angleDeg: roundMetric(summary.centroid.angleDeg, 2),
        spreadRadius: roundMetric(summary.centroid.spreadRadius, 5),
      },
      axial: {
        x: roundMetric(summary.axialX, 5),
        y: roundMetric(summary.axialY, 5),
      },
      hullArea: roundMetric(summary.hullArea, 6),
    },
    convexHull: summary.convexHull.map((p) => ({
      x: roundMetric(p.x, 5),
      y: roundMetric(p.y, 5),
    })),
    directions: summary.directions.map((d) => ({
      index: d.directionIndex,
      angleDeg: d.angleDeg,
      count: d.completedCount,
      targetCount: d.targetCount,
      rMax: roundMetric(d.rMax, 5),
      rAvg: roundMetric(d.rAvg, 5),
      meanX: roundMetric(d.meanX, 5),
      meanY: roundMetric(d.meanY, 5),
    })),
    samples: samples.map((s) => ({
      id: s.id,
      directionIndex: s.directionIndex,
      roundIndex: s.roundIndex,
      targetAngleDeg: s.targetAngleDeg,
      x: roundMetric(s.x, 5),
      y: roundMetric(s.y, 5),
      r: roundMetric(s.r, 5),
      timestampMs: Math.round(s.timestampMs),
      peakOuterRadius: roundMetric(s.peakOuterRadius, 4),
    })),
  }
}

export function formatExportFilename(stick: StickSide, date: Date = new Date()): string {
  const pad2 = (n: number) => String(n).padStart(2, '0')
  const stamp = [
    date.getFullYear(),
    pad2(date.getMonth() + 1),
    pad2(date.getDate()),
    '-',
    pad2(date.getHours()),
    pad2(date.getMinutes()),
    pad2(date.getSeconds()),
  ].join('')
  return `stick-deadzone-${stick}-${stamp}.png`
}

export async function copyDeadzoneReportJson(report: DeadzoneReportJson): Promise<boolean> {
  const text = JSON.stringify(report, null, 2)
  try {
    if (typeof navigator !== 'undefined' && navigator.clipboard?.writeText) {
      await navigator.clipboard.writeText(text)
      return true
    }
  } catch {
    // 回退至 textarea 拷贝
  }

  try {
    const textarea = document.createElement('textarea')
    textarea.value = text
    textarea.style.position = 'fixed'
    textarea.style.opacity = '0'
    document.body.appendChild(textarea)
    textarea.select()
    const ok = document.execCommand('copy')
    document.body.removeChild(textarea)
    return ok
  } catch {
    return false
  }
}

export interface PngReportLabels {
  title: string
  stickLabel: string
  rMaxLabel: string
  rRecLabel: string
  rAvgLabel: string
  rP95Label: string
  centroidLabel: string
  spreadLabel: string
  axialLabel: string
  hullLegend: string
  axialLegend: string
  centroidLegend: string
}

export interface RenderPngParams {
  device: DeadzoneDeviceMeta
  settings: DeadzoneSettings
  summary: DeadzoneSummary
  samples: readonly DeadzoneSample[]
  directions: readonly DirectionSpec[]
  labels: PngReportLabels
}

function drawRoundedRect(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  w: number,
  h: number,
  r: number,
) {
  ctx.beginPath()
  ctx.roundRect(x, y, w, h, r)
}

/**
 * 离屏高分辨率合成死区测试报告 PNG 画布（1200 × 760）
 */
export function renderDeadzoneReportPng(params: RenderPngParams): HTMLCanvasElement {
  const { device, settings, summary, samples, directions, labels } = params
  const width = 1200
  const height = 760
  const canvas = document.createElement('canvas')
  canvas.width = width
  canvas.height = height
  const ctx = canvas.getContext('2d')
  if (!ctx) return canvas

  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  const bg = isLight ? '#f8fafc' : '#0f1117'
  const surface = isLight ? '#ffffff' : '#1a1d27'
  const border = isLight ? '#e2e8f0' : '#2a2e3e'
  const textPrimary = isLight ? '#1e293b' : '#e4e6ef'
  const textMuted = isLight ? '#64748b' : '#8b8fa3'
  const grid = isLight ? 'rgba(30,41,59,0.10)' : 'rgba(226,232,240,0.09)'
  const gridStrong = isLight ? 'rgba(30,41,59,0.25)' : 'rgba(226,232,240,0.22)'
  const blue = isLight ? '#3b82f6' : '#4f8cff'
  const green = isLight ? '#10b981' : '#34d399'
  const orange = isLight ? '#f59e0b' : '#fb923c'
  const purple = isLight ? '#8b5cf6' : '#a78bfa'
  const red = isLight ? '#ef4444' : '#f43f5e'

  // 背景填充
  ctx.fillStyle = bg
  ctx.fillRect(0, 0, width, height)

  // 顶部标题区
  ctx.fillStyle = textPrimary
  ctx.font = '700 24px Inter, system-ui, sans-serif'
  ctx.fillText(`ControllerMeta · ${labels.title}`, 36, 48)

  ctx.fillStyle = textMuted
  ctx.font = '500 13px "JetBrains Mono", monospace'
  const metaLine = `${device.name || 'Gamepad'}  |  ${labels.stickLabel}  |  ${settings.directionCount} pts × ${settings.repeatsPerDirection}  |  Outer >= ${Math.round(settings.outerThreshold * 100)}%  |  Settle ${settings.settleDurationMs}ms`
  ctx.fillText(metaLine, 36, 74)

  ctx.textAlign = 'right'
  ctx.fillText(new Date().toLocaleString(), width - 36, 48)
  ctx.textAlign = 'left'

  // 左侧特写死区图容器
  const plotBoxX = 36
  const plotBoxY = 98
  const plotBoxSize = 626
  drawRoundedRect(ctx, plotBoxX, plotBoxY, plotBoxSize, plotBoxSize, 16)
  ctx.fillStyle = surface
  ctx.fill()
  ctx.strokeStyle = border
  ctx.lineWidth = 1.5
  ctx.stroke()

  const cx = plotBoxX + plotBoxSize / 2
  const cy = plotBoxY + plotBoxSize / 2 - 12
  const plotRadiusPx = 250
  const viewR = computeAutoViewRadius(summary)
  const scale = plotRadiusPx / viewR
  const toX = (vx: number) => cx + vx * scale
  const toY = (vy: number) => cy - vy * scale

  // 极坐标参考圆
  const ringSteps = [0.005, 0.01, 0.02, 0.025, 0.05, 0.1, 0.2, 0.25]
  const step = ringSteps.find((s) => s >= viewR / 4) ?? 0.25
  ctx.font = '11px "JetBrains Mono", monospace'
  for (let r = step; r <= viewR + 1e-9; r += step) {
    const pxR = r * scale
    ctx.beginPath()
    ctx.arc(cx, cy, pxR, 0, Math.PI * 2)
    ctx.strokeStyle = grid
    ctx.lineWidth = 1
    ctx.stroke()

    ctx.fillStyle = textMuted
    ctx.fillText(r < 0.1 ? r.toFixed(3).replace(/0$/, '') : r.toFixed(2), cx + pxR + 4, cy - 6)
  }

  ctx.beginPath()
  ctx.arc(cx, cy, plotRadiusPx, 0, Math.PI * 2)
  ctx.strokeStyle = gridStrong
  ctx.lineWidth = 1.5
  ctx.stroke()

  // 原点十字
  ctx.save()
  ctx.strokeStyle = gridStrong
  ctx.lineWidth = 1.2
  ctx.setLineDash([5, 5])
  ctx.beginPath()
  ctx.moveTo(cx - plotRadiusPx, cy)
  ctx.lineTo(cx + plotRadiusPx, cy)
  ctx.moveTo(cx, cy - plotRadiusPx)
  ctx.lineTo(cx, cy + plotRadiusPx)
  ctx.stroke()
  ctx.restore()

  // 轴向死区矩形
  if (settings.showAxialBox && summary.sampleCount > 0) {
    ctx.save()
    ctx.beginPath()
    ctx.rect(
      toX(-summary.axialX),
      toY(summary.axialY),
      summary.axialX * 2 * scale,
      summary.axialY * 2 * scale,
    )
    ctx.fillStyle = orange
    ctx.globalAlpha = 0.06
    ctx.fill()
    ctx.strokeStyle = orange
    ctx.globalAlpha = 0.8
    ctx.lineWidth = 1.5
    ctx.setLineDash([6, 4])
    ctx.stroke()
    ctx.restore()
  }

  // 推荐死区圆 r_rec
  if (summary.sampleCount > 0 && summary.rRecommended > 0) {
    ctx.save()
    ctx.beginPath()
    ctx.arc(cx, cy, summary.rRecommended * scale, 0, Math.PI * 2)
    ctx.strokeStyle = green
    ctx.lineWidth = 2
    ctx.setLineDash([8, 5])
    ctx.stroke()
    ctx.restore()
  }

  // 实测包络圆 r_max
  if (summary.sampleCount > 0 && summary.rMax > 0) {
    ctx.save()
    ctx.beginPath()
    ctx.arc(cx, cy, summary.rMax * scale, 0, Math.PI * 2)
    ctx.fillStyle = blue
    ctx.globalAlpha = 0.1
    ctx.fill()
    ctx.strokeStyle = blue
    ctx.globalAlpha = 0.95
    ctx.lineWidth = 2.5
    ctx.stroke()
    ctx.restore()
  }

  // 凸包多边形
  if (summary.convexHull.length >= 3) {
    ctx.save()
    ctx.beginPath()
    ctx.moveTo(toX(summary.convexHull[0].x), toY(summary.convexHull[0].y))
    for (let i = 1; i < summary.convexHull.length; i++) {
      ctx.lineTo(toX(summary.convexHull[i].x), toY(summary.convexHull[i].y))
    }
    ctx.closePath()
    ctx.fillStyle = purple
    ctx.globalAlpha = 0.22
    ctx.fill()
    ctx.strokeStyle = purple
    ctx.globalAlpha = 0.92
    ctx.lineWidth = 2
    ctx.stroke()
    ctx.restore()
  }

  // 质心标记
  if (summary.sampleCount > 0) {
    const centX = toX(summary.centroid.x)
    const centY = toY(summary.centroid.y)
    ctx.save()
    ctx.strokeStyle = red
    ctx.lineWidth = 2
    ctx.beginPath()
    ctx.moveTo(cx, cy)
    ctx.lineTo(centX, centY)
    ctx.globalAlpha = 0.55
    ctx.stroke()
    ctx.globalAlpha = 1
    ctx.beginPath()
    ctx.moveTo(centX - 7, centY)
    ctx.lineTo(centX + 7, centY)
    ctx.moveTo(centX, centY - 7)
    ctx.lineTo(centX, centY + 7)
    ctx.stroke()
    ctx.restore()
  }

  // 回中落点
  for (const s of samples) {
    const color = directions[s.directionIndex]?.color ?? blue
    ctx.beginPath()
    ctx.arc(toX(s.x), toY(s.y), 4.5, 0, Math.PI * 2)
    ctx.fillStyle = color
    ctx.fill()
  }

  // 底部图例条
  const legendY = plotBoxY + plotBoxSize - 22
  ctx.font = '600 12px Inter, system-ui, sans-serif'
  const legendItems = [
    { color: blue, text: 'r_max' },
    { color: green, text: 'r_rec' },
    { color: purple, text: labels.hullLegend },
    ...(settings.showAxialBox ? [{ color: orange, text: labels.axialLegend }] : []),
    { color: red, text: labels.centroidLegend },
  ]
  let lx = plotBoxX + 24
  for (const item of legendItems) {
    ctx.fillStyle = item.color
    ctx.fillRect(lx, legendY - 8, 10, 10)
    ctx.fillStyle = textMuted
    ctx.fillText(item.text, lx + 16, legendY + 1)
    lx += ctx.measureText(item.text).width + 38
  }

  // 右侧指标面板
  const panelX = 686
  const panelW = 478

  // Hero 两张大卡片：r_max 与 r_rec
  const heroCardW = (panelW - 16) / 2
  const drawHeroCard = (x: number, title: string, value: number, accent: string) => {
    drawRoundedRect(ctx, x, plotBoxY, heroCardW, 122, 14)
    ctx.fillStyle = surface
    ctx.fill()
    ctx.strokeStyle = border
    ctx.lineWidth = 1.5
    ctx.stroke()

    ctx.fillStyle = textMuted
    ctx.font = '600 12px Inter, system-ui, sans-serif'
    ctx.fillText(title, x + 18, plotBoxY + 30)

    ctx.fillStyle = accent
    ctx.font = '800 32px "JetBrains Mono", monospace'
    ctx.fillText(value.toFixed(4), x + 18, plotBoxY + 74)

    ctx.fillStyle = textMuted
    ctx.font = '600 14px "JetBrains Mono", monospace'
    ctx.fillText(`${(value * 100).toFixed(2)}%`, x + 18, plotBoxY + 102)
  }

  drawHeroCard(panelX, labels.rMaxLabel, summary.rMax, blue)
  drawHeroCard(panelX + heroCardW + 16, labels.rRecLabel, summary.rRecommended, green)

  // 次级统计卡片
  const statsY = plotBoxY + 138
  drawRoundedRect(ctx, panelX, statsY, panelW, 178, 14)
  ctx.fillStyle = surface
  ctx.fill()
  ctx.strokeStyle = border
  ctx.lineWidth = 1.5
  ctx.stroke()

  const statRows: Array<[string, string]> = [
    [labels.rAvgLabel, `${summary.rAvg.toFixed(5)} (${(summary.rAvg * 100).toFixed(2)}%)`],
    [labels.rP95Label, `${summary.rP95.toFixed(5)} (${(summary.rP95 * 100).toFixed(2)}%)`],
    [
      labels.centroidLabel,
      `ΔX ${summary.centroid.x >= 0 ? '+' : ''}${summary.centroid.x.toFixed(4)}  ΔY ${summary.centroid.y >= 0 ? '+' : ''}${summary.centroid.y.toFixed(4)}  (r ${summary.centroid.offset.toFixed(4)})`,
    ],
    [labels.spreadLabel, `${summary.centroid.spreadRadius.toFixed(5)} (${(summary.centroid.spreadRadius * 100).toFixed(2)}%)`],
    [labels.axialLabel, `X ±${summary.axialX.toFixed(4)}  /  Y ±${summary.axialY.toFixed(4)}`],
  ]

  statRows.forEach(([k, v], idx) => {
    const ry = statsY + 32 + idx * 31
    ctx.fillStyle = textMuted
    ctx.font = '500 12px Inter, system-ui, sans-serif'
    ctx.fillText(k, panelX + 18, ry)

    ctx.fillStyle = textPrimary
    ctx.font = '600 12px "JetBrains Mono", monospace'
    ctx.textAlign = 'right'
    ctx.fillText(v, panelX + panelW - 18, ry)
    ctx.textAlign = 'left'
  })

  // 分方向摘要列表
  const dirBoxY = statsY + 194
  const dirBoxH = plotBoxY + plotBoxSize - dirBoxY
  drawRoundedRect(ctx, panelX, dirBoxY, panelW, dirBoxH, 14)
  ctx.fillStyle = surface
  ctx.fill()
  ctx.strokeStyle = border
  ctx.lineWidth = 1.5
  ctx.stroke()

  const cols = directions.length > 6 ? 2 : 1
  const rowsPerCol = Math.ceil(directions.length / cols)
  const colW = (panelW - 36) / cols

  summary.directions.forEach((d, idx) => {
    const col = Math.floor(idx / rowsPerCol)
    const row = idx % rowsPerCol
    const x = panelX + 18 + col * colW
    const y = dirBoxY + 30 + row * 42
    const spec = directions[d.directionIndex]

    ctx.beginPath()
    ctx.arc(x + 6, y - 4, 5, 0, Math.PI * 2)
    ctx.fillStyle = spec?.color ?? blue
    ctx.fill()

    ctx.fillStyle = textPrimary
    ctx.font = '600 12px "JetBrains Mono", monospace'
    ctx.fillText(`${spec?.clockLabel ?? `${d.angleDeg}°`}`, x + 18, y)

    ctx.fillStyle = textMuted
    ctx.font = '500 11px "JetBrains Mono", monospace'
    ctx.fillText(
      `max ${d.rMax.toFixed(4)}  avg ${d.rAvg.toFixed(4)}`,
      x + 70,
      y,
    )
  })

  return canvas
}

export async function downloadDeadzoneReportPng(params: RenderPngParams): Promise<void> {
  const canvas = renderDeadzoneReportPng(params)
  const filename = formatExportFilename(params.settings.stick)
  const blob = await new Promise<Blob | null>((resolve) => canvas.toBlob(resolve, 'image/png'))
  if (!blob) return

  const url = URL.createObjectURL(blob)
  try {
    const a = document.createElement('a')
    a.href = url
    a.download = filename
    document.body.appendChild(a)
    a.click()
    document.body.removeChild(a)
  } finally {
    setTimeout(() => URL.revokeObjectURL(url), 1000)
  }
}
