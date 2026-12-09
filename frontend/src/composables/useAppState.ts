import { reactive, ref, markRaw } from 'vue'
import type { AppState, StickPoint, GamepadDataPayload, DeviceListPayload } from '@/types/ipc'
import {
  dashboardTriggerLeftUnique,
  dashboardTriggerRightUnique,
  flushTriggerInspectionRenderTick,
  recordTriggerInspectionIngress,
  resetDashboardTriggerUnique,
  resetTriggerInspectionStats,
} from './useTriggerInspection.ts'

// ==========================================
// 核心状态 (Global State)
// ==========================================

export const state = reactive<AppState>({
  currentView: 'dashboard',
  connected: false,
  deviceName: '',
  customName: '',
  profileName: '',
  layoutType: 'xbox',
  hasAdaptiveTriggers: false,
  reportRate: 0,
  latency: 0,
  jitter: 0,
  gamepadDataTick: 0,
  totalSamples: 0,
  buttons: 0,
  triggerL: 0,
  triggerR: 0,
  hidActive: false,
  xinputActive: false,
  dinputActive: false,
  gameInputActive: false,
  steamInputActive: false,
  dataSource: '',
  triggerAssisted: false,
  triggerCombinedAxis: false,
  triggerStepL: 0,
  triggerStepR: 0,
  leftStickCurrent: { x: 0, y: 0 },
  rightStickCurrent: { x: 0, y: 0 },
  debugAxes: [],
  logHistory: [],
  maxSamples: 2500,
  backendLogs: [],
  isMockMode: false,
  vibrationLeft: 0,
  vibrationRight: 0,
  devices: [],
  selectedDeviceId: '',
  rumbleSession: '',
  unifiedDeviceRecognitionEnabled: true,
  unifiedRecognitionDegraded: false,
  blockedDeviceCount: 0,
  enabledFilterRuleCount: 0,
  deviceFilterFocusTarget: '',
  deviceFilterFocusNonce: 0,
  latencyBuf: markRaw({
    t: new Float64Array(131072),
    v: new Float64Array(131072),
    head: 0,
    count: 0,
    capacity: 131072,
  }),
  latencyBufTick: 0,
  latencyOnlyOnStickChange: false,
  reportWindow: 300,
  latencyRecording: false,
  statsOnlyRawLatency: true,
  steamAvailable: false,
  isSteamBuild: false,
  steamInputType: '',
  hasMotion: false,
  motionSettings: {
    autoResetEnabled: false,
    autoResetThreshold: 0.02,  // 降低阈值，对微小漂移更敏感
    autoResetTimeMs: 1500,     // 增加静止时间，避免误触发
    resetViewMode: 'front',
    selectedModel: 'ps5'
  },
  motionResetSignal: 0,
  enableGamepadNav: false,
  connectedCount: 0,
  updateStatus: 'idle',
  updateInfo: {
    version: '',
    url: '',
    notes: ''
  },
  gyro: { x: 0, y: 0, z: 0 },
  accel: { x: 0, y: 0, z: 0 },
  quat: { w: 1, x: 0, y: 0, z: 0 },
  maxPoints: 500,
  latencyHistory: [],
  batteryPercent: -1,
  batteryCharging: false,
  triggerStopL: undefined,
  triggerStopR: undefined,
  isDirectActive: false,
  touchpad: [],
  hidMonitor: {
    enabled: false,
    connected: false,
    unsupported: true,
    error: '',
    snapshot: null,
    probeResult: null,
    lastUpdated: 0,
  },
  openToolIds: [],
})

export const hasUpdate = ref(false)
export const updateCheckStatus = ref<'idle' | 'checking' | 'available' | 'up_to_date' | 'error'>('idle')

export const mockProfileId = ref('xbox_360')
export const leftStickBatch = ref<StickPoint[]>([])
export const rightStickBatch = ref<StickPoint[]>([])

export const overlayMaxPoints = ref(2500)
export const overlayResetSignal = ref(0)
export let overlayLastDeviceName = ''

export function setOverlayLastDeviceName(name: string) {
  overlayLastDeviceName = name
}

// ==========================================
// 摇杆与扳机的高频缓冲区及状态
// ==========================================

export let lastLoggedButtons = -1
export let lastLoggedTriggers = { l: -1, r: -1 }
export let lastLoggedSticks = { lx: 0, ly: 0, rx: 0, ry: 0 }
export let lastLogTime = 0

export function resetTracking() {
  lastLoggedButtons = -1
  lastLoggedTriggers = { l: -1, r: -1 }
  lastLoggedSticks = { lx: 0, ly: 0, rx: 0, ry: 0 }
  resetTriggerInspectionStats()
  resetDashboardTriggerUnique()
  state.triggerStepL = 0
  state.triggerStepR = 0
}

/** 重置仪表盘扳机唯一值计数（可按左/右单独重置） */
export function resetTriggerUnique(side?: 'left' | 'right') {
  resetDashboardTriggerUnique(side)
  if (!side || side === 'left') state.triggerStepL = 0
  if (!side || side === 'right') state.triggerStepR = 0
}

// ==========================================
// IPC 数据接收的高频缓存
// ==========================================

export let _pendingGamepadData: GamepadDataPayload | null = null
export let _pendingLeftStick: StickPoint[] = []
export let _pendingRightStick: StickPoint[] = []
export let _pendingLatencyT: number[] = []
export let _pendingLatencyV: number[] = []
export let _latencyQpcOriginUs: number | null = null
export let _latencyPerfOriginMs: number | null = null
export let _gamepadRafPending = false
export let _isStoppingBufferFull = false

export function clearLatencyHistoryState() {
  state.latencyBuf.head = 0
  state.latencyBuf.count = 0
  state.latencyBufTick++
  _latencyQpcOriginUs = null
  _latencyPerfOriginMs = null
  _pendingLatencyT = []
  _pendingLatencyV = []
}

export function resetPendingState() {
  _pendingGamepadData = null
  _pendingLeftStick = []
  _pendingRightStick = []
  _pendingLatencyT = []
  _pendingLatencyV = []
  _latencyQpcOriginUs = null
  _latencyPerfOriginMs = null
  _gamepadRafPending = false
  _isStoppingBufferFull = false
}

export function resetInputStateForDeviceChange() {
  resetPendingState()
  resetTracking()
  state.buttons = 0
  state.triggerL = 0
  state.triggerR = 0
  state.triggerStepL = 0
  state.triggerStepR = 0
  state.triggerStopL = undefined
  state.triggerStopR = undefined
  state.hasAdaptiveTriggers = false
  state.hasMotion = false
  state.batteryPercent = -1
  state.batteryCharging = false
  state.leftStickCurrent = { x: 0, y: 0 }
  state.rightStickCurrent = { x: 0, y: 0 }
  state.debugAxes = []
  state.touchpad = []
  state.totalSamples = 0
  state.reportRate = state.latency = state.jitter = 0
  state.hidActive = state.xinputActive = state.dinputActive = state.gameInputActive = state.steamInputActive = false
  state.dataSource = ''
  state.triggerAssisted = false
  state.triggerCombinedAxis = false
  state.vibrationLeft = state.vibrationRight = 0
  leftStickBatch.value = []
  rightStickBatch.value = []
}

export function applyDeviceListState(msg: DeviceListPayload) {
  const previous = state.devices.find(device => device.id === state.selectedDeviceId)
  const selected = msg.devices?.find(device => device.id === msg.selectedId)
  const changed = state.selectedDeviceId !== (msg.selectedId || '') || previous?.dataSource !== selected?.dataSource ||
    previous?.connected !== selected?.connected ||
    (!!state.rumbleSession && state.rumbleSession !== (msg.rumbleSession || ''))
  if (changed) {
    resetInputStateForDeviceChange()
    state.profileName = selected?.name || ''
    state.customName = ''
    state.layoutType = selected?.layoutType || 'generic'
  }
  state.rumbleSession = msg.rumbleSession || ''
  state.devices = msg.devices || []
  state.selectedDeviceId = msg.selectedId || ''
  state.connectedCount = state.devices.filter(device => device.connected).length
  state.connected = selected?.connected === true
  state.deviceName = selected?.name || ''
  if (selected?.layoutType) state.layoutType = selected.layoutType
  state.hasMotion = state.connected && (selected?.features?.motion ?? state.hasMotion)
  state.hasAdaptiveTriggers = state.connected && (selected?.features?.adaptiveTriggers ?? state.hasAdaptiveTriggers)
}

export function queueGamepadData(msg: GamepadDataPayload) {
  _pendingGamepadData = msg
  // 标量状态每个渲染帧只应用最新的一个推送包；扳机分度检测必须在入站处逐包记录，
  // 否则同一帧内到达的多个推送包会被 requestAnimationFrame 合并而丢失中间值。
  recordTriggerInspectionIngress(msg)
  if (msg.leftStick && msg.leftStick.length > 0) _pendingLeftStick.push(...msg.leftStick)
  if (msg.rightStick && msg.rightStick.length > 0) _pendingRightStick.push(...msg.rightStick)
  if (msg.newLatencySamples) {
    const qpcTs = msg.newLatencySamples.t 
    const vs = msg.newLatencySamples.v

    if (_latencyQpcOriginUs === null) {
      _latencyQpcOriginUs = qpcTs[0]
      _latencyPerfOriginMs = performance.now()
    }

    const qpcOrigin = _latencyQpcOriginUs
    const perfOrigin = _latencyPerfOriginMs || performance.now()
    for (let i = 0; i < vs.length; i++) {
      _pendingLatencyT.push(perfOrigin + ((qpcTs as any)[i] - qpcOrigin) / 1000)
    }
    _pendingLatencyV.push(...(vs as any))
  }
}

export function applyPendingGamepadData(isOverlayMode: boolean, isGamepadOverlayMode: boolean) {
  _gamepadRafPending = false
  // 记录是无损的（逐包累加），视图按 10Hz 节拍重放：512 条 SVG 不应该跟着每个推送包重绘。
  flushTriggerInspectionRenderTick(performance.now())
  const data = _pendingGamepadData
  if (!data) return
  _pendingGamepadData = null
  
  const leftBatch = _pendingLeftStick.length > 0 ? _pendingLeftStick : null
  const rightBatch = _pendingRightStick.length > 0 ? _pendingRightStick : null
  const latencyT = _pendingLatencyT.length > 0 ? _pendingLatencyT : null
  const latencyV = _pendingLatencyV.length > 0 ? _pendingLatencyV : null
  
  _pendingLeftStick = []
  _pendingRightStick = []
  _pendingLatencyT = []
  _pendingLatencyV = []

  state.connected = true
  if (data.deviceName) {
    state.deviceName = data.deviceName
  }
  if (data.customName !== undefined) {
    state.customName = data.customName
  }

  if ((isOverlayMode || isGamepadOverlayMode) && data.deviceName) {
    if (overlayLastDeviceName && data.deviceName !== overlayLastDeviceName) {
      overlayResetSignal.value++
      state.profileName = data.profileName || data.deviceName || ''
    }
    overlayLastDeviceName = data.deviceName
  }
  
  state.profileName = data.profileName ?? data.deviceName ?? state.profileName
  state.layoutType = data.layoutType || state.layoutType
  // 缺失能力字段不能用名称或布局推断，避免在协议分离条目上显示无效输出。
  state.hasAdaptiveTriggers = data.hasAdaptiveTriggers ?? state.hasAdaptiveTriggers
  state.reportRate = data.reportRate || 0
  state.latency = data.latency || 0
  state.jitter = data.jitter || 0
  state.buttons = data.buttons || 0
  state.triggerL = data.triggerL || 0
  state.triggerR = data.triggerR || 0
  state.triggerStopL = data.triggerStopL
  state.triggerStopR = data.triggerStopR

  // 仪表盘"唯一值"持续检测，不受高级扳机分度检测面板暂停状态影响
  state.triggerStepL = dashboardTriggerLeftUnique.value
  state.triggerStepR = dashboardTriggerRightUnique.value

  state.hidActive = data.hidActive || false
  state.isDirectActive = data.isDirectActive || false
  state.xinputActive = data.xinputActive || false
  if (data.dinputActive !== undefined) state.dinputActive = data.dinputActive
  state.gameInputActive = data.gameInputActive || false
  state.steamInputActive = data.steamInputActive || false
  state.dataSource = data.dataSource || state.dataSource
  state.triggerAssisted = data.triggerAssisted === true
  state.triggerCombinedAxis = data.triggerCombinedAxis === true
  state.steamInputType = data.steamInputType || ''
  state.hasMotion = data.hasIMU ?? state.hasMotion

  state.batteryPercent = data.batteryPercent !== undefined ? data.batteryPercent : -1
  state.batteryCharging = data.batteryCharging || false
  state.touchpad = data.touchpad || []
  
  if (data.vibrationLeft !== undefined) state.vibrationLeft = data.vibrationLeft
  if (data.vibrationRight !== undefined) state.vibrationRight = data.vibrationRight

  if (latencyV && latencyT) {
    const buf = state.latencyBuf
    const cap = buf.capacity
    const limit = buf.capacity

    if (state.latencyRecording && (buf.count + latencyV.length >= limit)) {
      state.latencyRecording = false
      _isStoppingBufferFull = true 
      if ((window as any).chrome?.webview) {
        (window as any).chrome.webview.postMessage(JSON.stringify({
          type: 'set_latency_recording',
          recording: false
        }))
      }
      // Note: Toast dispatch handled by trigger mechanism not directly here to decouple
      window.dispatchEvent(new CustomEvent('cs_buffer_full_toast'))
    }

    for (let i = 0; i < latencyV.length; i++) {
      const idx = (buf.head + buf.count) % cap
      buf.t[idx] = latencyT[i]
      buf.v[idx] = latencyV[i]
      if (buf.count < limit) {
        buf.count++
      } else {
        buf.head = (buf.head + 1) % cap
      }
    }
    state.latencyBufTick++
  }
  
  if (data.statsOnlyRawLatency !== undefined) state.statsOnlyRawLatency = data.statsOnlyRawLatency
  if (data.latencyOnlyOnStickChange !== undefined) state.latencyOnlyOnStickChange = data.latencyOnlyOnStickChange
  if (data.latencyRecording !== undefined) {
    if (!(_isStoppingBufferFull && data.latencyRecording === true)) {
      state.latencyRecording = data.latencyRecording
      if (data.latencyRecording === false) _isStoppingBufferFull = false
    }
  }
  if (data.reportWindow !== undefined) state.reportWindow = data.reportWindow

  if (leftBatch) {
    leftStickBatch.value = leftBatch
    const last = leftBatch[leftBatch.length - 1]
    state.leftStickCurrent = { x: last.x, y: last.y }
  } else {
    leftStickBatch.value = []
  }

  if (rightBatch) {
    rightStickBatch.value = rightBatch
    const last = rightBatch[rightBatch.length - 1]
    state.rightStickCurrent = { x: last.x, y: last.y }
  } else {
    rightStickBatch.value = []
  }

  state.totalSamples += (latencyV?.length || leftBatch?.length || 0)
  state.gamepadDataTick++
  // 仅在 payload 显式携带 debugAxes 时更新，避免非 HID 数据源残留旧轴数据
  if (data.debugAxes) {
    state.debugAxes = data.debugAxes
  } else {
    state.debugAxes = []
  }
}
