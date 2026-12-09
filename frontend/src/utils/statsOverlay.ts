import type { GamepadDataPayload } from '../types/ipc'

export interface StatsOverlaySession {
  connectedDeviceName: string
  connectedSinceMs: number
}

export function createStatsOverlaySession(): StatsOverlaySession {
  return {
    connectedDeviceName: '',
    connectedSinceMs: 0,
  }
}

export function syncStatsOverlaySession(
  session: StatsOverlaySession,
  payload: Pick<GamepadDataPayload, 'connected' | 'deviceName'>,
  nowMs: number,
) {
  if (!payload.connected) {
    session.connectedDeviceName = ''
    session.connectedSinceMs = 0
    return
  }

  const nextDeviceName = payload.deviceName ?? ''
  if (!session.connectedDeviceName || session.connectedDeviceName !== nextDeviceName) {
    session.connectedDeviceName = nextDeviceName
    session.connectedSinceMs = nowMs
  }
}

function pad2(value: number) {
  return String(value).padStart(2, '0')
}

export function formatStatsDuration(durationMs: number) {
  const totalSeconds = Math.max(0, Math.floor(durationMs / 1000))
  if (totalSeconds >= 3600) {
    const hours = Math.floor(totalSeconds / 3600)
    const minutes = Math.floor((totalSeconds % 3600) / 60)
    return `${pad2(hours)}:${pad2(minutes)}`
  }

  const minutes = Math.floor(totalSeconds / 60)
  const seconds = totalSeconds % 60
  return `${pad2(minutes)}:${pad2(seconds)}`
}

export function formatOverlayMetric(value: number | undefined, digits: number) {
  return Number.isFinite(value) ? Number(value).toFixed(digits) : '--'
}

export function resolveStatsOverlayDeviceName(payload: {
  connected: boolean
  deviceName?: string
  customName?: string
}): { name: string; isCustom: boolean } {
  if (!payload.connected) {
    return { name: '', isCustom: false }
  }

  const custom = payload.customName?.trim()
  if (custom) {
    return { name: custom, isCustom: true }
  }

  const rawName = payload.deviceName?.trim() ?? ''
  if (!rawName) {
    return { name: '', isCustom: false }
  }

  const vidPidMatch = rawName.match(/^(.*?)\s*\((?:VID:[0-9A-Fa-f]{4}\s+PID:[0-9A-Fa-f]{4}|VID:[0-9A-Fa-f]{4}|PID:[0-9A-Fa-f]{4})\)$/i)
  if (vidPidMatch && vidPidMatch[1]?.trim()) {
    return { name: vidPidMatch[1].trim(), isCustom: false }
  }

  return { name: rawName, isCustom: false }
}

export interface StatsOverlayOptions {
  readonly showDevice: boolean
  readonly transparentBg: boolean
  readonly pollingColor: string | null
  readonly jitterColor: string | null
  readonly latencyColor: string | null
  readonly uptimeColor: string | null
}

function normalizeStatsColorParam(raw: string | null): string | null {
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

function parseStatsBooleanFlag(raw: string | null, defaultValue: boolean): boolean {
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

export function resolveStatsOverlayOptions(href: string): StatsOverlayOptions {
  const url = new URL(href)
  const hashQueryIndex = url.hash.indexOf('?')
  const hashQuery = hashQueryIndex >= 0 ? url.hash.slice(hashQueryIndex + 1) : ''
  const params = new URLSearchParams(hashQuery)

  const bgRaw = (params.get('bg') || '').trim().toLowerCase()
  const transparentBg = bgRaw === '0' || bgRaw === 'transparent' || bgRaw === 'none' || bgRaw === 'false'

  return {
    showDevice: parseStatsBooleanFlag(params.get('device') ?? params.get('header'), true),
    transparentBg,
    pollingColor: normalizeStatsColorParam(params.get('pollingColor')),
    jitterColor: normalizeStatsColorParam(params.get('jitterColor')),
    latencyColor: normalizeStatsColorParam(params.get('latencyColor')),
    uptimeColor: normalizeStatsColorParam(params.get('uptimeColor')),
  }
}

