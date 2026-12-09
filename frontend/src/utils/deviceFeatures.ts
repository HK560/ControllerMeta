import type { DeviceFeatures, DeviceInfo } from '../types/ipc.ts'
import type { EzvgChannels, EzvgClip, RumbleFrame } from './ezvgRumble.ts'

const unavailable: DeviceFeatures = {
  gripRumble: false, leftTriggerRumble: false, rightTriggerRumble: false,
  adaptiveTriggers: false, motion: false, gyroCalibration: false,
  statsOnly: false, rawLatency: false, rumbleReason: 'waiting'
}

export function getDeviceFeatures(state: {
  connected: boolean; selectedDeviceId: string; devices: DeviceInfo[]; isMockMode?: boolean;
  hasMotion?: boolean; hasAdaptiveTriggers?: boolean; layoutType?: string
}): DeviceFeatures {
  if (state.isMockMode) return {
    ...unavailable, gripRumble: true, adaptiveTriggers: state.hasAdaptiveTriggers === true, motion: state.hasMotion === true,
    leftTriggerRumble: state.layoutType === 'xbox', rightTriggerRumble: state.layoutType === 'xbox', rumbleReason: ''
  }
  if (!state.connected) return { ...unavailable, rumbleReason: 'no_device' }
  const device = state.devices.find(item => item.id === state.selectedDeviceId)
  if (device && !device.connected) return { ...unavailable, rumbleReason: 'no_device' }
  return device?.features ?? unavailable
}

// null 表示尚未确认实体能力，保留试验入口并由界面提示条件。
export function filterRumbleFrame(frame: RumbleFrame, features: DeviceFeatures): Required<RumbleFrame> {
  return {
    left: features.gripRumble !== false ? frame.left : 0,
    right: features.gripRumble !== false ? frame.right : 0,
    triggerLeft: features.leftTriggerRumble !== false ? (frame.triggerLeft ?? frame.left) : 0,
    triggerRight: features.rightTriggerRumble !== false ? (frame.triggerRight ?? frame.right) : 0
  }
}

export function canPlayRumbleClip(
  clip: Pick<EzvgClip, 'initial_state' | 'events'> | null, features: DeviceFeatures
): boolean {
  if (!clip) return false
  const hasOutput = (channels: Partial<EzvgChannels>) =>
    (features.gripRumble !== false && ((channels.large_motor ?? 0) > 0 || (channels.small_motor ?? 0) > 0)) ||
    (features.leftTriggerRumble !== false && (channels.left_trigger ?? 0) > 0) ||
    (features.rightTriggerRumble !== false && (channels.right_trigger ?? 0) > 0)
  return hasOutput(clip.initial_state) || clip.events.some(hasOutput)
}

export function getStatsOnlyCommand(source: string, protocol: string, enabled: boolean, restoreMode = 'direct_hid') {
  if (source === 'gameinput') return { type: 'set_gameinput_stats_only_mode', enabled }
  if (source === 'auto' && protocol === 'HID') {
    return { type: 'set_acquisition_mode', mode: enabled ? 'stats_only' : restoreMode }
  }
  return null
}
