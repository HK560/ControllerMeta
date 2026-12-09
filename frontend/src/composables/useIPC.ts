import { 
  state, leftStickBatch, rightStickBatch, setOverlayLastDeviceName, overlayLastDeviceName, overlayResetSignal, 
  _pendingGamepadData, _pendingLeftStick, _pendingRightStick, _pendingLatencyT, _pendingLatencyV,
  _latencyQpcOriginUs, _latencyPerfOriginMs, _gamepadRafPending, _isStoppingBufferFull,
  lastLoggedButtons, lastLoggedTriggers, lastLoggedSticks, lastLogTime,
  hasUpdate, overlayMaxPoints, resetTracking, resetPendingState, resetInputStateForDeviceChange, clearLatencyHistoryState, updateCheckStatus,
  applyPendingGamepadData as doApplyPendingGamepadData, queueGamepadData, applyDeviceListState
} from './useAppState'
import { isOverlayMode, isGamepadOverlayMode, isOverlayServerClient, isStickWaveOverlayMode, isStickStepOverlayMode } from './useSettings'
import { setDisplayMetricsRefreshMs } from './useDisplayMetrics'
import { APP_CONFIG } from '../config'
import type { BackendMessage, UISyncData } from '@/types/ipc'
import {
  createFrontendAchievementBridge,
  createFrontendAchievementDefinitions,
} from '../utils/frontendAchievements.ts'
import {
  handleButtonDetectionDisconnect,
  processButtonDetectionMessage,
} from './useButtonDetection'

let rafPending = false
const logFrontendAchievement = (message: string) => console.info(message)
const isFrontendAchievementBridgeDisabled = () => state.isMockMode || !((window as any).chrome?.webview)
const frontendAchievementBridge = createFrontendAchievementBridge({
  achievements: createFrontendAchievementDefinitions(),
  isDisabled: isFrontendAchievementBridgeDisabled,
  log: logFrontendAchievement,
  postMessage: (message) => {
    ;(window as any).chrome.webview.postMessage(message)
  },
})
let steamInputNativeWarningShown = false
let autoBindingWarningShown = false

function isMainAppSurface(): boolean {
  return !isOverlayMode && !isGamepadOverlayMode && !isOverlayServerClient
}

function showSteamInputWarningDialog(
  confirmDialogRef: any,
  t: any,
  titleKey: string,
  messageKey: string,
): void {
  if (!confirmDialogRef?.value || !isMainAppSurface()) return

  confirmDialogRef.value.show({
    title: t(titleKey),
    message: t(messageKey),
    linkText: t('steam_input_warning.docs_link'),
    linkUrl: APP_CONFIG.official.steamInputDocsUrl,
    confirmText: t('dialog.confirm'),
    hideCancel: true,
    danger: true,
  })
}

function showAutoBindingUnavailableDialog(confirmDialogRef: any, t: any): boolean {
  if (!confirmDialogRef?.value || !isMainAppSurface()) return false

  confirmDialogRef.value.show({
    title: t('auto_binding_unavailable_title'),
    message: t('auto_binding_unavailable_message'),
    confirmText: t('dialog.confirm'),
    hideCancel: true,
  })
  return true
}

export function scheduleGamepadRaf() {
  if (rafPending) return
  rafPending = true
  requestAnimationFrame(applyPendingGamepadData)
}

function addLogEntry(deviceName: string, data: any, t: any) {
  const entry = {
    id: Math.random().toString(36).substr(2, 9) + Date.now(),
    timestamp: Date.now(),
    deviceName: deviceName,
    buttons: state.buttons,
    lx: state.leftStickCurrent.x,
    ly: state.leftStickCurrent.y,
    rx: state.rightStickCurrent.x,
    ry: state.rightStickCurrent.y,
    lt: state.triggerL,
    rt: state.triggerR
  }

  state.logHistory.push(entry)

  if (state.logHistory.length > state.maxSamples) {
    state.logHistory = state.logHistory.slice(-state.maxSamples)
  }
}

export function applyPendingGamepadData() {
  rafPending = false
  doApplyPendingGamepadData(isOverlayMode || isStickWaveOverlayMode || isStickStepOverlayMode, isGamepadOverlayMode)
}

export function handleBackendMessage(
  msg: BackendMessage,
  t: any,
  motionViewRef: any,
  toastRef: any,
  updateDialogRef: any,
  applySyncData: (data: UISyncData, localeRef: any) => void,
  localeRef: any,
  confirmDialogRef?: any,
) {
  if (!msg) return

  if (msg.type === 'theme_update') {
    if (msg.ui_sync) {
      applySyncData(msg.ui_sync, localeRef)
      if (msg.ui_sync.metrics_ms !== undefined) {
        setDisplayMetricsRefreshMs(Number(msg.ui_sync.metrics_ms))
      }
    }
    return
  }

  if (msg.type === 'settings_update') {
    if (isOverlayMode && msg.maxPoints !== undefined) overlayMaxPoints.value = msg.maxPoints
    return
  }

  if (msg.type === 'ui_sync') {
    applySyncData(msg.data, localeRef)
    if (msg.data?.metrics_ms !== undefined) {
      setDisplayMetricsRefreshMs(Number(msg.data.metrics_ms))
    }
    return
  }

  if (msg.type === 'clear_latency_history') {
    clearLatencyHistoryState()
    return
  }

  if (msg.type === 'imu_data') {
    if (msg.samples?.length && motionViewRef?.value) {
      (motionViewRef.value as any).handleIMUData(msg.samples, (msg as any).calibrationStatus)
    }
    return
  }

  if (msg.type === 'log') {
    state.backendLogs.push({
      id: Math.random().toString(36).substr(2, 9) + Date.now(),
      timestamp: Date.now(),
      level: msg.level || 'info',
      message: msg.message
    })
    if (state.backendLogs.length > 1000) state.backendLogs.shift()
    return
  }

  if (msg.type === 'toast_notification') {
    const message = msg.message.startsWith('toast.') ? t(msg.message) : msg.message
    toastRef?.value?.show(message, msg.level || 'info', msg.duration || 2500)
    return
  }

  if (msg.type === 'rumble_session') {
    if (state.rumbleSession && state.rumbleSession !== msg.session) resetInputStateForDeviceChange()
    state.rumbleSession = msg.session
    return
  }

  if (msg.type === 'device_list') {
    applyDeviceListState(msg)
    state.unifiedDeviceRecognitionEnabled = msg.unifiedDeviceRecognitionEnabled !== false
    state.unifiedRecognitionDegraded = !!msg.unifiedRecognitionDegraded
    if (typeof msg.blockedDeviceCount === 'number') {
      state.blockedDeviceCount = msg.blockedDeviceCount
    }
    if (typeof msg.enabledFilterRuleCount === 'number') {
      state.enabledFilterRuleCount = msg.enabledFilterRuleCount
    }
    if (msg.unifiedRecognitionDegraded) {
      if (!autoBindingWarningShown) {
        autoBindingWarningShown = showAutoBindingUnavailableDialog(confirmDialogRef, t)
      }
    } else {
      autoBindingWarningShown = false
    }
    return
  }

  if (msg.type === 'update_check_result') {
    if (state.isSteamBuild) {
      state.updateStatus = 'idle'
      updateCheckStatus.value = 'idle'
      hasUpdate.value = false
      return
    }

    state.updateStatus = msg.status
    updateCheckStatus.value = msg.status
    if (msg.status === 'available') {
      hasUpdate.value = true
      updateDialogRef?.value?.show({
        currentVersion: msg.currentVersion || '',
        latestVersion: msg.latestVersion || '',
        releaseUrl: msg.releaseUrl || '',
        releaseNotes: msg.releaseNotes || '',
        publishedAt: msg.publishedAt || '',
        downloadUrl: msg.downloadUrl || '',
        autoUpdateAvailable: msg.autoUpdateAvailable === true,
      })
    }
    return
  }

  if (msg.type === 'update_download_progress') {
    updateDialogRef?.value?.onDownloadProgress(msg)
    return
  }

  if (msg.type === 'update_download_complete') {
    updateDialogRef?.value?.onDownloadComplete(msg)
    return
  }

  if (msg.type === 'update_download_cancelled') {
    updateDialogRef?.value?.onDownloadCancelled(msg)
    return
  }

  if (msg.type === 'update_download_error') {
    updateDialogRef?.value?.onDownloadError(msg)
    return
  }

  if (msg.type === 'steam_status') {
    state.isSteamBuild = !!msg.isSteamBuild
    state.steamAvailable = msg.available || false
    if (!msg.available) state.steamInputType = ''
    const steamInputActive = !!msg.steamInputActive || (msg.controllerCount || 0) > 0 || !!msg.controllers?.length
    if (steamInputActive && !steamInputNativeWarningShown) {
      steamInputNativeWarningShown = true
      showSteamInputWarningDialog(
        confirmDialogRef,
        t,
        'steam_input_warning.native_blocked_title',
        'steam_input_warning.native_blocked_message',
      )
    }
    if (state.isSteamBuild) {
      state.updateStatus = 'idle'
      updateCheckStatus.value = 'idle'
      hasUpdate.value = false
    }
    return
  }

  if (msg.type === 'hid_monitor_data') {
    state.hidMonitor.enabled = !!msg.data?.enabled || state.currentView === 'hid-monitor'
    state.hidMonitor.connected = !!msg.data?.connected
    state.hidMonitor.unsupported = !!msg.data?.unsupported
    state.hidMonitor.error = msg.data?.error || ''
    state.hidMonitor.snapshot = msg.data || null
    state.hidMonitor.lastUpdated = Date.now()
    if (!msg.data?.connected) {
      state.hidMonitor.probeResult = null
    }
    return
  }

  if (msg.type === 'hid_monitor_probe_result') {
    state.hidMonitor.probeResult = msg.data || null
    state.hidMonitor.lastUpdated = Date.now()
    return
  }

  if (msg.type === 'tool_windows_changed') {
    state.openToolIds = Array.isArray(msg.openToolIds) ? [...msg.openToolIds] : []
    return
  }

  if (msg.type !== 'gamepad_data') return

  if (msg.connected === false) {
    handleButtonDetectionDisconnect()
    resetPendingState()
    if (state.connected) {
      addLogEntry(t('status.disconnected'), msg, t)
    }
    state.connected = false
    state.deviceName = t('status.no_device')
    state.customName = ''
    state.profileName = ''
    state.layoutType = 'xbox'
    state.hasAdaptiveTriggers = false
    state.hasMotion = false
    state.hidActive = false
    state.xinputActive = false
    state.dinputActive = false
    state.gameInputActive = false
    state.dataSource = ''
    state.triggerAssisted = false
    state.triggerCombinedAxis = false
    state.reportRate = 0
    state.latency = 0
    state.jitter = 0
    state.buttons = 0
    state.triggerL = 0
    state.triggerR = 0
    // 命中表在 resetTracking 里清零；卡片上的派生值要一起归零，否则断连后会留在旧数字上
    state.triggerStepL = 0
    state.triggerStepR = 0
    state.debugAxes = []
    state.touchpad = []
    state.batteryPercent = -1
    state.batteryCharging = false
    leftStickBatch.value = []
    rightStickBatch.value = []
    state.gamepadDataTick++
    resetTracking()
    if (isOverlayMode || isStickWaveOverlayMode || isStickStepOverlayMode) {
      overlayResetSignal.value++
      setOverlayLastDeviceName('')
    }
    return
  }

  frontendAchievementBridge.processGamepadData(msg)
  processButtonDetectionMessage(msg, state.selectedDeviceId)
  addLogEntry(t('status.connected') + msg.deviceName, msg, t)
  queueGamepadData(msg)
  scheduleGamepadRaf()
}
