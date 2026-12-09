import { computed } from 'vue'
import { state } from './useAppState'
import { getDeviceFeatures } from '../utils/deviceFeatures'

export function useDeviceFeatures() {
  const device = computed(() => state.devices.find(item => item.id === state.selectedDeviceId))
  const features = computed(() => getDeviceFeatures(state))
  const canRumble = computed(() => [features.value.gripRumble, features.value.leftTriggerRumble,
    features.value.rightTriggerRumble].some(support => support !== false))
  return { device, features, canRumble }
}
