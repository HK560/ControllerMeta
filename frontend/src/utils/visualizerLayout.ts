import { resolveControllerLayout } from './buttonPresentation.ts'

export type VisualizerLayout = 'xbox' | 'xbox-sym' | 'switch' | 'ds4' | 'ds5' | 'dse'
export type ManualVisualizerLayout = 'auto' | VisualizerLayout

export const VISUALIZER_LAYOUT_STORAGE_KEY = 'cs_visualizer_layout_override'

export const VISUALIZER_LAYOUT_OPTIONS: readonly ManualVisualizerLayout[] = [
  'auto',
  'xbox',
  'xbox-sym',
  'switch',
  'ds4',
  'ds5',
  'dse',
]

const VALID_MANUAL_LAYOUTS = new Set<string>(VISUALIZER_LAYOUT_OPTIONS)

export function isManualVisualizerLayout(value: unknown): value is ManualVisualizerLayout {
  return typeof value === 'string' && VALID_MANUAL_LAYOUTS.has(value)
}

const LAYOUT_ALIASES: Record<string, ManualVisualizerLayout> = {
  auto: 'auto',
  xbox: 'xbox',
  'xbox-sym': 'xbox-sym',
  xbox_sym: 'xbox-sym',
  xboxsym: 'xbox-sym',
  switch: 'switch',
  nintendo: 'switch',
  ds4: 'ds4',
  ps4: 'ds4',
  playstation: 'ds4',
  ps: 'ds4',
  ds5: 'ds5',
  ps5: 'ds5',
  dualsense: 'ds5',
  dse: 'dse',
  edge: 'dse',
}

export function normalizeManualVisualizerLayout(value: unknown): ManualVisualizerLayout | null {
  if (typeof value !== 'string') return null
  const normalized = value.trim().toLowerCase()
  return LAYOUT_ALIASES[normalized] ?? null
}

/**
 * 从覆盖层 URL 解析强制布局参数（支持 hash query 与 search query）。
 * 例如：#gamepad-overlay?layout=xbox-sym 或 ?layout=ds5#gamepad-overlay
 * 未指定或无效时返回 null，表示跟随主程序同步的布局。
 */
export function resolveGamepadOverlayForcedLayout(href: string): ManualVisualizerLayout | null {
  try {
    const url = new URL(href)
    const hashQueryIndex = url.hash.indexOf('?')
    const hashQuery = hashQueryIndex >= 0 ? url.hash.slice(hashQueryIndex + 1) : ''
    const hashParams = new URLSearchParams(hashQuery)
    const rawLayout = hashParams.get('layout') ?? url.searchParams.get('layout')
    return normalizeManualVisualizerLayout(rawLayout)
  } catch {
    return null
  }
}

export function loadSavedManualLayout(): ManualVisualizerLayout {
  try {
    const saved = localStorage.getItem(VISUALIZER_LAYOUT_STORAGE_KEY)
    return isManualVisualizerLayout(saved) ? saved : 'auto'
  } catch {
    return 'auto'
  }
}

/**
 * 解析最终用于可视化渲染的布局类型。
 * 当手动布局不为 'auto' 时，直接忽略设备原本的布局类型和触发行程锁等硬件特征。
 */
export function resolveVisualizerLayout(
  manualLayout: ManualVisualizerLayout,
  layoutType?: string,
  profileName?: string,
  triggerStopL?: number,
  triggerStopR?: number,
): VisualizerLayout {
  if (manualLayout !== 'auto' && VALID_MANUAL_LAYOUTS.has(manualLayout)) {
    return manualLayout
  }

  if (triggerStopL !== undefined || triggerStopR !== undefined) {
    return 'dse'
  }

  const layout = resolveControllerLayout(layoutType, profileName)
  if (layout === 'ds4' || layout === 'ds5' || layout === 'dse') {
    return layout
  }
  if (layout === 'playstation') {
    const name = `${profileName ?? ''} ${layoutType ?? ''}`.toLowerCase()
    if (name.includes('edge') || name.includes('0df2') || name.includes('dse')) return 'dse'
    if (name.includes('dualsense') || name.includes('ps5') || name.includes('0ce6')) return 'ds5'
    return 'ds4'
  }
  if (layout === 'nintendo') return 'switch'
  return 'xbox'
}
