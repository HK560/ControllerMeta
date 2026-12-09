import { watch } from 'vue'
import { isWebView2, ipcSend } from '../utils/themeManager'
import { state, hasUpdate, updateCheckStatus } from './useAppState'
import { resolveOverlayRuntimeContext } from '../utils/overlayContext'

// Whether the page is loaded from an overlay context
export const inIframe = window !== window.parent
const overlayRuntimeContext = resolveOverlayRuntimeContext({
  href: window.location.href,
  hasWebView2: isWebView2(),
  inIframe,
})

export const isOverlayServerClient = overlayRuntimeContext.isOverlayServerClient
export const isDesktopOverlayHost = overlayRuntimeContext.isDesktopOverlayHost
export const desktopOverlayId = overlayRuntimeContext.desktopOverlayId
export const initialDesktopOverlayEditMode = overlayRuntimeContext.initialDesktopOverlayEditMode
export const isOverlayMode = overlayRuntimeContext.isOverlayMode
export const isGamepadOverlayMode = overlayRuntimeContext.isGamepadOverlayMode
export const isMotionOverlayMode = overlayRuntimeContext.isMotionOverlayMode
export const isStatsOverlayMode = overlayRuntimeContext.isStatsOverlayMode
export const isGyroOverlayMode = overlayRuntimeContext.isGyroOverlayMode
export const isButtonOverlayMode = overlayRuntimeContext.isButtonOverlayMode
export const isStickWaveOverlayMode = overlayRuntimeContext.isStickWaveOverlayMode
export const isStickStepOverlayMode = overlayRuntimeContext.isStickStepOverlayMode

export function loadInitialSettings() {
  if (!isOverlayServerClient) {
    try {
      const savedAutoReset = localStorage.getItem('cs_motion_autoreset')
      if (savedAutoReset !== null) state.motionSettings.autoResetEnabled = savedAutoReset === 'true'
      
      const savedThreshold = localStorage.getItem('cs_motion_autoreset_threshold')
      if (savedThreshold !== null) state.motionSettings.autoResetThreshold = parseFloat(savedThreshold) || 0.02

      const savedTime = localStorage.getItem('cs_motion_autoreset_time')
      if (savedTime !== null) state.motionSettings.autoResetTimeMs = parseInt(savedTime) || 1500
      
      const savedViewMode = localStorage.getItem('cs_motion_reset_viewmode')
      if (savedViewMode !== null) state.motionSettings.resetViewMode = savedViewMode as any
      
      const savedModel = localStorage.getItem('cs_motion_selected_model')
      if (savedModel !== null) state.motionSettings.selectedModel = savedModel
      
      const savedGamepadNav = localStorage.getItem('cs_enable_gamepad_nav')
      if (savedGamepadNav !== null) state.enableGamepadNav = savedGamepadNav === 'true'
    } catch (e) {
      console.warn('Failed to load motion settings from localStorage', e)
    }
  }
}

export function setupSettingsWatchers() {
  // Persistence for Gamepad Navigation setting
  watch(() => state.enableGamepadNav, (newVal) => {
    localStorage.setItem('cs_enable_gamepad_nav', String(newVal))
  })

  // Sync Motion Settings to Overlay Server and Persistence
  watch(state.motionSettings, (newSettings) => {
    if (isOverlayServerClient) return

    try {
      localStorage.setItem('cs_motion_autoreset', String(newSettings.autoResetEnabled))
      localStorage.setItem('cs_motion_autoreset_threshold', String(newSettings.autoResetThreshold))
      localStorage.setItem('cs_motion_autoreset_time', String(newSettings.autoResetTimeMs))
      localStorage.setItem('cs_motion_reset_viewmode', newSettings.resetViewMode)
      localStorage.setItem('cs_motion_selected_model', newSettings.selectedModel)
    } catch (e) {
      console.error('Failed to save motion settings', e)
    }
    
    if (isWebView2()) {
      ipcSend({
        type: 'update_motion_settings',
        settings: JSON.stringify(newSettings)
      })
    }
  }, { deep: true, immediate: true })

  // Trigger Motion Reset Signal to Backends
  watch(() => state.motionResetSignal, () => {
    if (!isWebView2()) return
    ipcSend({
      type: 'trigger_motion_reset'
    })
  })
}

// Global provide helper for App.vue
export function provideUpdateChecker(provideFn: any) {
  provideFn('updateChecker', {
    hasUpdate,
    updateCheckStatus,
    triggerCheck: () => {
      if (!isWebView2() || updateCheckStatus.value === 'checking' || state.isSteamBuild) return
      updateCheckStatus.value = 'checking'
      state.updateStatus = 'checking'
      ipcSend({ type: 'check_update' })
    }
  })
}
