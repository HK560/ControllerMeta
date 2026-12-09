<template>
  <div>
  <div data-guide="dashboard-overview" class="grid grid-cols-2 lg:grid-cols-12 auto-rows-auto gap-3 max-w-[1600px] mx-auto min-w-[800px]">

    <!-- Row 1: Stick Plots + Stats -->
    <div data-guide="dashboard-stick-plot" class="col-span-1 lg:col-span-3 cs-card min-h-[220px]">
      <StickPlot ref="leftStickRef" :label="$t('stick.left_label')" :points="leftStickBatch"
        :maxPoints="state.maxSamples" :isActive="isActive" :resetSignal="stickSourceRevision" @popout="leftPopout = true" />
    </div>
    <div class="col-span-1 lg:col-span-3 cs-card min-h-[220px]">
      <StickPlot ref="rightStickRef" :label="$t('stick.right_label')" :points="rightStickBatch"
        :maxPoints="state.maxSamples" :isActive="isActive" :resetSignal="stickSourceRevision" @popout="rightPopout = true" />
    </div>
    <div data-guide="dashboard-device-info" class="col-span-2 lg:col-span-3 cs-card min-h-[220px]">
      <Dashboard :connected="state.connected" :deviceName="state.deviceName" :reportRate="displayMetricsState.values.reportRate"
        :latency="displayMetricsState.values.latency" :jitter="displayMetricsState.values.jitter" :totalSamples="state.totalSamples" :limit="state.maxSamples"
        :hasRecentGamepadData="displayMetricsState.hasRecentData" :hasSeenGamepadData="displayMetricsState.hasSeenGamepadData"
        :latencyBuf="state.latencyBuf" :latencyBufTick="state.latencyBufTick" :isRecording="state.latencyRecording"
        @update:limit="state.maxSamples = $event" @clearHistory="$emit('clearHistory')" />
    </div>

    <!-- Test Suite (Row 1 Col 4) -->
    <div data-guide="dashboard-device-inspector" class="col-span-2 lg:col-span-3 cs-card min-h-[220px] flex flex-col">

      <!-- <TestSuite @startTest="$emit('startTest', $event)" class="flex-1 overflow-y-auto" /> -->
      <DeviceInspector class="flex-1 min-h-0" />
    </div>

    <!-- Row 2: Visualizer + Triggers + Debug -->
    <div class="col-span-2 lg:col-span-4 cs-card flex items-center justify-center min-h-[160px] relative py-6">
      <div class="absolute top-4 right-4 z-10">
        <PopoutButton @popout="visualizerPopout = true" />
      </div>
      <GamepadVisualizer :buttons="state.buttons" :leftStickX="state.leftStickCurrent.x"
        :leftStickY="state.leftStickCurrent.y" :rightStickX="state.rightStickCurrent.x"
        :rightStickY="state.rightStickCurrent.y" :profileName="state.profileName" :triggerL="state.triggerL"
        :triggerR="state.triggerR" :layoutType="state.layoutType" :touchpad="state.touchpad"
        :triggerStopL="state.triggerStopL" :triggerStopR="state.triggerStopR" />
    </div>
    <div class="col-span-2 lg:col-span-4 cs-card space-y-4 min-h-[160px]">
      <div class="flex items-center justify-between gap-2">
        <span class="text-sm font-bold uppercase tracking-wider text-(--cs-text-secondary)">
          {{ $t('trigger_inspection.card_header') }}
        </span>
        <CsTooltip :text="$t('trigger_inspection.entry_button')" position="left">
          <button
            data-gp-focusable
            data-trigger-inspection-open
            type="button"
            class="p-1 rounded text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer flex items-center justify-center"
            :aria-label="$t('trigger_inspection.entry_button')"
            @click="triggerInspectionPopout = true"
          >
            <Gauge class="h-3.5 w-3.5" />
          </button>
        </CsTooltip>
      </div>

      <div class="relative">
        <div
          class="grid grid-cols-2 gap-3 transition-opacity duration-200"
          :class="showHidTriggerCombinedWarning ? 'opacity-45 select-none' : ''"
        >
          <TriggerBar
            :label="triggerLabels.left"
            :rawValue="state.triggerL"
            :maxValue="255"
            :step="state.triggerStepL"
            barColor="bg-(--cs-accent-blue)"
            @reset-unique="resetTriggerUnique('left')"
          />
          <TriggerBar
            :label="triggerLabels.right"
            :rawValue="state.triggerR"
            :maxValue="255"
            :step="state.triggerStepR"
            barColor="bg-(--cs-accent-red)"
            @reset-unique="resetTriggerUnique('right')"
          />
        </div>

        <Transition name="trigger-overlay-fade">
          <div
            v-if="showHidTriggerCombinedWarning"
            data-hid-trigger-combined-overlay
            role="note"
            class="absolute -inset-1 z-10 rounded-xl bg-(--cs-bg-card)/82 backdrop-blur-[3px] flex flex-col items-center justify-center text-center px-3 py-2 gap-0.5"
          >
            <p class="text-xs font-semibold leading-snug text-(--cs-text-primary)">
              {{ $t('trigger_inspection.hid_combined_warning_title') }}
            </p>
            <p class="text-[11px] leading-snug text-(--cs-text-secondary)">
              <span>{{ $t('trigger_inspection.hid_combined_warning_desc') }}</span>
              <button
                data-gp-focusable
                data-hid-trigger-docs-link
                type="button"
                class="ml-1 font-medium text-(--cs-accent-orange) hover:opacity-80 hover:underline underline-offset-2 transition-opacity cursor-pointer"
                @click="openProtocolsDocs"
              >
                {{ $t('trigger_inspection.hid_combined_warning_link') }}
              </button>
            </p>
          </div>
        </Transition>
      </div>

      <!-- Composite tab switcher when DualSense / DSE is active (Underline tab style) -->
      <div
        v-if="hasAdaptiveTriggers"
        class="flex gap-4 border-b border-(--cs-border) text-[11px] font-bold text-(--cs-text-secondary) shrink-0 mb-2.5"
      >
        <button
          data-gp-focusable
          type="button"
          @click="triggerPanelTab = 'rumble'"
          class="pb-1.5 border-b-2 transition-colors hover:text-(--cs-text-primary) uppercase tracking-wider cursor-pointer -mb-px"
          :class="triggerPanelTab === 'rumble' ? 'border-(--cs-accent-blue) text-(--cs-text-primary)' : 'border-transparent text-(--cs-text-secondary)'"
        >
          {{ $t('adaptive_trigger.tab_rumble') }}
        </button>
        <button
          data-gp-focusable
          type="button"
          @click="triggerPanelTab = 'adaptive'"
          class="pb-1.5 border-b-2 transition-colors hover:text-(--cs-text-primary) uppercase tracking-wider cursor-pointer -mb-px"
          :class="triggerPanelTab === 'adaptive' ? 'border-(--cs-accent-blue) text-(--cs-text-primary)' : 'border-transparent text-(--cs-text-secondary)'"
        >
          {{ $t('adaptive_trigger.tab_adaptive') }}
        </button>
      </div>

      <RumbleControl
        :key="`rumble:${featurePanelKey}`"
        v-if="canRumble"
        v-show="!hasAdaptiveTriggers || triggerPanelTab === 'rumble'"
        ref="rumbleControlRef"
        :currentLeft="state.vibrationLeft"
        :currentRight="state.vibrationRight"
        :gripEnabled="rumbleGripEnabled"
        :triggerEnabled="rumbleTriggerEnabled"
        @rumble="$emit('rumble', $event)"
        @toggleLinkage="$emit('toggleLinkage', $event)"
        @setRumbleChannels="$emit('setRumbleChannels', $event)"
      />
      <div v-else class="space-y-2 py-4" role="status">
        <h4 class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">{{ $t('vibration.title') }}</h4>
        <p class="text-xs leading-relaxed text-(--cs-text-secondary)">{{ $t(`feature_availability.${features.rumbleReason || 'not_reported'}`) }}</p>
      </div>
      <p v-if="!hasAdaptiveTriggers && ['ds5', 'dse'].includes(state.layoutType)"
        class="text-xs leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.adaptive_unavailable') }}</p>

      <AdaptiveTriggerControl
        :key="`adaptive:${featurePanelKey}`"
        v-if="hasAdaptiveTriggers"
        v-show="triggerPanelTab === 'adaptive'"
      />
    </div>

    <!-- Mini Debug Log (Row 2 Col 3 - Bottom Right) -->
    <div class="col-span-2 lg:col-span-4 cs-card min-h-[160px] flex flex-col overflow-hidden">
      <DebugLog :axes="state.debugAxes" class="h-full" />
    </div>

  </div>

  <!-- Floating Panels (Teleported to body) -->
  <FloatingPanel
    :title="$t('stick.left_label')"
    :visible="leftPopout"
    :width="600"
    :height="700"
    @close="leftPopout = false"
  >
    <StickPlot
      :label="$t('stick.left_label')"
      :points="leftStickBatch"
      :maxPoints="state.maxSamples"
      :isActive="leftPopout"
      :resetSignal="stickSourceRevision"
    />
  </FloatingPanel>

  <FloatingPanel
    :title="$t('stick.right_label')"
    :visible="rightPopout"
    :width="600"
    :height="700"
    @close="rightPopout = false"
  >
    <StickPlot
      :label="$t('stick.right_label')"
      :points="rightStickBatch"
      :maxPoints="state.maxSamples"
      :isActive="rightPopout"
      :resetSignal="stickSourceRevision"
    />
  </FloatingPanel>

  <FloatingPanel
    :title="$t('nav.visualizer')"
    :visible="visualizerPopout"
    :width="700"
    :height="450"
    @close="visualizerPopout = false"
  >
    <div class="w-full h-full flex items-center justify-center bg-transparent m-0 p-0 overflow-hidden">
      <GamepadVisualizer
        :buttons="state.buttons"
        :leftStickX="state.leftStickCurrent.x"
        :leftStickY="state.leftStickCurrent.y"
        :rightStickX="state.rightStickCurrent.x"
        :rightStickY="state.rightStickCurrent.y"
        :profileName="state.profileName"
        :triggerL="state.triggerL"
        :triggerR="state.triggerR"
        :layoutType="state.layoutType"
        :touchpad="state.touchpad"
        :triggerStopL="state.triggerStopL"
        :triggerStopR="state.triggerStopR"
        :isPopout="true" />
    </div>
  </FloatingPanel>

  <FloatingPanel
    :title="$t('trigger_inspection.window_title')"
    :visible="triggerInspectionPopout"
    :width="880"
    :height="590"
    @close="triggerInspectionPopout = false"
  >
    <TriggerInspectionPanel />
  </FloatingPanel>
  </div>
</template>

<script setup>
import StickPlot from '../components/StickPlot.vue'
import FloatingPanel from '../components/FloatingPanel.vue'
import PopoutButton from '../components/PopoutButton.vue'
import TriggerBar from '../components/TriggerBar.vue'
import TriggerInspectionPanel from '../components/TriggerInspectionPanel.vue'
import RumbleControl from '../components/RumbleControl.vue'
import AdaptiveTriggerControl from '../components/AdaptiveTriggerControl.vue'
import Dashboard from '../components/Dashboard.vue'
import GamepadVisualizer from '../components/GamepadVisualizer.vue'
// import TestSuite from '../components/TestSuite.vue'
import DeviceInspector from '../components/DeviceInspector.vue'
import DebugLog from '../components/DebugLog.vue'
import CsTooltip from '../components/CsTooltip.vue'
import MockMenu from '../components/MockMenu.vue'
import { Gauge } from 'lucide-vue-next'
import { computed, ref, watch } from 'vue'
import { APP_CONFIG } from '../config'
import { getTriggerToken, resolveControllerLayout } from '../utils/buttonPresentation'
import { shouldShowHidTriggerCombinedWarning } from '../utils/triggerWarning'
import { useDisplayMetrics } from '../composables/useDisplayMetrics'
import { useDeviceFeatures } from '../composables/useDeviceFeatures'
import { resetTriggerUnique } from '../composables/useAppState'

const props = defineProps({
  state: Object,
  leftStickBatch: Array,
  rightStickBatch: Array,
  mockProfileId: String,
  isActive: { type: Boolean, default: true },
  rumbleGripEnabled: { type: Boolean, default: true },
  rumbleTriggerEnabled: { type: Boolean, default: true }
})

const emit = defineEmits(['startTest', 'rumble', 'toggleLinkage', 'setRumbleChannels', 'clearHistory', 'mockProfileSelect'])
const { displayMetricsState } = useDisplayMetrics()
const { features, canRumble } = useDeviceFeatures()
const hasAdaptiveTriggers = computed(() => features.value.adaptiveTriggers &&
  (!props.state?.isMockMode || props.state?.hasAdaptiveTriggers))
const stickSourceRevision = ref(0)
const activeListDevice = computed(() => props.state?.devices?.find(
  device => device.id === props.state.selectedDeviceId
))
const activeDeviceDataSource = computed(() => activeListDevice.value?.dataSource)
const showHidTriggerCombinedWarning = computed(() => shouldShowHidTriggerCombinedWarning({
  connected: props.state?.connected,
  dataSource: activeDeviceDataSource.value || props.state?.dataSource,
  dataSourceLocked: activeListDevice.value?.dataSourceLocked,
  protocol: activeListDevice.value?.protocol,
  protocolLabel: activeListDevice.value?.protocolLabel,
  layoutType: props.state?.layoutType,
  deviceName: props.state?.deviceName,
  profileName: props.state?.profileName,
}))
const activeStickSourceKey = computed(() => `${props.state?.selectedDeviceId ?? ''}\0${activeDeviceDataSource.value ?? ''}`)
const featurePanelKey = computed(() => `${activeStickSourceKey.value}\0${props.state?.rumbleSession ?? ''}`)

// 扳机按键名随布局变化：Nintendo 布局为 ZL / ZR，PlayStation 为 L2 / R2，其余为 LT / RT
const triggerLayout = computed(() => resolveControllerLayout(
  props.state?.layoutType,
  props.state?.profileName,
  props.state?.deviceName,
))
const triggerLabels = computed(() => ({
  left: getTriggerToken('left', triggerLayout.value).label,
  right: getTriggerToken('right', triggerLayout.value).label,
}))

watch(activeStickSourceKey, (source, previousSource) => {
  if (previousSource !== undefined && source !== previousSource) stickSourceRevision.value++
})

// Popout floating panel visibility state
const leftPopout = ref(false)
const rightPopout = ref(false)
const visualizerPopout = ref(false)
const triggerInspectionPopout = ref(false)
const triggerPanelTab = ref('rumble')

// Auto-close popouts when view becomes inactive (user switches tab)
watch(() => props.isActive, (active) => {
  if (!active) {
    leftPopout.value = false
    rightPopout.value = false
    visualizerPopout.value = false
    triggerInspectionPopout.value = false
  }
})

// Reset trigger tab to rumble when device changes or disconnects
watch([featurePanelKey, () => props.state?.connected], () => {
  triggerPanelTab.value = 'rumble'
}, { flush: 'sync' })

const leftStickRef = ref(null)
const rightStickRef = ref(null)
const rumbleControlRef = ref(null)

function openProtocolsDocs() {
  const url = APP_CONFIG.official.protocolsDocsUrl
  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'open_url', url }))
  } else {
    window.open(url, '_blank', 'noopener,noreferrer')
  }
}

function resetVisualizers() {
  if (leftStickRef.value) leftStickRef.value.reset()
  if (rightStickRef.value) rightStickRef.value.reset()
}

defineExpose({
  reset: resetVisualizers,
  resetRumble: () => rumbleControlRef.value?.reset()
})
</script>

<style scoped>
.trigger-overlay-fade-enter-active,
.trigger-overlay-fade-leave-active {
  transition: opacity 0.18s ease, transform 0.18s ease;
}

.trigger-overlay-fade-enter-from,
.trigger-overlay-fade-leave-to {
  opacity: 0;
  transform: translateY(2px);
}
</style>
