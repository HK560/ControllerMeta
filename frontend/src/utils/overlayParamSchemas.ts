import type { DesktopOverlayTemplateId } from '../types/desktopOverlay'
import { buildDesktopOverlayRoute } from './overlayTemplates.ts'
import { resolveGyroOverlayViewOptions } from './gyroOverlay.ts'
import { resolveStatsOverlayOptions } from './statsOverlay.ts'
import { resolveStickStepOverlayOptions } from './stickStepOverlay.ts'
import { resolveStickWaveOverlayOptions } from './stickWaveOverlay.ts'
import { resolveGamepadOverlayForcedLayout } from './visualizerLayout.ts'

export type OverlayParamValue = string | number | boolean
export type OverlayParamValues = Record<string, OverlayParamValue>

export type OverlayParamFieldType = 'segmented' | 'select' | 'number' | 'switch' | 'color'

export interface OverlayParamOption {
  readonly value: string | number
  readonly labelKey: string
}

export interface OverlayParamFieldSchema {
  readonly key: string
  readonly type: OverlayParamFieldType
  readonly labelKey: string
  readonly tipKey?: string
  readonly group: 'basic' | 'algorithm' | 'display' | 'style'
  readonly defaultValue: OverlayParamValue
  readonly options?: readonly OverlayParamOption[]
  readonly min?: number
  readonly max?: number
  readonly step?: number
  readonly unit?: string
}

export interface OverlayTemplateParamSchema {
  readonly templateId: DesktopOverlayTemplateId
  readonly fields: readonly OverlayParamFieldSchema[]
}

export type SticksMode = 'both' | 'left' | 'right'

export interface SticksOverlayOptions {
  readonly stickMode: SticksMode
  readonly showLabel: boolean
  readonly transparentBg: boolean
  readonly dotSize: number | null
  readonly trailSize: number | null
  readonly dotColor: string | null
  readonly dotGlow: string | null
  readonly trailColor: string | null
}

export type ButtonOverlayAlign = 'left' | 'center' | 'right'

export interface ButtonOverlayOptions {
  readonly align: ButtonOverlayAlign
  readonly gap: number | null
  readonly opacity: number | null
}

const DEFAULT_STICKS_DOT_SIZE = 12
const DEFAULT_STICKS_TRAIL_SIZE = 7
const DEFAULT_STICKS_DOT_COLOR = '#ffffff'
const DEFAULT_STICKS_DOT_GLOW = '#96c8ff'
const DEFAULT_STICKS_TRAIL_COLOR = '#4f8cff'

const DEFAULT_WAVE_LINE_WIDTH = 2.2
const DEFAULT_WAVE_X_COLOR = '#38bdf8'
const DEFAULT_WAVE_Y_COLOR = '#f472b6'

const DEFAULT_STATS_POLLING_COLOR = '#4f8cff'
const DEFAULT_STATS_JITTER_COLOR = '#fb923c'
const DEFAULT_STATS_LATENCY_COLOR = '#34d399'
const DEFAULT_STATS_UPTIME_COLOR = '#f8fafc'

const DEFAULT_GYRO_X_COLOR = '#f87171'
const DEFAULT_GYRO_Y_COLOR = '#4ade80'
const DEFAULT_GYRO_Z_COLOR = '#60a5fa'

const DEFAULT_BUTTON_GAP = 12
const DEFAULT_BUTTON_OPACITY = 1

function parseUrlBooleanFlag(raw: string | null, defaultValue: boolean): boolean {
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

function parseUrlFinitePositive(raw: string | null): number | null {
  if (!raw) return null
  const num = Number(raw)
  return Number.isFinite(num) && num > 0 ? num : null
}

function normalizeUrlColorParam(raw: string | null): string | null {
  if (!raw) return null
  const trimmed = raw.trim()
  if (!trimmed) return null
  if (/^[0-9a-fA-F]{3}$|^[0-9a-fA-F]{6}$|^[0-9a-fA-F]{8}$/.test(trimmed)) {
    return `#${trimmed}`
  }
  if (/^#[0-9a-fA-F]{3,8}$/.test(trimmed) || /^(rgb|rgba|hsl|hsla)\([^)]+\)$/i.test(trimmed)) {
    return trimmed
  }
  return null
}

/**
 * 从 URL hash（如 #overlay?l&dotSize=16&dotColor=ff0000&trailColor=00ffcc）解析摇杆轨迹覆盖层参数。
 */
export function resolveSticksOverlayOptions(href: string): SticksOverlayOptions {
  const url = new URL(href)
  const hashQueryIndex = url.hash.indexOf('?')
  const hashQuery = hashQueryIndex >= 0 ? url.hash.slice(hashQueryIndex + 1) : ''
  const hashParams = new URLSearchParams(hashQuery)
  const lowerQuery = hashQuery.toLowerCase()

  const onlyLeft = lowerQuery === 'l' || hashParams.has('l')
  const onlyRight = lowerQuery === 'r' || hashParams.has('r')
  const stickMode: SticksMode = onlyLeft && !onlyRight ? 'left' : (onlyRight && !onlyLeft ? 'right' : 'both')

  const bgRaw = (hashParams.get('bg') || '').trim().toLowerCase()
  const transparentBg = bgRaw === '0' || bgRaw === 'transparent' || bgRaw === 'none' || bgRaw === 'false'

  const dotSizeRaw = parseUrlFinitePositive(hashParams.get('dotSize') ?? hashParams.get('ds'))
  const dotSize = dotSizeRaw !== null ? Math.min(60, Math.max(2, Math.round(dotSizeRaw))) : null

  const trailSizeRaw = parseUrlFinitePositive(hashParams.get('trailSize') ?? hashParams.get('ts'))
  const trailSize = trailSizeRaw !== null ? Math.min(40, Math.max(1, Math.round(trailSizeRaw))) : null

  return {
    stickMode,
    showLabel: parseUrlBooleanFlag(hashParams.get('label'), true),
    transparentBg,
    dotSize,
    trailSize,
    dotColor: normalizeUrlColorParam(hashParams.get('dotColor') ?? hashParams.get('dc')),
    dotGlow: normalizeUrlColorParam(hashParams.get('dotGlow') ?? hashParams.get('dg')),
    trailColor: normalizeUrlColorParam(hashParams.get('trailColor') ?? hashParams.get('tc')),
  }
}

/**
 * 从 URL hash（如 #button-overlay?align=center&gap=16&opacity=0.85）解析按键流覆盖层参数。
 */
export function resolveButtonOverlayOptions(href: string): ButtonOverlayOptions {
  const url = new URL(href)
  const hashQueryIndex = url.hash.indexOf('?')
  const hashQuery = hashQueryIndex >= 0 ? url.hash.slice(hashQueryIndex + 1) : ''
  const params = new URLSearchParams(hashQuery)

  const alignRaw = (params.get('align') || 'left').trim().toLowerCase()
  const align: ButtonOverlayAlign = alignRaw === 'center' || alignRaw === 'right' ? alignRaw : 'left'

  const gapRaw = parseUrlFinitePositive(params.get('gap'))
  const gap = gapRaw !== null ? Math.min(32, Math.max(4, Math.round(gapRaw))) : null

  const opacityRaw = parseUrlFinitePositive(params.get('opacity'))
  const opacity = opacityRaw !== null
    ? Math.round(Math.min(1, Math.max(0.2, opacityRaw)) * 100) / 100
    : null

  return {
    align,
    gap,
    opacity,
  }
}

const OVERLAY_PARAM_SCHEMAS: Record<DesktopOverlayTemplateId, readonly OverlayParamFieldSchema[]> = {
  gamepad: [
    {
      key: 'layout',
      type: 'select',
      labelKey: 'overlay.params.gamepad_layout',
      group: 'basic',
      defaultValue: 'auto',
      options: [
        { value: 'auto', labelKey: 'overlay.params.layout_auto' },
        { value: 'xbox', labelKey: 'overlay.params.layout_xbox' },
        { value: 'xbox-sym', labelKey: 'overlay.params.layout_xbox_sym' },
        { value: 'switch', labelKey: 'overlay.params.layout_switch' },
        { value: 'ds4', labelKey: 'overlay.params.layout_ds4' },
        { value: 'ds5', labelKey: 'overlay.params.layout_ds5' },
        { value: 'dse', labelKey: 'overlay.params.layout_dse' },
      ],
    },
  ],
  sticks: [
    {
      key: 'stickMode',
      type: 'segmented',
      labelKey: 'overlay.params.stick_mode',
      group: 'basic',
      defaultValue: 'both',
      options: [
        { value: 'both', labelKey: 'overlay.params.stick_both' },
        { value: 'left', labelKey: 'overlay.params.stick_left' },
        { value: 'right', labelKey: 'overlay.params.stick_right' },
      ],
    },
    {
      key: 'showLabel',
      type: 'switch',
      labelKey: 'overlay.params.show_label',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'transparentBg',
      type: 'switch',
      labelKey: 'overlay.params.transparent_bg',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'dotSize',
      type: 'number',
      labelKey: 'overlay.params.dot_size',
      group: 'style',
      defaultValue: DEFAULT_STICKS_DOT_SIZE,
      min: 2,
      max: 60,
      step: 1,
      unit: 'px',
    },
    {
      key: 'trailSize',
      type: 'number',
      labelKey: 'overlay.params.trail_size',
      group: 'style',
      defaultValue: DEFAULT_STICKS_TRAIL_SIZE,
      min: 1,
      max: 40,
      step: 1,
      unit: 'px',
    },
    {
      key: 'dotColor',
      type: 'color',
      labelKey: 'overlay.params.dot_color',
      group: 'style',
      defaultValue: DEFAULT_STICKS_DOT_COLOR,
    },
    {
      key: 'dotGlow',
      type: 'color',
      labelKey: 'overlay.params.dot_glow',
      group: 'style',
      defaultValue: DEFAULT_STICKS_DOT_GLOW,
    },
    {
      key: 'trailColor',
      type: 'color',
      labelKey: 'overlay.params.trail_color',
      group: 'style',
      defaultValue: DEFAULT_STICKS_TRAIL_COLOR,
    },
  ],
  'stick-wave': [
    {
      key: 'stick',
      type: 'segmented',
      labelKey: 'overlay.params.stick',
      group: 'basic',
      defaultValue: 'left',
      options: [
        { value: 'left', labelKey: 'overlay.params.stick_left' },
        { value: 'right', labelKey: 'overlay.params.stick_right' },
      ],
    },
    {
      key: 'axes',
      type: 'segmented',
      labelKey: 'overlay.params.axes',
      group: 'basic',
      defaultValue: 'xy',
      options: [
        { value: 'xy', labelKey: 'overlay.params.axis_xy' },
        { value: 'x', labelKey: 'overlay.params.axis_x' },
        { value: 'y', labelKey: 'overlay.params.axis_y' },
      ],
    },
    {
      key: 'window',
      type: 'number',
      labelKey: 'overlay.params.time_window',
      group: 'basic',
      defaultValue: 3,
      min: 0.5,
      max: 30,
      step: 0.5,
      unit: 's',
    },
    {
      key: 'range',
      type: 'number',
      labelKey: 'overlay.params.range',
      group: 'basic',
      defaultValue: 1,
      min: 0.05,
      max: 2,
      step: 0.05,
    },
    {
      key: 'showHud',
      type: 'switch',
      labelKey: 'overlay.params.show_hud',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'showGrid',
      type: 'switch',
      labelKey: 'overlay.params.show_grid',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'showFill',
      type: 'switch',
      labelKey: 'overlay.params.show_fill',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'showGlow',
      type: 'switch',
      labelKey: 'overlay.params.show_glow',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'transparentBg',
      type: 'switch',
      labelKey: 'overlay.params.transparent_bg',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'lineWidth',
      type: 'number',
      labelKey: 'overlay.params.line_width',
      group: 'style',
      defaultValue: DEFAULT_WAVE_LINE_WIDTH,
      min: 0.5,
      max: 8,
      step: 0.1,
      unit: 'px',
    },
    {
      key: 'xColor',
      type: 'color',
      labelKey: 'overlay.params.x_color',
      group: 'style',
      defaultValue: DEFAULT_WAVE_X_COLOR,
    },
    {
      key: 'yColor',
      type: 'color',
      labelKey: 'overlay.params.y_color',
      group: 'style',
      defaultValue: DEFAULT_WAVE_Y_COLOR,
    },
  ],
  'stick-step': [
    {
      key: 'stick',
      type: 'segmented',
      labelKey: 'overlay.params.stick',
      group: 'basic',
      defaultValue: 'left',
      options: [
        { value: 'left', labelKey: 'overlay.params.stick_left' },
        { value: 'right', labelKey: 'overlay.params.stick_right' },
      ],
    },
    {
      key: 'axis',
      type: 'segmented',
      labelKey: 'overlay.params.axes',
      group: 'basic',
      defaultValue: 'xy',
      options: [
        { value: 'xy', labelKey: 'overlay.params.axis_xy' },
        { value: 'x', labelKey: 'overlay.params.axis_x' },
        { value: 'y', labelKey: 'overlay.params.axis_y' },
      ],
    },
    {
      key: 'window',
      type: 'number',
      labelKey: 'overlay.params.time_window',
      group: 'basic',
      defaultValue: 5,
      min: 1,
      max: 30,
      step: 1,
      unit: 's',
    },
    {
      key: 'topCount',
      type: 'number',
      labelKey: 'overlay.params.top_count',
      group: 'basic',
      defaultValue: 3,
      min: 2,
      max: 5,
      step: 1,
    },
    {
      key: 'source',
      type: 'segmented',
      labelKey: 'overlay.params.data_source',
      group: 'basic',
      defaultValue: 'auto',
      options: [
        { value: 'auto', labelKey: 'overlay.params.source_auto' },
        { value: 'raw', labelKey: 'overlay.params.source_raw' },
        { value: 'norm', labelKey: 'overlay.params.source_norm' },
      ],
    },
    {
      key: 'percentDecimals',
      type: 'segmented',
      labelKey: 'overlay.params.percent_decimals',
      group: 'basic',
      defaultValue: 1,
      options: [
        { value: 0, labelKey: 'overlay.params.decimals_0' },
        { value: 1, labelKey: 'overlay.params.decimals_1' },
        { value: 2, labelKey: 'overlay.params.decimals_2' },
      ],
    },
    {
      key: 'showHeader',
      type: 'switch',
      labelKey: 'overlay.params.show_header',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'showRibbon',
      type: 'switch',
      labelKey: 'overlay.params.show_ribbon',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'showCount',
      type: 'switch',
      labelKey: 'overlay.params.show_count',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'showBits',
      type: 'switch',
      labelKey: 'overlay.params.show_bits',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'showUnique',
      type: 'switch',
      labelKey: 'overlay.params.show_unique',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'showFooter',
      type: 'switch',
      labelKey: 'overlay.params.show_footer',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'holdLast',
      type: 'switch',
      labelKey: 'overlay.params.hold_last',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'transparentBg',
      type: 'switch',
      labelKey: 'overlay.params.transparent_bg',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'robustGcd',
      type: 'switch',
      labelKey: 'overlay.params.robust_gcd',
      tipKey: 'tests.opt_robust_gcd_tip',
      group: 'algorithm',
      defaultValue: false,
    },
    {
      key: 'mergeAdjacent',
      type: 'switch',
      labelKey: 'overlay.params.merge_adjacent',
      tipKey: 'tests.opt_merge_adjacent_tip',
      group: 'algorithm',
      defaultValue: false,
    },
    {
      key: 'filterBoundary',
      type: 'switch',
      labelKey: 'overlay.params.filter_boundary',
      tipKey: 'tests.opt_filter_boundary_tip',
      group: 'algorithm',
      defaultValue: false,
    },
    {
      key: 'filterJitter',
      type: 'switch',
      labelKey: 'overlay.params.filter_jitter',
      tipKey: 'tests.opt_filter_jitter_tip',
      group: 'algorithm',
      defaultValue: false,
    },
  ],
  motion: [],
  stats: [
    {
      key: 'showDevice',
      type: 'switch',
      labelKey: 'overlay.params.show_device',
      group: 'display',
      defaultValue: true,
    },
    {
      key: 'transparentBg',
      type: 'switch',
      labelKey: 'overlay.params.transparent_bg',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'pollingColor',
      type: 'color',
      labelKey: 'overlay.params.polling_color',
      group: 'style',
      defaultValue: DEFAULT_STATS_POLLING_COLOR,
    },
    {
      key: 'jitterColor',
      type: 'color',
      labelKey: 'overlay.params.jitter_color',
      group: 'style',
      defaultValue: DEFAULT_STATS_JITTER_COLOR,
    },
    {
      key: 'latencyColor',
      type: 'color',
      labelKey: 'overlay.params.latency_color',
      group: 'style',
      defaultValue: DEFAULT_STATS_LATENCY_COLOR,
    },
    {
      key: 'uptimeColor',
      type: 'color',
      labelKey: 'overlay.params.uptime_color',
      group: 'style',
      defaultValue: DEFAULT_STATS_UPTIME_COLOR,
    },
  ],
  gyro: [
    {
      key: 'statusOnly',
      type: 'switch',
      labelKey: 'overlay.params.gyro_status_only',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'transparentBg',
      type: 'switch',
      labelKey: 'overlay.params.transparent_bg',
      group: 'display',
      defaultValue: false,
    },
    {
      key: 'xColor',
      type: 'color',
      labelKey: 'overlay.params.x_color',
      group: 'style',
      defaultValue: DEFAULT_GYRO_X_COLOR,
    },
    {
      key: 'yColor',
      type: 'color',
      labelKey: 'overlay.params.y_color',
      group: 'style',
      defaultValue: DEFAULT_GYRO_Y_COLOR,
    },
    {
      key: 'zColor',
      type: 'color',
      labelKey: 'overlay.params.z_color',
      group: 'style',
      defaultValue: DEFAULT_GYRO_Z_COLOR,
    },
  ],
  buttons: [
    {
      key: 'align',
      type: 'segmented',
      labelKey: 'overlay.params.align',
      group: 'basic',
      defaultValue: 'left',
      options: [
        { value: 'left', labelKey: 'overlay.params.align_left' },
        { value: 'center', labelKey: 'overlay.params.align_center' },
        { value: 'right', labelKey: 'overlay.params.align_right' },
      ],
    },
    {
      key: 'gap',
      type: 'number',
      labelKey: 'overlay.params.button_gap',
      group: 'style',
      defaultValue: DEFAULT_BUTTON_GAP,
      min: 4,
      max: 32,
      step: 1,
      unit: 'px',
    },
    {
      key: 'opacity',
      type: 'number',
      labelKey: 'overlay.params.button_opacity',
      group: 'style',
      defaultValue: DEFAULT_BUTTON_OPACITY,
      min: 0.2,
      max: 1,
      step: 0.05,
    },
  ],
}

function toDummyHref(routeOrHref: string, templateId: DesktopOverlayTemplateId): string {
  const trimmed = (routeOrHref || '').trim()
  if (/^https?:\/\//i.test(trimmed)) {
    return trimmed
  }
  const baseRoute = buildDesktopOverlayRoute(templateId)
  if (!trimmed) {
    return `http://localhost/${baseRoute}`
  }
  if (trimmed.startsWith('#')) {
    return `http://localhost/${trimmed}`
  }
  if (trimmed.startsWith('?')) {
    return `http://localhost/${baseRoute}${trimmed}`
  }
  return `http://localhost/${baseRoute}?${trimmed}`
}

function clampFieldNumber(value: unknown, field: OverlayParamFieldSchema): number {
  const fallback = typeof field.defaultValue === 'number' ? field.defaultValue : 0
  const num = typeof value === 'number' ? value : Number(value)
  if (!Number.isFinite(num)) return fallback
  const min = field.min ?? -Infinity
  const max = field.max ?? Infinity
  const clamped = Math.min(max, Math.max(min, num))
  if (field.step && field.step >= 1) {
    return Math.round(clamped)
  }
  return Math.round(clamped * 100) / 100
}

function normalizeHexColor(value: unknown, fallback: string): string {
  if (typeof value !== 'string') return fallback
  const trimmed = value.trim()
  if (/^#[0-9a-fA-F]{6}$/.test(trimmed)) return trimmed.toLowerCase()
  if (/^[0-9a-fA-F]{6}$/.test(trimmed)) return `#${trimmed.toLowerCase()}`
  if (/^#[0-9a-fA-F]{3}$/.test(trimmed)) {
    const [, r, g, b] = trimmed.toLowerCase()
    return `#${r}${r}${g}${g}${b}${b}`
  }
  return fallback
}

function formatNumberQueryValue(value: number): string {
  return Number.isInteger(value) ? String(value) : String(Number(value.toFixed(2)))
}

export function getOverlayParamFields(templateId: DesktopOverlayTemplateId): readonly OverlayParamFieldSchema[] {
  return OVERLAY_PARAM_SCHEMAS[templateId] ?? []
}

export function hasOverlayParams(templateId: DesktopOverlayTemplateId): boolean {
  return getOverlayParamFields(templateId).length > 0
}

export function getDefaultOverlayParams(templateId: DesktopOverlayTemplateId): OverlayParamValues {
  const result: OverlayParamValues = {}
  for (const field of getOverlayParamFields(templateId)) {
    result[field.key] = field.defaultValue
  }
  return result
}

export function normalizeOverlayParams(
  templateId: DesktopOverlayTemplateId,
  raw: Partial<OverlayParamValues> | null | undefined,
): OverlayParamValues {
  const result = getDefaultOverlayParams(templateId)
  if (!raw) return result

  for (const field of getOverlayParamFields(templateId)) {
    const val = raw[field.key]
    if (val === undefined) continue
    if (field.type === 'switch') {
      result[field.key] = Boolean(val)
    } else if (field.type === 'number') {
      result[field.key] = clampFieldNumber(val, field)
    } else if (field.type === 'color') {
      result[field.key] = normalizeHexColor(val, String(field.defaultValue))
    } else if (field.options && field.options.length > 0) {
      const matched = field.options.find(opt => String(opt.value) === String(val))
      result[field.key] = matched ? matched.value : field.defaultValue
    } else {
      result[field.key] = String(val)
    }
  }

  return result
}

/**
 * 从完整 URL 或 Hash 路由（如 #stick-wave-overlay?r&window=5）解析出表单参数对象。
 */
export function parseOverlayParamsFromRoute(
  templateId: DesktopOverlayTemplateId,
  routeOrHref: string,
): OverlayParamValues {
  const defaults = getDefaultOverlayParams(templateId)
  if (!hasOverlayParams(templateId)) return defaults

  const href = toDummyHref(routeOrHref, templateId)

  if (templateId === 'gamepad') {
    const forced = resolveGamepadOverlayForcedLayout(href)
    return normalizeOverlayParams(templateId, { layout: forced ?? 'auto' })
  }

  if (templateId === 'sticks') {
    const opts = resolveSticksOverlayOptions(href)
    return normalizeOverlayParams(templateId, {
      stickMode: opts.stickMode,
      showLabel: opts.showLabel,
      transparentBg: opts.transparentBg,
      dotSize: opts.dotSize ?? DEFAULT_STICKS_DOT_SIZE,
      trailSize: opts.trailSize ?? DEFAULT_STICKS_TRAIL_SIZE,
      dotColor: opts.dotColor ?? DEFAULT_STICKS_DOT_COLOR,
      dotGlow: opts.dotGlow ?? DEFAULT_STICKS_DOT_GLOW,
      trailColor: opts.trailColor ?? DEFAULT_STICKS_TRAIL_COLOR,
    })
  }

  if (templateId === 'stick-wave') {
    const opts = resolveStickWaveOverlayOptions(href)
    return normalizeOverlayParams(templateId, {
      stick: opts.stick,
      axes: opts.axes,
      window: opts.timeWindowSec,
      range: opts.range,
      showHud: opts.showHud,
      showGrid: opts.showGrid,
      showFill: opts.showFill,
      showGlow: opts.showGlow,
      transparentBg: opts.transparentBg,
      lineWidth: opts.lineWidth ?? DEFAULT_WAVE_LINE_WIDTH,
      xColor: opts.xColor ?? DEFAULT_WAVE_X_COLOR,
      yColor: opts.yColor ?? DEFAULT_WAVE_Y_COLOR,
    })
  }

  if (templateId === 'stick-step') {
    const opts = resolveStickStepOverlayOptions(href)
    return normalizeOverlayParams(templateId, {
      stick: opts.stick,
      axis: opts.axis,
      window: opts.timeWindowSec,
      topCount: opts.topCount,
      source: opts.source,
      percentDecimals: opts.percentDecimals,
      showHeader: opts.showHeader,
      showRibbon: opts.showRibbon,
      showCount: opts.showCount,
      showBits: opts.showBits,
      showUnique: opts.showUnique,
      showFooter: opts.showFooter,
      holdLast: opts.holdLast,
      transparentBg: opts.transparentBg,
      robustGcd: opts.robustGcd,
      mergeAdjacent: opts.mergeAdjacent,
      filterBoundary: opts.filterBoundary,
      filterJitter: opts.filterJitter,
    })
  }

  if (templateId === 'stats') {
    const opts = resolveStatsOverlayOptions(href)
    return normalizeOverlayParams(templateId, {
      showDevice: opts.showDevice,
      transparentBg: opts.transparentBg,
      pollingColor: opts.pollingColor ?? DEFAULT_STATS_POLLING_COLOR,
      jitterColor: opts.jitterColor ?? DEFAULT_STATS_JITTER_COLOR,
      latencyColor: opts.latencyColor ?? DEFAULT_STATS_LATENCY_COLOR,
      uptimeColor: opts.uptimeColor ?? DEFAULT_STATS_UPTIME_COLOR,
    })
  }

  if (templateId === 'gyro') {
    const opts = resolveGyroOverlayViewOptions(href)
    return normalizeOverlayParams(templateId, {
      statusOnly: opts.statusOnly,
      transparentBg: opts.transparentBg,
      xColor: opts.xColor ?? DEFAULT_GYRO_X_COLOR,
      yColor: opts.yColor ?? DEFAULT_GYRO_Y_COLOR,
      zColor: opts.zColor ?? DEFAULT_GYRO_Z_COLOR,
    })
  }

  if (templateId === 'buttons') {
    const opts = resolveButtonOverlayOptions(href)
    return normalizeOverlayParams(templateId, {
      align: opts.align,
      gap: opts.gap ?? DEFAULT_BUTTON_GAP,
      opacity: opts.opacity ?? DEFAULT_BUTTON_OPACITY,
    })
  }

  return defaults
}

/**
 * 将表单参数序列化为规范化 Hash 路由（省略默认值以保持 URL 精简）。
 */
export function buildOverlayRouteWithParams(
  templateId: DesktopOverlayTemplateId,
  rawValues: Partial<OverlayParamValues> | null | undefined,
): string {
  const baseRoute = buildDesktopOverlayRoute(templateId)
  if (!hasOverlayParams(templateId)) return baseRoute

  const values = normalizeOverlayParams(templateId, rawValues)
  const parts: string[] = []

  if (templateId === 'gamepad') {
    if (values.layout && values.layout !== 'auto') {
      parts.push(`layout=${values.layout}`)
    }
  } else if (templateId === 'sticks') {
    if (values.stickMode === 'left') parts.push('l')
    else if (values.stickMode === 'right') parts.push('r')
    if (values.showLabel === false) parts.push('label=0')
    if (values.transparentBg === true) parts.push('bg=0')
    if (Number(values.dotSize) !== DEFAULT_STICKS_DOT_SIZE) {
      parts.push(`dotSize=${formatNumberQueryValue(Number(values.dotSize))}`)
    }
    if (Number(values.trailSize) !== DEFAULT_STICKS_TRAIL_SIZE) {
      parts.push(`trailSize=${formatNumberQueryValue(Number(values.trailSize))}`)
    }
    const dotColor = normalizeHexColor(values.dotColor, DEFAULT_STICKS_DOT_COLOR)
    if (dotColor !== DEFAULT_STICKS_DOT_COLOR) parts.push(`dotColor=${dotColor.slice(1)}`)
    const dotGlow = normalizeHexColor(values.dotGlow, DEFAULT_STICKS_DOT_GLOW)
    if (dotGlow !== DEFAULT_STICKS_DOT_GLOW) parts.push(`dotGlow=${dotGlow.slice(1)}`)
    const trailColor = normalizeHexColor(values.trailColor, DEFAULT_STICKS_TRAIL_COLOR)
    if (trailColor !== DEFAULT_STICKS_TRAIL_COLOR) parts.push(`trailColor=${trailColor.slice(1)}`)
  } else if (templateId === 'stick-wave') {
    if (values.stick === 'right') parts.push('stick=right')
    if (values.axes !== 'xy') parts.push(`axes=${values.axes}`)
    if (values.window !== 3) parts.push(`window=${formatNumberQueryValue(Number(values.window))}`)
    if (values.range !== 1) parts.push(`range=${formatNumberQueryValue(Number(values.range))}`)
    if (values.showHud === false) parts.push('hud=0')
    if (values.showGrid === false) parts.push('grid=0')
    if (values.showFill === false) parts.push('fill=0')
    if (values.showGlow === false) parts.push('glow=0')
    if (values.transparentBg === true) parts.push('bg=0')
    if (Math.abs(Number(values.lineWidth) - DEFAULT_WAVE_LINE_WIDTH) > 0.001) {
      parts.push(`lineWidth=${formatNumberQueryValue(Number(values.lineWidth))}`)
    }
    const xColor = normalizeHexColor(values.xColor, DEFAULT_WAVE_X_COLOR)
    if (xColor !== DEFAULT_WAVE_X_COLOR) {
      parts.push(`xColor=${xColor.slice(1)}`)
    }
    const yColor = normalizeHexColor(values.yColor, DEFAULT_WAVE_Y_COLOR)
    if (yColor !== DEFAULT_WAVE_Y_COLOR) {
      parts.push(`yColor=${yColor.slice(1)}`)
    }
  } else if (templateId === 'stick-step') {
    if (values.stick === 'right') parts.push('stick=right')
    if (values.axis !== 'xy') parts.push(`axis=${values.axis}`)
    if (values.window !== 5) parts.push(`window=${formatNumberQueryValue(Number(values.window))}`)
    if (values.topCount !== 3) parts.push(`top=${values.topCount}`)
    if (values.source !== 'auto') parts.push(`source=${values.source}`)
    if (values.percentDecimals !== 1) parts.push(`decimals=${values.percentDecimals}`)
    if (values.showHeader === false) parts.push('header=0')
    if (values.showRibbon === false) parts.push('bar=0')
    if (values.showCount === false) parts.push('count=0')
    if (values.showBits === true) parts.push('bits=1')
    if (values.showUnique === true) parts.push('unique=1')
    if (values.showFooter === true) parts.push('footer=1')
    if (values.holdLast === true) parts.push('hold=1')
    if (values.transparentBg === true) parts.push('bg=0')
    if (values.robustGcd === true) parts.push('gcd=1')
    if (values.mergeAdjacent === true) parts.push('merge=1')
    if (values.filterBoundary === true) parts.push('clip=1')
    if (values.filterJitter === true) parts.push('dejitter=1')
  } else if (templateId === 'stats') {
    if (values.showDevice === false) parts.push('device=0')
    if (values.transparentBg === true) parts.push('bg=0')
    const pollingColor = normalizeHexColor(values.pollingColor, DEFAULT_STATS_POLLING_COLOR)
    if (pollingColor !== DEFAULT_STATS_POLLING_COLOR) parts.push(`pollingColor=${pollingColor.slice(1)}`)
    const jitterColor = normalizeHexColor(values.jitterColor, DEFAULT_STATS_JITTER_COLOR)
    if (jitterColor !== DEFAULT_STATS_JITTER_COLOR) parts.push(`jitterColor=${jitterColor.slice(1)}`)
    const latencyColor = normalizeHexColor(values.latencyColor, DEFAULT_STATS_LATENCY_COLOR)
    if (latencyColor !== DEFAULT_STATS_LATENCY_COLOR) parts.push(`latencyColor=${latencyColor.slice(1)}`)
    const uptimeColor = normalizeHexColor(values.uptimeColor, DEFAULT_STATS_UPTIME_COLOR)
    if (uptimeColor !== DEFAULT_STATS_UPTIME_COLOR) parts.push(`uptimeColor=${uptimeColor.slice(1)}`)
  } else if (templateId === 'gyro') {
    if (values.statusOnly === true) parts.push('s')
    if (values.transparentBg === true) parts.push('bg=0')
    const xColor = normalizeHexColor(values.xColor, DEFAULT_GYRO_X_COLOR)
    if (xColor !== DEFAULT_GYRO_X_COLOR) parts.push(`xColor=${xColor.slice(1)}`)
    const yColor = normalizeHexColor(values.yColor, DEFAULT_GYRO_Y_COLOR)
    if (yColor !== DEFAULT_GYRO_Y_COLOR) parts.push(`yColor=${yColor.slice(1)}`)
    const zColor = normalizeHexColor(values.zColor, DEFAULT_GYRO_Z_COLOR)
    if (zColor !== DEFAULT_GYRO_Z_COLOR) parts.push(`zColor=${zColor.slice(1)}`)
  } else if (templateId === 'buttons') {
    if (values.align !== 'left') parts.push(`align=${values.align}`)
    if (Number(values.gap) !== DEFAULT_BUTTON_GAP) {
      parts.push(`gap=${formatNumberQueryValue(Number(values.gap))}`)
    }
    if (Math.abs(Number(values.opacity) - DEFAULT_BUTTON_OPACITY) > 0.001) {
      parts.push(`opacity=${formatNumberQueryValue(Number(values.opacity))}`)
    }
  }

  return parts.length > 0 ? `${baseRoute}?${parts.join('&')}` : baseRoute
}

export function hasCustomOverlayParams(
  templateId: DesktopOverlayTemplateId,
  routeOrHref: string,
): boolean {
  if (!hasOverlayParams(templateId)) return false
  const canonical = buildOverlayRouteWithParams(templateId, parseOverlayParamsFromRoute(templateId, routeOrHref))
  return canonical !== buildDesktopOverlayRoute(templateId)
}

/**
 * 为桌面浮窗列表项生成简短可读的参数摘要标签数组（用于在同模板多窗口间快速区分）。
 */
export function getOverlayParamSummaryTags(
  templateId: DesktopOverlayTemplateId,
  routeOrHref: string,
  t: (key: string) => string,
): string[] {
  if (!hasOverlayParams(templateId)) return []
  const values = parseOverlayParamsFromRoute(templateId, routeOrHref)
  const tags: string[] = []

  if (templateId === 'gamepad') {
    if (values.layout && values.layout !== 'auto') {
      tags.push(String(values.layout).toUpperCase())
    }
    return tags
  }

  if (templateId === 'sticks') {
    if (values.stickMode === 'left') tags.push(t('overlay.params.stick_left'))
    else if (values.stickMode === 'right') tags.push(t('overlay.params.stick_right'))
    if (values.transparentBg) tags.push(t('overlay.params.transparent_bg_short'))
    return tags
  }

  if (templateId === 'stats') {
    if (values.showDevice === false) tags.push(t('overlay.params.hide_device_short'))
    if (values.transparentBg) tags.push(t('overlay.params.transparent_bg_short'))
    return tags
  }

  if (templateId === 'gyro') {
    if (values.statusOnly) tags.push(t('overlay.params.gyro_status_only'))
    if (values.transparentBg) tags.push(t('overlay.params.transparent_bg_short'))
    return tags
  }

  if (templateId === 'buttons') {
    if (values.align !== 'left') tags.push(t(`overlay.params.align_${values.align}`))
    if (Number(values.gap) !== DEFAULT_BUTTON_GAP) tags.push(`${values.gap}px`)
    return tags
  }

  if (templateId === 'stick-wave') {
    tags.push(values.stick === 'right' ? 'RS' : 'LS')
    if (values.axes !== 'xy') tags.push(String(values.axes).toUpperCase())
    if (values.window !== 3) tags.push(`${values.window}s`)
    if (values.transparentBg) tags.push(t('overlay.params.transparent_bg_short'))
    return tags
  }

  if (templateId === 'stick-step') {
    const stickTag = values.stick === 'right' ? 'RS' : 'LS'
    const axisTag = String(values.axis).toUpperCase()
    tags.push(`${stickTag}/${axisTag}`)
    if (values.window !== 5) tags.push(`${values.window}s`)
    if (values.topCount !== 3) tags.push(`Top ${values.topCount}`)
    if (values.transparentBg) tags.push(t('overlay.params.transparent_bg_short'))
    return tags
  }

  return tags
}
