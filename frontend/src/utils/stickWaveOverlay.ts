export type StickWaveSide = 'left' | 'right'
export type StickWaveAxesMode = 'xy' | 'x' | 'y'

export interface StickWaveOverlayOptions {
  readonly stick: StickWaveSide
  readonly axes: StickWaveAxesMode
  readonly timeWindowSec: number
  readonly range: number
  readonly showHud: boolean
  readonly showGrid: boolean
  readonly showFill: boolean
  readonly showGlow: boolean
  readonly transparentBg: boolean
  readonly lineWidth: number | null
  readonly xColor: string | null
  readonly yColor: string | null
}

const DEFAULT_TIME_WINDOW_SEC = 3
const MIN_TIME_WINDOW_SEC = 0.5
const MAX_TIME_WINDOW_SEC = 30

const DEFAULT_RANGE = 1
const MIN_RANGE = 0.05
const MAX_RANGE = 2

const MIN_LINE_WIDTH = 0.5
const MAX_LINE_WIDTH = 8

function clampNumber(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value))
}

function parseFinitePositive(raw: string | null): number | null {
  if (!raw) return null
  const num = Number(raw)
  return Number.isFinite(num) && num > 0 ? num : null
}

function parseBooleanFlag(raw: string | null, defaultValue: boolean): boolean {
  if (raw === null) return defaultValue
  const normalized = raw.trim().toLowerCase()
  if (normalized === '0' || normalized === 'false' || normalized === 'off' || normalized === 'no') {
    return false
  }
  if (normalized === '1' || normalized === 'true' || normalized === 'on' || normalized === 'yes' || normalized === '') {
    return true
  }
  return defaultValue
}

function normalizeColorParam(raw: string | null): string | null {
  if (!raw) return null
  const trimmed = raw.trim()
  if (!trimmed) return null
  // 允许省略 # 的 3/6/8 位十六进制颜色，便于 URL 书写
  if (/^[0-9a-fA-F]{3}$|^[0-9a-fA-F]{6}$|^[0-9a-fA-F]{8}$/.test(trimmed)) {
    return `#${trimmed}`
  }
  if (/^#[0-9a-fA-F]{3,8}$/.test(trimmed) || /^(rgb|rgba|hsl|hsla)\([^)]+\)$/i.test(trimmed)) {
    return trimmed
  }
  return null
}

/**
 * 从 URL hash（如 #stick-wave-overlay?r&window=5&range=0.5&axes=xy&hud=0）解析摇杆曲线覆盖层参数。
 */
export function resolveStickWaveOverlayOptions(href: string): StickWaveOverlayOptions {
  const url = new URL(href)
  const hashQueryIndex = url.hash.indexOf('?')
  const hashQuery = hashQueryIndex >= 0 ? url.hash.slice(hashQueryIndex + 1) : ''
  const params = new URLSearchParams(hashQuery)

  // 摇杆选择：支持 ?r / ?l 简写以及 ?stick=r / ?stick=right / ?stick=l / ?stick=left
  const stickRaw = (params.get('stick') || '').trim().toLowerCase()
  let stick: StickWaveSide = 'left'
  if (stickRaw === 'r' || stickRaw === 'right' || params.has('r')) {
    stick = 'right'
  } else if (stickRaw === 'l' || stickRaw === 'left' || params.has('l')) {
    stick = 'left'
  }

  // 显示轴向：默认同时显示 X/Y，也支持仅 X 或仅 Y
  const axesRaw = (params.get('axes') || params.get('axis') || 'xy').trim().toLowerCase()
  let axes: StickWaveAxesMode = 'xy'
  if (axesRaw === 'x') axes = 'x'
  else if (axesRaw === 'y') axes = 'y'

  const windowRaw = parseFinitePositive(params.get('window') ?? params.get('w'))
  const timeWindowSec = windowRaw !== null
    ? clampNumber(windowRaw, MIN_TIME_WINDOW_SEC, MAX_TIME_WINDOW_SEC)
    : DEFAULT_TIME_WINDOW_SEC

  const rangeRaw = parseFinitePositive(params.get('range') ?? params.get('scale') ?? params.get('zoom'))
  const range = rangeRaw !== null
    ? clampNumber(rangeRaw, MIN_RANGE, MAX_RANGE)
    : DEFAULT_RANGE

  const lineWidthRaw = parseFinitePositive(params.get('lineWidth') ?? params.get('width'))
  const lineWidth = lineWidthRaw !== null
    ? clampNumber(lineWidthRaw, MIN_LINE_WIDTH, MAX_LINE_WIDTH)
    : null

  const bgRaw = (params.get('bg') || '').trim().toLowerCase()
  const transparentBg = bgRaw === '0' || bgRaw === 'transparent' || bgRaw === 'none' || bgRaw === 'false'

  return {
    stick,
    axes,
    timeWindowSec,
    range,
    showHud: parseBooleanFlag(params.get('hud'), true),
    showGrid: parseBooleanFlag(params.get('grid'), true),
    showFill: parseBooleanFlag(params.get('fill'), true),
    showGlow: parseBooleanFlag(params.get('glow'), true),
    transparentBg,
    lineWidth,
    xColor: normalizeColorParam(params.get('xColor') ?? params.get('xc')),
    yColor: normalizeColorParam(params.get('yColor') ?? params.get('yc')),
  }
}

export function formatStickWaveAxisValue(value: number): string {
  if (!Number.isFinite(value)) return ' 0.00000'
  const clamped = clampNumber(value, -1, 1)
  const sign = clamped > 0.000004 ? '+' : clamped < -0.000004 ? '-' : ' '
  return `${sign}${Math.abs(clamped).toFixed(5)}`
}

export function mapStickValueToY(
  value: number,
  range: number,
  topInset: number,
  plotHeight: number,
): number {
  const safeRange = Number.isFinite(range) && range > 0 ? range : 1
  const normalized = clampNumber(value / safeRange, -1, 1)
  const centerY = topInset + plotHeight * 0.5
  return centerY - normalized * (plotHeight * 0.5)
}
