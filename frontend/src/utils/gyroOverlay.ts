import type { IMUSample } from '../types/ipc'

export interface GyroOverlayVec3 {
  x: number
  y: number
  z: number
}

export interface GyroOverlayState {
  gyro: GyroOverlayVec3
  accel: GyroOverlayVec3
  hasSample: boolean
}

export interface GyroOverlayNormalizedSample {
  gx: number
  gy: number
  gz: number
  ax: number
  ay: number
  az: number
  t: number
}

type ImuDataEvent = {
  type: 'imu_data'
  samples?: IMUSample[]
}

type ImuStateEvent = {
  type: 'imu_state'
  quaternion?: number[]
  accelerometer?: number[]
  gyroscope?: number[]
}

export type GyroOverlayEvent = ImuDataEvent | ImuStateEvent

export interface GyroOverlayViewOptions {
  statusOnly: boolean
  transparentBg: boolean
  xColor: string | null
  yColor: string | null
  zColor: string | null
}

function normalizeGyroColorParam(raw: string | null): string | null {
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

export function createEmptyGyroOverlayState(): GyroOverlayState {
  return {
    gyro: { x: 0, y: 0, z: 0 },
    accel: { x: 0, y: 0, z: 0 },
    hasSample: false,
  }
}

export function resetGyroOverlayState(state: GyroOverlayState) {
  state.gyro.x = 0
  state.gyro.y = 0
  state.gyro.z = 0
  state.accel.x = 0
  state.accel.y = 0
  state.accel.z = 0
  state.hasSample = false
}

export function resolveGyroOverlayViewOptions(href: string): GyroOverlayViewOptions {
  const url = new URL(href)
  const hashQueryIndex = url.hash.indexOf('?')
  const hashQuery = hashQueryIndex >= 0 ? url.hash.slice(hashQueryIndex + 1) : ''
  const hashParams = new URLSearchParams(hashQuery)
  const bgRaw = (hashParams.get('bg') || '').trim().toLowerCase()
  const transparentBg = bgRaw === '0' || bgRaw === 'transparent' || bgRaw === 'none' || bgRaw === 'false'

  return {
    statusOnly: hashParams.has('s'),
    transparentBg,
    xColor: normalizeGyroColorParam(hashParams.get('xColor') ?? hashParams.get('xc')),
    yColor: normalizeGyroColorParam(hashParams.get('yColor') ?? hashParams.get('yc')),
    zColor: normalizeGyroColorParam(hashParams.get('zColor') ?? hashParams.get('zc')),
  }
}

function applyLatestSample(
  state: GyroOverlayState,
  sample: Pick<GyroOverlayNormalizedSample, 'gx' | 'gy' | 'gz' | 'ax' | 'ay' | 'az'>,
) {
  state.gyro.x = sample.gx
  state.gyro.y = sample.gy
  state.gyro.z = sample.gz
  state.accel.x = sample.ax
  state.accel.y = sample.ay
  state.accel.z = sample.az
  state.hasSample = true
}

export function normalizeGyroOverlayEvent(
  event: GyroOverlayEvent,
  timestampMs: number,
): GyroOverlayNormalizedSample[] {
  if (event.type === 'imu_data') {
    return event.samples?.map(sample => ({
      gx: sample.gx,
      gy: sample.gy,
      gz: sample.gz,
      ax: sample.ax,
      ay: sample.ay,
      az: sample.az,
      t: sample.t,
    })) ?? []
  }

  if (!event.gyroscope || !event.accelerometer) {
    return []
  }

  return [
    {
      gx: event.gyroscope[0] ?? 0,
      gy: event.gyroscope[1] ?? 0,
      gz: event.gyroscope[2] ?? 0,
      ax: event.accelerometer[0] ?? 0,
      ay: event.accelerometer[1] ?? 0,
      az: event.accelerometer[2] ?? 0,
      t: timestampMs,
    },
  ]
}

export function applyImuOverlayEvent(state: GyroOverlayState, event: GyroOverlayEvent, timestampMs = Date.now()) {
  const samples = normalizeGyroOverlayEvent(event, timestampMs)
  const latest = samples[samples.length - 1]
  if (!latest) {
    return
  }

  applyLatestSample(state, latest)
}

export function formatGyroOverlayValue(value: number, hasSample: boolean) {
  return hasSample ? value.toFixed(2) : '--'
}

export function formatGyroOverlaySampleRate(sampleRate: number, hasSample: boolean) {
  return hasSample && Number.isFinite(sampleRate) && sampleRate > 0
    ? String(Math.round(sampleRate))
    : '--'
}
