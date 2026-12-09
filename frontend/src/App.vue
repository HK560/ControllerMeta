<template>
  <!-- 独立工具窗口模式：仅挂载 ToolHostShell，由对应小工具自主接管界面与 IPC -->
  <ToolHostShell v-if="isToolWindowMode" :tool-id="activeToolId" :window-id="activeToolWindowId" />

  <!-- 覆盖层模式：仅在 OBS Browser Source 或桌面浮窗中使用，背景透明 -->
  <DesktopOverlayFrame v-else-if="isOverlayMode || isGamepadOverlayMode || isMotionOverlayMode || isStatsOverlayMode || isGyroOverlayMode || isButtonOverlayMode || isStickWaveOverlayMode || isStickStepOverlayMode"
    :enabled="isDesktopOverlayHost"
    :initial-editing="initialDesktopOverlayEditMode">
    <OverlayView v-if="isOverlayMode" :leftStickBatch="leftStickBatch" :rightStickBatch="rightStickBatch"
      :maxPoints="overlayMaxPoints" :resetSignal="overlayResetSignal" />

    <StickWaveOverlayView v-else-if="isStickWaveOverlayMode" :leftStickBatch="leftStickBatch"
      :rightStickBatch="rightStickBatch" :leftStickX="state.leftStickCurrent.x" :leftStickY="state.leftStickCurrent.y"
      :rightStickX="state.rightStickCurrent.x" :rightStickY="state.rightStickCurrent.y"
      :resetSignal="overlayResetSignal" />

    <StickStepOverlayView v-else-if="isStickStepOverlayMode" :leftStickBatch="leftStickBatch"
      :rightStickBatch="rightStickBatch" :resetSignal="overlayResetSignal" />

    <!-- 完整手柄覆盖层模式：显示按键/扳机/摇杆布局 -->
    <GamepadOverlayView v-else-if="isGamepadOverlayMode" :buttons="state.buttons" :leftStickX="state.leftStickCurrent.x"
      :leftStickY="state.leftStickCurrent.y" :rightStickX="state.rightStickCurrent.x"
      :rightStickY="state.rightStickCurrent.y" :profileName="state.profileName" :triggerL="state.triggerL"
      :triggerR="state.triggerR" :layoutType="state.layoutType" :touchpad="state.touchpad"
      :triggerStopL="state.triggerStopL" :triggerStopR="state.triggerStopR" />

    <MotionOverlayView v-else-if="isMotionOverlayMode" />

    <StatsOverlayView v-else-if="isStatsOverlayMode" />

    <GyroOverlayView v-else-if="isGyroOverlayMode" />

    <ButtonOverlayView v-else-if="isButtonOverlayMode" />
  </DesktopOverlayFrame>

  <template v-else>
    <div class="app-bg-wrapper" aria-hidden="true">
      <div class="app-bg"></div>
    </div>

    <div class="app-root flex flex-col h-full w-full min-w-[900px]"
      style="background-color:var(--cs-bg-primary)">
      <header
        class="app-header h-14 border-b border-(--cs-border) bg-(--cs-bg-card) flex items-center justify-between px-8 shrink-0 z-30">
        <div class="flex items-center gap-3">
          <div
            class="flex items-center gap-2.5 cursor-pointer select-none"
            @click="openUrl('https://www.controllermeta.com/')"
            title="https://www.controllermeta.com/">
            <img :src="appIcon" alt="Logo" class="h-10 w-10 object-contain" />
            <div class="text-lg font-black tracking-tight">
              <span class="text-(--cs-accent-blue)">Controller</span><span class="text-(--cs-text-primary)">Meta</span>
            </div>
          </div>
          <div class="hidden md:block h-4 w-px bg-(--cs-border)"></div>
          <span class="text-[10px] text-(--cs-text-secondary) cs-mono">v{{ version }}</span>
          <span v-if="hasUpdate && !state.isSteamBuild" class="w-2 h-2 rounded-full bg-(--cs-accent-red) animate-pulse shrink-0"
            :title="$t('update.new_version_dot')" />

          <div class="hidden md:block h-4 w-px bg-(--cs-border)"></div>
          <span 
            class="text-[10px] text-(--cs-text-secondary) cs-mono cursor-pointer hover:text-(--cs-accent-blue) transition-colors"
            @click="openUrl('https://www.elbadaernu.com')">
            Developed by HK560
          </span>
        </div>

        <div data-guide="header-status" class="flex items-center gap-3 justify-end">
          <!-- Device Info & Selector -->
          <div class="flex items-center gap-2 shrink-0">
            <span class="inline-block w-2 h-2 rounded-full animate-pulse"
              :class="state.connected ? 'bg-(--cs-accent-green)' : 'bg-(--cs-accent-red)'"></span>
            <DeviceSelector v-if="state.devices.length > 0" :devices="state.devices"
              :selected-id="state.selectedDeviceId"
              :blocked-count="state.blockedDeviceCount"
              @select="handleSelectDevice"
              @refresh="handleForceResetDevices"
              @manage-filter="handleOpenDeviceFilter()" />
            <span v-else class="text-xs text-(--cs-text-secondary) mr-1 truncate">
              {{ state.connected ? state.deviceName : $t('status.no_device') }}
            </span>
            <CsTooltip
              v-if="state.blockedDeviceCount > 0 && state.devices.length === 0"
              :text="$t('device_filter.blocked_count_tooltip', { count: state.blockedDeviceCount })"
              position="bottom"
            >
              <button
                type="button"
                data-gp-focusable
                class="inline-flex items-center gap-1 rounded-full border border-(--cs-accent-red)/35 bg-(--cs-accent-red)/12 px-2 py-0.5 text-[10px] font-semibold text-(--cs-accent-red) hover:bg-(--cs-accent-red)/20 transition-colors cursor-pointer cs-mono"
                @click="handleOpenDeviceFilter()"
              >
                <ShieldBan class="h-3 w-3 shrink-0" />
                {{ $t('device_filter.blocked_count_pill', { count: state.blockedDeviceCount }) }}
              </button>
            </CsTooltip>
          </div>

          <!-- Protocol Tags & Actions -->
          <div class="flex items-center gap-1.5 flex-wrap justify-end">
            <span class="text-[10px] cs-mono uppercase px-1.5 py-0.5 rounded border"
              :class="state.hidActive ? 'text-(--cs-accent-blue) border-(--cs-accent-blue)/30 bg-(--cs-accent-blue)/10' : 'bg-(--cs-bg-primary)/50 border-(--cs-border)/40 text-(--cs-text-secondary)/40'">
              HID
            </span>
            <span class="text-[10px] cs-mono uppercase px-1.5 py-0.5 rounded border"
              :class="state.xinputActive ? 'text-(--cs-accent-green) border-(--cs-accent-green)/30 bg-(--cs-accent-green)/10' : 'bg-(--cs-bg-primary)/50 border-(--cs-border)/40 text-(--cs-text-secondary)/40'">
              XInput
            </span>
            <span class="text-[10px] cs-mono uppercase px-1.5 py-0.5 rounded border"
              :class="state.gameInputActive ? 'text-(--cs-accent-orange) border-(--cs-accent-orange)/30 bg-(--cs-accent-orange)/10' : 'bg-(--cs-bg-primary)/50 border-(--cs-border)/40 text-(--cs-text-secondary)/40'">
              GInput
            </span>
            <!-- Steam Input Badge（仅 CM_STEAM_BUILD 构建且 Steam 可用时显示）-->
            <span v-if="state.steamAvailable"
              class="text-[10px] cs-mono uppercase px-1.5 py-0.5 rounded border"
              :class="state.steamInputType
                ? 'text-(--cs-accent-purple) border-(--cs-accent-purple)/30 bg-(--cs-accent-purple)/10'
                : 'bg-(--cs-bg-primary)/50 border-(--cs-border)/40 text-(--cs-text-secondary)/40'">
              SInput
            </span>
            <button data-gp-focusable v-if="!state.connected" @click="startMockMode"
              class="ml-1 px-3 py-1 text-[10px] rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) border border-(--cs-accent-blue)/30 hover:bg-(--cs-accent-blue)/30 transition-colors">
              {{ $t('dashboard.demo') }}
            </button>
            <button data-gp-focusable v-if="state.isMockMode" @click="stopMockMode"
              class="ml-1 px-3 py-1 text-[10px] rounded bg-(--cs-accent-red)/20 text-(--cs-accent-red) border border-(--cs-accent-red)/30 hover:bg-(--cs-accent-red)/30 transition-colors">
              {{ $t('dashboard.stop_demo') }}
            </button>
          </div>
        </div>
      </header>

      <!-- ─── Workspace (Sidebar + Main Content) ─────────────────── -->
      <div class="flex-1 flex min-h-0">
        <!-- ─── Side Navigation ────────────────────────────────────── -->
        <nav data-gp-zone="sidebar" data-guide="sidebar"
          class="app-nav w-16 flex flex-col items-center py-3 border-r border-(--cs-border) bg-(--cs-bg-card) shrink-0 z-10">
          <!-- Scrollable Nav Items Wrapper -->
          <div class="relative flex-1 w-full min-h-0 flex flex-col">
            <!-- 顶部未完全显示时的渐变阴影与向上箭头指示 -->
            <div
              class="pointer-events-none absolute top-0 left-0 right-0 h-7 z-10 flex items-start justify-center pt-0.5 bg-gradient-to-b from-(--cs-bg-card) via-(--cs-bg-card)/85 to-transparent transition-opacity duration-150"
              :class="canScrollNavUp ? 'opacity-100' : 'opacity-0'">
              <button
                type="button"
                tabindex="-1"
                aria-label="Scroll navigation up"
                @click="scrollNavBy(-120)"
                class="flex items-center justify-center w-6 h-4 rounded-full text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover)/80 transition-colors"
                :class="canScrollNavUp ? 'pointer-events-auto cursor-pointer' : 'pointer-events-none'">
                <ChevronUp class="h-3.5 w-3.5" />
              </button>
            </div>

            <!-- Nav Items -->
            <div
              ref="navScrollRef"
              @scroll="updateNavScrollIndicators"
              class="flex-1 w-full flex flex-col items-center gap-4 overflow-y-auto min-h-0 py-1 scrollbar-none">
              <!-- Dashboard (Active) -->
              <button data-gp-focusable @click="state.currentView = 'dashboard'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'dashboard' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <LayoutDashboard class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.dashboard') }}</span>
              </button>

              <!-- Latency -->
              <button data-gp-focusable @click="state.currentView = 'latency'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'latency' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <Activity class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.latency') }}</span>
              </button>

              <!-- Tests -->
              <button data-gp-focusable @click="state.currentView = 'tests'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'tests' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <Target class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('tests.nav_title') }}</span>
              </button>

              <!-- Button Detection -->
              <button data-gp-focusable @click="state.currentView = 'button-detection'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'button-detection' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <ButtonDetectionIcon class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.button_detection') }}</span>
              </button>

              <!-- Motion Sensors -->
              <button data-gp-focusable @click="state.currentView = 'motion'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'motion' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <Navigation class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.motion') }}</span>
              </button>

              <!-- Logs / Debug -->
              <button data-gp-focusable @click="state.currentView = 'logs'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'logs' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <FileCode2 class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.logs') }}</span>
              </button>

              <button data-gp-focusable @click="state.currentView = 'curve-tool'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'curve-tool' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <PenTool class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.curve_tool') }}</span>
              </button>

              <button data-gp-focusable @click="state.currentView = 'obs'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'obs' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <Layers2 class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.overlay') }}</span>
              </button>

              <!-- Other Tools Drawer -->
              <button data-gp-focusable @click="state.currentView = 'tools'"
                class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative shrink-0"
                :class="state.currentView === 'tools' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
                <LayoutGrid class="h-5 w-5" />

                <span
                  class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                    $t('nav.tools') }}</span>
              </button>
            </div>

            <!-- 底部未完全显示时的渐变阴影与向下箭头指示 -->
            <div
              class="pointer-events-none absolute bottom-0 left-0 right-0 h-7 z-10 flex items-end justify-center pb-0.5 bg-gradient-to-t from-(--cs-bg-card) via-(--cs-bg-card)/85 to-transparent transition-opacity duration-150"
              :class="canScrollNavDown ? 'opacity-100' : 'opacity-0'">
              <button
                type="button"
                tabindex="-1"
                aria-label="Scroll navigation down"
                @click="scrollNavBy(120)"
                class="flex items-center justify-center w-6 h-4 rounded-full text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover)/80 transition-colors"
                :class="canScrollNavDown ? 'pointer-events-auto cursor-pointer' : 'pointer-events-none'">
                <ChevronDown class="h-3.5 w-3.5" />
              </button>
            </div>
          </div>

          <div class="mt-auto pt-2 flex flex-col items-center gap-4 shrink-0">
            <!-- Settings -->
            <button data-gp-focusable @click="state.currentView = 'settings'"
              class="p-3 rounded-xl transition-all hover:scale-105 active:scale-95 group relative"
              :class="state.currentView === 'settings' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
              <Settings class="h-5 w-5" />

              <span
                class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                  $t('nav.settings') }}</span>
            </button>

            <!-- Info -->
            <button data-gp-focusable @click="state.currentView = 'info'" class="p-3 rounded-xl transition-all relative group"
              :class="state.currentView === 'info' ? 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20' : 'text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'">
              <Info class="h-5 w-5" />

              <span
                class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                  $t('nav.info') }}</span>
            </button>

            <!-- Exit -->
            <button data-gp-focusable @click="handleExitApp" class="p-3 rounded-xl transition-all relative group text-(--cs-accent-red) hover:bg-(--cs-accent-red)/10">
              <LogOut class="h-5 w-5" />

              <span
                class="fixed left-[76px] px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-nowrap pointer-events-none z-20 border border-(--cs-border)">{{
                  $t('nav.exit') }}</span>
            </button>
          </div>
        </nav>

        <main data-gp-zone="content" class="app-main flex-1 flex flex-col min-w-0 overflow-y-auto overflow-x-auto p-4 min-h-0">
          <Transition name="view-fade" mode="out-in">
            <DashboardView key="dashboard" ref="dashboardViewRef" v-if="state.currentView === 'dashboard'" :state="state"
              :leftStickBatch="leftStickBatch" :rightStickBatch="rightStickBatch" :mockProfileId="mockProfileId"
              :rumbleGripEnabled="rumbleGripEnabled" :rumbleTriggerEnabled="rumbleTriggerEnabled"
              :isActive="state.currentView === 'dashboard'" @startTest="handleStartTest" @rumble="handleRumble"
              @toggleLinkage="handleToggleLinkage" @setRumbleChannels="handleSetRumbleChannels"
              @clearHistory="handleClearHistory" @mockProfileSelect="handleMockProfileSelect" />

            <ButtonDetectionView key="button-detection" v-else-if="state.currentView === 'button-detection'" :state="state" />

            <LogsView key="logs" v-else-if="state.currentView === 'logs'" :history="state.logHistory" @clear="state.logHistory = []" />

            <ResolutionTestView key="tests" v-else-if="state.currentView === 'tests'" :state="state"
              :isActive="state.currentView === 'tests'" :leftStickBatch="leftStickBatch"
              :rightStickBatch="rightStickBatch" />

            <CurveToolView key="curve-tool" v-else-if="state.currentView === 'curve-tool'" />

            <LatencyView key="latency" v-else-if="state.currentView === 'latency'" :state="state"
              :isActive="state.currentView === 'latency'" />

            <MotionView key="motion" ref="motionViewRef" v-else-if="state.currentView === 'motion'" :state="state"
              :isActive="state.currentView === 'motion'" />

            <InfoView key="info" v-else-if="state.currentView === 'info'" :logs="state.backendLogs" />

            <SettingsView key="settings" v-else-if="state.currentView === 'settings'" />

            <ObsSettingsView key="obs" v-else-if="state.currentView === 'obs'" />

            <ToolsDrawerView key="tools" v-else-if="state.currentView === 'tools'" />
          </Transition>
        </main>
      </div>
    </div>
    <ToastNotification ref="toastRef" />
    <ConfirmDialog ref="confirmDialogRef" />
    <DeviceCustomDialog ref="deviceCustomDialogRef" />
    <UpdateDialog ref="updateDialogRef" />
  </template><!-- end v-else normal app -->
</template>

<script setup lang="ts">
import { ref, reactive, computed, onMounted, onUnmounted, watch, provide, inject, markRaw, nextTick } from 'vue'
import type { ComponentPublicInstance } from 'vue'
import { useI18n } from 'vue-i18n'
const { locale, t } = useI18n()

import type { AppState, BackendMessage, GamepadDataPayload, IMUDataPayload, StickPoint, DebugAxis, DeviceInfo, UISyncData } from '@/types/ipc'
import { loadTheme, applyTheme, useTheme, saveTheme, ipcSend, isWebView2, applySyncData } from './utils/themeManager'

import { state, hasUpdate, updateCheckStatus, leftStickBatch, rightStickBatch, mockProfileId, overlayMaxPoints, overlayResetSignal, clearLatencyHistoryState, resetInputStateForDeviceChange, resetTriggerUnique } from './composables/useAppState'
import { resetTriggerInspectionStats } from './composables/useTriggerInspection'
import { isOverlayMode, isGamepadOverlayMode, isMotionOverlayMode, isStatsOverlayMode, isGyroOverlayMode, isButtonOverlayMode, isStickWaveOverlayMode, isStickStepOverlayMode, isOverlayServerClient, isDesktopOverlayHost, initialDesktopOverlayEditMode, loadInitialSettings, setupSettingsWatchers, provideUpdateChecker } from './composables/useSettings'
import { loadSavedManualLayout } from './utils/visualizerLayout'
import { handleBackendMessage } from './composables/useIPC'
import { useDisplayMetrics } from './composables/useDisplayMetrics'

import DashboardView from './views/DashboardView.vue'
import OverlayView from './views/OverlayView.vue'
import GamepadOverlayView from './views/GamepadOverlayView.vue'
import MotionOverlayView from './views/MotionOverlayView.vue'
import StatsOverlayView from './views/StatsOverlayView.vue'
import GyroOverlayView from './views/GyroOverlayView.vue'
import ButtonOverlayView from './views/ButtonOverlayView.vue'
import StickWaveOverlayView from './views/StickWaveOverlayView.vue'
import StickStepOverlayView from './views/StickStepOverlayView.vue'
import DesktopOverlayFrame from './components/DesktopOverlayFrame.vue'

const dashboardViewRef = ref<ComponentPublicInstance | null>(null)

// ─── 侧边栏滚动指示状态 ─────────────────────────────────────────────────
const navScrollRef = ref<HTMLElement | null>(null)
const canScrollNavUp = ref(false)
const canScrollNavDown = ref(false)
let navResizeObserver: ResizeObserver | null = null

const updateNavScrollIndicators = () => {
  const el = navScrollRef.value
  if (!el) {
    canScrollNavUp.value = false
    canScrollNavDown.value = false
    return
  }
  const threshold = 2
  canScrollNavUp.value = el.scrollTop > threshold
  canScrollNavDown.value = el.scrollTop + el.clientHeight < el.scrollHeight - threshold
}

const scrollNavBy = (delta: number) => {
  const el = navScrollRef.value
  if (!el) return
  el.scrollBy({ top: delta, behavior: 'smooth' })
}

import LogsView from './views/LogsView.vue'
import InfoView from './views/InfoView.vue'
import SettingsView from './views/SettingsView.vue'
import ObsSettingsView from './views/ObsSettingsView.vue'
import ToolsDrawerView from './views/ToolsDrawerView.vue'
import ToolHostShell from './tools/ToolHostShell.vue'
import ResolutionTestView from './views/ResolutionTestView.vue'
import CurveToolView from './views/CurveToolView.vue'
import LatencyView from './views/LatencyView.vue'
import MotionView from './views/MotionView.vue'
import ButtonDetectionView from './views/ButtonDetectionView.vue'
import ButtonDetectionIcon from './components/ButtonDetectionIcon.vue'
import HidMonitorView from './views/HidMonitorView.vue'
import ToastNotification from './components/ToastNotification.vue'
import ConfirmDialog from './components/ConfirmDialog.vue'
import DeviceCustomDialog from './components/DeviceCustomDialog.vue'
import UpdateDialog from './components/UpdateDialog.vue'
import DeviceSelector from './components/DeviceSelector.vue'
import CsTooltip from './components/CsTooltip.vue'
import { useGamepadNav } from './utils/useGamepadNav'
import { isButtonDetectionRecording } from './composables/useButtonDetection'
import { LayoutDashboard, LayoutGrid, Activity, Target, PenTool, FileCode2, Settings, Info, Navigation, Layers2, LogOut, ScanSearch, ListChecks, ChevronUp, ChevronDown, ShieldBan } from 'lucide-vue-next'
import appIcon from './assets/images/ControllerMeta.png'
import { useGuide } from './composables/useGuide'

const toastRef = ref<any>(null)
const motionViewRef = ref<any>(null)
provide('toast', { show: (msg: string, type: string, dur: number) => toastRef.value?.show(msg, type, dur) })
const { displayMetricsState } = useDisplayMetrics()

const confirmDialogRef = ref<any>(null)
provide('confirm', { show: (opts: any) => confirmDialogRef.value?.show(opts) })

const deviceCustomDialogRef = ref<any>(null)
provide('deviceCustom', { show: (opts: any) => deviceCustomDialogRef.value?.show(opts) })

const updateDialogRef = ref<any>(null)
provideUpdateChecker(provide)

declare const __APP_VERSION__: string;
const version = __APP_VERSION__

import { initScaleManager } from './utils/scaleManager'
import { MockManager } from './utils/MockManager'
import { getDeviceFeatures, filterRumbleFrame } from './utils/deviceFeatures'
const mockManager = new MockManager()
const rumbleGripEnabled = ref(true)
const rumbleTriggerEnabled = ref(true)
// 会话更新时必须同步取消动画，避免下一帧给自动切换后的设备续播。
watch(() => state.rumbleSession, () => {
  handleResetRumble()
  state.vibrationLeft = 0
  state.vibrationRight = 0
}, { flush: 'sync' })
// ─── Vue Context Providers ───
provide('globalState', state)

const { baseTheme, bgFit, bgBrightness, bgBlur, glassEnabled, glassOpacity, glassBlur } = useTheme()

// ─── Gamepad UI Navigation ────────────────────────────────────────────────────
// D-pad Up/Down = sidebar focus, A = confirm, B = back. Works with all gamepad
// protocols (HID/XInput/DInput/Steam Input) via the unified state.buttons bitmask.
const isAnyOverlay = isOverlayMode || isGamepadOverlayMode || isMotionOverlayMode || isStatsOverlayMode || isGyroOverlayMode || isButtonOverlayMode || isStickWaveOverlayMode || isStickStepOverlayMode
const guideController = useGuide({
  t,
  locale,
  getCurrentView: () => state.currentView,
  setCurrentView: (view: string) => { state.currentView = view },
  isOverlay: isAnyOverlay
})
provide('guideController', guideController)
const gamepadNav = !isAnyOverlay ? useGamepadNav(
  () => state.buttons,
  {
    getCurrentView: () => state.currentView,
    setCurrentView: (v: string) => { state.currentView = v },
    defaultView: 'dashboard',
    isDisabled: () => !state.connected
      || !state.enableGamepadNav
      || (state.currentView === 'button-detection' && isButtonDetectionRecording()),
    getStickY: () => -state.leftStickCurrent.y, // Invert: stick up (positive Y) → scroll up (negative)
    getStick: () => ({ x: state.leftStickCurrent.x, y: state.leftStickCurrent.y }),
    onExit: () => { handleExitApp() },
    t: t
  }
) : null
provide('gamepadNav', gamepadNav)

const handleExitApp = async () => {
  if (confirmDialogRef.value) {
    const ok = await confirmDialogRef.value.show({
      title: t('nav.exit'),
      message: t('dialog.confirm_exit_app') || '确定要退出程序吗?',
      confirmText: t('dialog.confirm'),
      cancelText: t('dialog.cancel'),
    })

    if (ok) {
      if ((window as any).chrome?.webview) {
        (window as any).chrome.webview.postMessage(JSON.stringify({ type: 'exit_app' }))
      } else {
        window.close()
      }
    }
  }
}

watch(() => state.maxSamples, (newLimit) => {
  if (state.logHistory.length > newLimit) {
    state.logHistory = state.logHistory.slice(-newLimit)
  }
  // 同步至覆盖层服务器，使 OBS Browser Source 使用相同的缓冲区大小
  if ((window as any).chrome?.webview) {
    (window as any).chrome.webview.postMessage(JSON.stringify({ type: 'update_overlay_settings', maxPoints: newLimit }))
  }
})

watch(() => state.currentView, (view) => {
  if (!(window as any).chrome?.webview) return
  const enabled = view === 'hid-monitor'
  ;(window as any).chrome.webview.postMessage(JSON.stringify({
    type: 'set_hid_monitor_enabled',
    enabled
  }))
  state.hidMonitor.enabled = enabled
  if (enabled) {
    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'get_hid_monitor_snapshot' }))
  } else {
    state.hidMonitor.connected = false
    state.hidMonitor.unsupported = true
    state.hidMonitor.error = ''
    state.hidMonitor.snapshot = null
    state.hidMonitor.probeResult = null
  }
})

watch(() => displayMetricsState.staleResetNonce, (nonce) => {
  if (nonce <= 0 || isAnyOverlay || !toastRef.value) return
  toastRef.value.show(t('toast.gamepad_data_stale_reset'), 'warn', 3200)
})

let mockInterval: any = null

// WebView2 桥接与消息分发
function setupWebView2Listener() {
  if ((window as any).chrome && (window as any).chrome.webview) {
    (window as any).chrome.webview.addEventListener('message', (event: any) => {
      let msg = event.data;
      if (typeof msg === 'string') {
        try { msg = JSON.parse(msg) } catch (e) { }
      }
      if (state.isMockMode && (msg.type === 'gamepad_data' || msg.type === 'device_list' || msg.type === 'device_detail')) {
        return;
      }
      handleBackendMessage(msg as BackendMessage, t, motionViewRef, toastRef, updateDialogRef, applySyncData, locale, confirmDialogRef)
    })

    // 初始化握手：同步本地存储的设置并告知后端 UI 已就绪
    const autoCheckUpdate = localStorage.getItem('auto-check-update') !== 'false'
    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'set_auto_check_update', enabled: autoCheckUpdate }))

    const minimizeToTray = localStorage.getItem('minimize-to-tray') === 'true'
    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'set_minimize_to_tray', enabled: minimizeToTray }))

    const validPushIntervals = new Set([8, 4, 2, 1, 0])
    const savedPushIntervalRaw = localStorage.getItem('push-interval-ms')
    const parsedPushInterval = parseInt(savedPushIntervalRaw || '8', 10)
    const savedPushInterval = !isNaN(parsedPushInterval) && validPushIntervals.has(parsedPushInterval)
      ? parsedPushInterval
      : 8
    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'set_push_interval', intervalMs: savedPushInterval }))

    const savedReportWindow = parseInt(localStorage.getItem('report-window-samples') || '300', 10)
    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'set_report_window', samples: savedReportWindow }))

    const savedAcquisitionMode = localStorage.getItem('acquisition-mode')
    const acquisitionModeToSet = savedAcquisitionMode === 'wm_input' ? 'wm_input' : 'direct_hid'
    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'set_acquisition_mode', mode: acquisitionModeToSet }))

    ;(window as any).chrome.webview.postMessage(JSON.stringify({
      type: 'set_rumble_channels',
      gripEnabled: rumbleGripEnabled.value,
      triggerEnabled: rumbleTriggerEnabled.value
    }))

    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'frontend_ready' }))

    // 兜底补发：防止后端初始化较慢漏掉首次 Ready 信号
    setTimeout(() => {
      if (state.backendLogs.length === 0) {
        (window as any).chrome.webview.postMessage(JSON.stringify({ type: 'frontend_ready' }))
      }
    }, 1000)

    state.connected = true
    state.deviceName = t('status.waiting_device')
  }
}

let mockAngle = 0

let mockT = 0

function startMockMode() {
  if (state.isMockMode) return

  state.isMockMode = true
  mockManager.setActiveProfile(mockProfileId.value)

  // 发布模拟设备列表，使标题栏 DeviceSelector 显示所有可选设备
  handleBackendMessage(mockManager.getDeviceListMessage() as any, t, motionViewRef, toastRef, updateDialogRef, applySyncData, locale, confirmDialogRef)

  mockInterval = setInterval(() => {
    const messages = mockManager.generateFrames()
    messages.forEach(msg => handleBackendMessage(msg as any, t, motionViewRef, toastRef, updateDialogRef, applySyncData, locale, confirmDialogRef))
  }, 16)
}

function stopMockMode() {
  if (mockInterval) {
    clearInterval(mockInterval as number)
    mockInterval = null
  }
  state.isMockMode = false
  state.devices = []
  state.selectedDeviceId = ''
  window.location.reload()
}

function handleMockProfileSelect(profileId: string) {
  handleSelectDevice(profileId)
}

function handleRumble(data: { left: number; right: number; triggerLeft?: number; triggerRight?: number }) {
  const features = getDeviceFeatures(state)
  data = filterRumbleFrame(data, {
    ...features,
    gripRumble: rumbleGripEnabled.value ? features.gripRumble : false,
    leftTriggerRumble: rumbleTriggerEnabled.value ? features.leftTriggerRumble : false,
    rightTriggerRumble: rumbleTriggerEnabled.value ? features.rightTriggerRumble : false
  })
  // Send to C++ backend via WebView2
  if (window.chrome && window.chrome.webview && state.rumbleSession) {
    const payload: Record<string, number | string> = {
      type: 'rumble',
      rumbleSession: state.rumbleSession,
      left: data.left,
      right: data.right,
    }
    // 可选独立扳机通道（EZVG 四通道震动文件）；缺省时后端保持旧的联动行为。
    if (typeof data.triggerLeft === 'number' && typeof data.triggerRight === 'number') {
      payload.triggerLeft = data.triggerLeft
      payload.triggerRight = data.triggerRight
    }
    window.chrome.webview.postMessage(JSON.stringify(payload))
  }
}

function resetDeviceSessionUiState() {
  resetInputStateForDeviceChange()
  state.rumbleSession = ''
  if (dashboardViewRef.value) (dashboardViewRef.value as any).reset()
  // 立即清零 UI 侧震动状态，无需等待后端下一帧 gamepad_data 到来
  state.vibrationLeft = 0
  state.vibrationRight = 0
  state.hidActive = false
  state.xinputActive = false
  state.gameInputActive = false
  if (dashboardViewRef.value) (dashboardViewRef.value as any).resetRumble()
}

function handleSelectDevice(id: string) {
  if (state.isMockMode) {
    mockManager.setActiveProfile(id)
    state.selectedDeviceId = id
    mockProfileId.value = id
    return
  }
  resetDeviceSessionUiState()

  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'select_device',
      id: id
    }))
  }
}

function handleForceResetDevices() {
  if (state.isMockMode) return
  resetDeviceSessionUiState()

  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'force_reset_devices'
    }))
  }
}

function handleToggleLinkage(enabled: boolean) {
  if (window.chrome && window.chrome.webview && state.rumbleSession) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'trigger_linkage',
      rumbleSession: state.rumbleSession,
      enabled: enabled
    }))
  }
}

function handleSetRumbleChannels(data: { gripEnabled: boolean; triggerEnabled: boolean }) {
  rumbleGripEnabled.value = data.gripEnabled
  rumbleTriggerEnabled.value = data.triggerEnabled

  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_rumble_channels',
      gripEnabled: data.gripEnabled,
      triggerEnabled: data.triggerEnabled
    }))
  }
}

function handleStartTest(_testId: string) {
}

function handleClearHistory() {
  state.logHistory = []
  state.totalSamples = 0
  clearLatencyHistoryState()

  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'clear_latency_history' }))
  }

  // 清空历史时同时重置仪表盘唯一值与分度命中表
  resetTriggerUnique()
  resetTriggerInspectionStats()

  if (dashboardViewRef.value) {
    (dashboardViewRef.value as any).reset()
  }
}

function handleDeviceChange(deviceName: string, data: any) {
  if (window.chrome?.webview) {
    ipcSend({ type: 'device_settings', name: deviceName, ...data })
  }
}

function handleOpenDeviceFilter(targetDeviceId = '') {
  state.deviceFilterFocusTarget = targetDeviceId
  state.deviceFilterFocusNonce += 1
  state.currentView = 'settings'
}

function handleProfileChange(profileId: string) {
  if (window.chrome?.webview) {
    ipcSend({ type: 'set_profile', id: profileId })
  }
}

function handleOverlayAction(data: any) {
   if (window.chrome?.webview) {
    ipcSend({ type: 'overlay_action', ...data })
  }
}

function handleResetPoints(id: string) {
  if (id === 'all' || id === 'left') {
    clearLatencyHistoryState()
  }
  if (dashboardViewRef.value) (dashboardViewRef.value as any).reset()
  
  if (window.chrome?.webview) {
    ipcSend({ type: 'reset_stats' })
  }
}

function handleResetRumble() {
  if (dashboardViewRef.value) (dashboardViewRef.value as any).resetRumble()
}

function toggleSteamInput(enabled: boolean) {
  if (window.chrome?.webview) {
    ipcSend({ type: 'set_steam_input', enabled })
  }
}

function handleSetDataSource(source: string) {
  if (window.chrome?.webview) {
    ipcSend({ type: 'set_device_data_source', source })
  }
}

function handleVibrationTest(testId: string) {
  if (window.chrome?.webview) {
    ipcSend({ type: 'vibration_test', id: testId })
  }
}

function handleThemeChange() {
  saveTheme()
  applyTheme()
}


function openUrl(url: string) {
  if (window.chrome?.webview) {
    ipcSend({ type: 'open_url', url })
  } else {
    window.open(url, '_blank')
  }
}

const toolUrlParams = new URLSearchParams(window.location.search)
const isToolWindowMode = toolUrlParams.get('tool-window') === '1'
const activeToolId = toolUrlParams.get('tool-id') ?? ''
const activeToolWindowId = toolUrlParams.get('window-id') ?? ''

onMounted(() => {
  if (isToolWindowMode) {
    document.body.classList.add('loaded')
    return
  }

  if (isOverlayMode || isGamepadOverlayMode || isMotionOverlayMode || isStatsOverlayMode || isGyroOverlayMode || isButtonOverlayMode || isStickWaveOverlayMode || isStickStepOverlayMode) {
    // 应用覆盖层 CSS 类使 body/html 背景透明，并移除首屏加载遮罩
    document.documentElement.classList.add('overlay-mode')
    document.body.classList.add('overlay-mode')
    document.body.classList.add('loaded')

    // 连接同源 OverlayServer SSE；localStorage 'cm_sse_url' 可供 Vite 开发模式覆写
    const sseUrl = localStorage.getItem('cm_sse_url') || (window.location.origin + '/events')

    // 在 SSE 连接前先获取当前主题和样式，避免短暂显示错误主题
    fetch(window.location.origin + '/theme')
      .then(r => r.json())
      .then(d => {
        if (d.type === 'theme_update') {
          handleBackendMessage(d, t, motionViewRef, toastRef, updateDialogRef, applySyncData, locale, confirmDialogRef)
        }
      })
      .catch(() => { /* ignore — SSE theme_update will arrive shortly */ })

    const eventSource = new EventSource(sseUrl)
    eventSource.onmessage = (event) => {
      try {
        const data = JSON.parse(event.data)
        if (data.type === 'imu_data' || data.type === 'imu_state') {
          window.dispatchEvent(new CustomEvent('imu_data', { detail: data }))
          return
        }
        if (data.type === 'motion_settings') {
          window.dispatchEvent(new CustomEvent('motion_settings', { detail: data }))
          try {
            const parsedSettings = data.settings // Already parsed by EventSource JSON.parse(event.data)
            if (parsedSettings) {
              state.motionSettings.autoResetEnabled = parsedSettings.autoResetEnabled
              state.motionSettings.autoResetThreshold = parsedSettings.autoResetThreshold
              state.motionSettings.autoResetTimeMs = parsedSettings.autoResetTimeMs
              state.motionSettings.resetViewMode = parsedSettings.resetViewMode
              state.motionSettings.selectedModel = parsedSettings.selectedModel || 'ps5'
            }
          } catch (e) {
            console.error('Failed to parse SSE motion settings', e)
          }
          return
        }
        if (data.type === 'motion_reset') {
          window.dispatchEvent(new CustomEvent('motion_reset', { detail: data }))
          state.motionResetSignal++
          return
        }
        if (data.type === 'visualizer_layout' && data.layout) {
          window.dispatchEvent(new CustomEvent('visualizer_layout', { detail: data.layout }))
          return
        }
        handleBackendMessage(data, t, motionViewRef, toastRef, updateDialogRef, applySyncData, locale, confirmDialogRef)
      } catch (e) { /* ignore malformed frames */ }
    }
    return  // Skip all normal app setup below
  }

  setupWebView2Listener()
  initScaleManager()

  // 同步外观与采样配置至 OverlayServer
  const syncStyles = () => {
    if (!window.chrome?.webview) return
    const payload = {
      lang: locale.value,
      theme: baseTheme.value,
      glass: glassEnabled.value,
      g_op: glassOpacity.value,
      g_bl: glassBlur.value,
      bg_f: bgFit.value,
      bg_br: bgBrightness.value,
      bg_bl: bgBlur.value,
      metrics_ms: displayMetricsState.refreshMs
    }
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'update_overlay_styles',
      styles: JSON.stringify(payload)
    }))
  }

  watch([locale, baseTheme, bgFit, bgBrightness, bgBlur, glassEnabled, glassOpacity, glassBlur, () => displayMetricsState.refreshMs], syncStyles)

  loadInitialSettings()
  setupSettingsWatchers()

  const savedTheme = localStorage.getItem('user-theme') || 'dark'
  document.documentElement.setAttribute('data-theme', savedTheme)

  // 启动时将当前主题和覆盖层偏好推送到 C++ 后端
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'update_overlay_theme', theme: savedTheme }))
    const overlayEnabled = localStorage.getItem('overlay-enabled') === 'true'
    const savedPort = localStorage.getItem('overlay-port')
    const portParams = savedPort ? { port: parseInt(savedPort, 10) } : {}
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_overlay_server',
      enabled: overlayEnabled,
      ...portParams
    }))
    window.chrome.webview.postMessage(JSON.stringify({ type: 'update_overlay_settings', maxPoints: state.maxSamples }))
    // Push motion settings to overlay server on startup
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'update_motion_settings',
      settings: JSON.stringify(state.motionSettings)
    }))
    // Push saved visualizer layout override to overlay server on startup
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'update_overlay_visualizer_layout',
      layout: loadSavedManualLayout()
    }))
    // Initial style sync
    syncStyles()
  }

  // Initialize custom background / glass theme
  loadTheme()

  // Hide the initial loader after a small delay to ensure CSS transitions are smooth
  setTimeout(() => {
    document.body.classList.add('loaded')
  }, 500)

  nextTick(() => {
    updateNavScrollIndicators()
    if (navScrollRef.value && typeof ResizeObserver !== 'undefined') {
      navResizeObserver = new ResizeObserver(() => {
        updateNavScrollIndicators()
      })
      navResizeObserver.observe(navScrollRef.value)
    }
  })

  window.setTimeout(() => {
    if (guideController.shouldAutoStartGuide()) {
      void guideController.startGuide()
    }
  }, 650)
})

onUnmounted(() => {
  if (navResizeObserver) {
    navResizeObserver.disconnect()
    navResizeObserver = null
  }
  if ((window as any).chrome?.webview) {
    ;(window as any).chrome.webview.postMessage(JSON.stringify({ type: 'set_hid_monitor_enabled', enabled: false }))
  }
  if (mockInterval) {
    clearInterval(mockInterval)
    mockInterval = null
  }
  guideController.cleanupGuide()
})
</script>
