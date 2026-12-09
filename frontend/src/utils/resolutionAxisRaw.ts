import type { DebugAxis, StickPoint } from '../types/ipc'

export type ResolutionAxisId = 'lx' | 'ly' | 'rx' | 'ry'

const AXIS_ROLE_BY_ID: Record<ResolutionAxisId, string> = {
  lx: 'LeftStickX',
  ly: 'LeftStickY',
  rx: 'RightStickX',
  ry: 'RightStickY',
}

const DEBUG_AXIS_INDEX_FALLBACK_BY_ID: Record<ResolutionAxisId, number> = {
  lx: 0,
  ly: 1,
  rx: 2,
  ry: 3,
}

function isResolutionAxisId(axisId: string): axisId is ResolutionAxisId {
  return axisId === 'lx' || axisId === 'ly' || axisId === 'rx' || axisId === 'ry'
}

export function findDebugAxisForResolutionAxis(
  axisId: string,
  debugAxes: DebugAxis[] | undefined | null,
): DebugAxis | null {
  if (!isResolutionAxisId(axisId) || !debugAxes || debugAxes.length === 0) return null

  const expectedRole = AXIS_ROLE_BY_ID[axisId]
  const roleMatch = debugAxes.find((axis) => axis.role === expectedRole)
  if (roleMatch) return roleMatch

  const fallbackIndex = DEBUG_AXIS_INDEX_FALLBACK_BY_ID[axisId]
  return fallbackIndex < debugAxes.length ? debugAxes[fallbackIndex] : null
}

export function getLatestRawValueForResolutionAxis(
  axisId: string,
  leftStickBatch: StickPoint[] | undefined | null,
  rightStickBatch: StickPoint[] | undefined | null,
): number | null {
  if (!isResolutionAxisId(axisId)) return null

  const batch = axisId.startsWith('l') ? leftStickBatch : rightStickBatch
  const latest = batch && batch.length > 0 ? batch[batch.length - 1] : null
  if (!latest) return null

  const rawValue = axisId.endsWith('x') ? latest.rawX : latest.rawY
  return typeof rawValue === 'number' && Number.isFinite(rawValue) ? rawValue : null
}

export function getRawValueCountForDebugAxis(axis: DebugAxis | null): number | null {
  if (!axis) return null

  const rawValueCount = axis.max - axis.min + 1
  if (!Number.isFinite(rawValueCount) || rawValueCount <= 0) return null

  return rawValueCount
}
