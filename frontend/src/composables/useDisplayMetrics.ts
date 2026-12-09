import { reactive, watch } from 'vue'
import { state } from './useAppState'
import {
  createDisplayMetricsController,
  DEFAULT_DISPLAY_METRICS_REFRESH_MS,
  DISPLAY_METRICS_REFRESH_OPTIONS,
  DISPLAY_METRICS_REFRESH_STORAGE_KEY,
  normalizeDisplayMetricsRefreshMs,
} from '../utils/displayMetrics'

function loadDisplayMetricsRefreshMs(): number {
  try {
    const rawValue = localStorage.getItem(DISPLAY_METRICS_REFRESH_STORAGE_KEY)
    if (rawValue === null) return DEFAULT_DISPLAY_METRICS_REFRESH_MS

    return normalizeDisplayMetricsRefreshMs(Number.parseInt(rawValue, 10))
  } catch {
    return DEFAULT_DISPLAY_METRICS_REFRESH_MS
  }
}

export const displayMetricsState = reactive({
  refreshMs: loadDisplayMetricsRefreshMs(),
  hasRecentData: false,
  hasSeenGamepadData: false,
  staleResetNonce: 0,
  values: reactive({
    reportRate: 0,
    latency: 0,
    jitter: 0,
  }),
})

const controller = createDisplayMetricsController({
  onDisplayMetricsChange(snapshot) {
    displayMetricsState.values.reportRate = snapshot.reportRate
    displayMetricsState.values.latency = snapshot.latency
    displayMetricsState.values.jitter = snapshot.jitter
    displayMetricsState.hasRecentData = controller.hasRecentData()
  },
  onStaleReset() {
    displayMetricsState.staleResetNonce++
  },
})

controller.setRefreshMs(displayMetricsState.refreshMs)

// 选择确认不依赖下一帧采样，立即取消旧设备的指标刷新定时器和显示值。
watch(() => `${state.selectedDeviceId}\0${state.devices.find(device => device.id === state.selectedDeviceId)?.dataSource ?? ''}\0${state.rumbleSession}\0${state.connected}`, () => {
  controller.pushRawMetrics({ connected: false, reportRate: 0, latency: 0, jitter: 0 })
  displayMetricsState.hasSeenGamepadData = false
}, { flush: 'sync' })

watch(
  () => state.gamepadDataTick,
  (tick) => {
    if (tick <= 0) return

    displayMetricsState.hasSeenGamepadData = true
    controller.pushRawMetrics({
      reportRate: state.reportRate,
      latency: state.latency,
      jitter: state.jitter,
      connected: state.connected,
    })
  },
)

export function setDisplayMetricsRefreshMs(nextValue: number) {
  controller.setRefreshMs(nextValue)
  displayMetricsState.refreshMs = controller.getRefreshMs()

  try {
    localStorage.setItem(DISPLAY_METRICS_REFRESH_STORAGE_KEY, String(displayMetricsState.refreshMs))
  } catch {}
}

export function useDisplayMetrics() {
  return {
    displayMetricsState,
    displayMetricsRefreshOptions: DISPLAY_METRICS_REFRESH_OPTIONS,
    setDisplayMetricsRefreshMs,
  }
}
