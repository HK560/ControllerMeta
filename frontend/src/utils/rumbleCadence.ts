export const MANUAL_RUMBLE_EMIT_INTERVAL_MS = 16

type ManualRumbleEmitOptions = {
  now: number;
  lastSentAt: number;
  force?: boolean;
  minIntervalMs?: number;
}

export function shouldEmitManualRumble({
  now,
  lastSentAt,
  force = false,
  minIntervalMs = MANUAL_RUMBLE_EMIT_INTERVAL_MS
}: ManualRumbleEmitOptions): boolean {
  return force || (now - lastSentAt >= minIntervalMs)
}
