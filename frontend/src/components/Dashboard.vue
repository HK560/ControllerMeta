<template>
  <div class="dashboard">
    <div class="flex items-center justify-between mb-3 h-4">
      <h4 class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary)">
        {{ $t('dashboard.device_info') }}
      </h4>
      <!-- DS Battery Indicator (No border, no background) -->
      <div v-if="showBattery" class="flex items-center gap-1.5 text-xs cs-mono select-none" :title="batteryTooltip">
        <BatteryCharging v-if="state.batteryCharging" class="h-3.5 w-3.5 shrink-0 text-(--cs-accent-green)" />
        <BatteryFull v-else-if="state.batteryPercent > 75" class="h-3.5 w-3.5 shrink-0 text-(--cs-accent-blue)" />
        <BatteryMedium v-else-if="state.batteryPercent > 20" class="h-3.5 w-3.5 shrink-0 text-(--cs-accent-blue)" />
        <BatteryLow v-else class="h-3.5 w-3.5 shrink-0 text-(--cs-accent-red)" />
        <span class="text-xs font-semibold leading-none" :class="state.batteryCharging ? 'text-(--cs-accent-green)' : (state.batteryPercent <= 15 ? 'text-(--cs-accent-red)' : 'text-(--cs-text-primary)')">
          {{ state.batteryPercent }}%
        </span>
      </div>
    </div>

    <div class="space-y-2">
      <!-- Device Name -->
      <div class="p-2 rounded-lg bg-(--cs-bg-primary)/60">
        <div class="text-[10px] text-(--cs-text-secondary) uppercase">{{ $t('dashboard.device') }}</div>
        <div class="text-sm font-semibold truncate">{{ deviceName || $t('status.no_device') }}</div>
      </div>

      <!-- Stats Grid -->
      <div class="relative">
        <div class="grid grid-cols-2 gap-2">
        <!-- 1. Report Rate -->
        <div class="p-2 rounded-lg bg-(--cs-bg-primary)/60 group relative cursor-help">
          <div class="text-[10px] text-(--cs-text-secondary) uppercase flex items-center gap-1">
            <Activity class="h-3 w-3" />
            {{ $t('dashboard.report_rate') }}
          </div>
          <div class="cs-mono text-lg font-bold text-(--cs-accent-blue)">
            {{ reportRate.toFixed(2) }}
            <span class="text-[10px] text-(--cs-text-secondary)">Hz</span>
          </div>
          <div
            class="absolute left-1/2 bottom-full mb-2 -translate-x-1/2 px-3 py-2 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-pre-line text-center pointer-events-none z-20 border border-(--cs-border) shadow-lg cs-mono w-max max-w-xs">
            {{ $t('dashboard.report_tooltip', {
              max: maxReportRate === Number.MAX_VALUE ? '0.0' :
                maxReportRate.toFixed(2), min: minReportRate === Number.MAX_VALUE ? '0.0' : minReportRate.toFixed(2)
            })
            }}
          </div>
        </div>

        <!-- 2. Latency -->
        <div class="p-2 rounded-lg bg-(--cs-bg-primary)/60 group relative cursor-help">
          <div class="text-[10px] text-(--cs-text-secondary) uppercase flex items-center gap-1">
            <Clock class="h-3 w-3" />
            {{ $t('dashboard.latency') }}
          </div>
          <div class="cs-mono text-lg font-bold text-(--cs-accent-green)">
            {{ latency.toFixed(3) }}
            <span class="text-[10px] text-(--cs-text-secondary)">ms</span>
          </div>
          <div
            class="absolute left-1/2 bottom-full mb-2 -translate-x-1/2 px-3 py-2 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-pre-line text-center pointer-events-none z-20 border border-(--cs-border) shadow-lg cs-mono w-max max-w-xs">
            {{ $t('dashboard.latency_tooltip', {
              max: maxLatency === Number.MAX_VALUE ? '0.0' :
                maxLatency.toFixed(3), min: minLatency === Number.MAX_VALUE ? '0.0' : minLatency.toFixed(3)
            })
            }}
          </div>
        </div>

        <!-- 3. Jitter -->
        <div class="p-2 rounded-lg bg-(--cs-bg-primary)/60 group relative cursor-help">
          <div class="text-[10px] text-(--cs-text-secondary) uppercase flex items-center gap-1">
            <Zap class="h-3 w-3" />
            {{ $t('dashboard.jitter') }}
          </div>
          <div class="cs-mono text-lg font-bold text-(--cs-accent-purple)">
            {{ jitter.toFixed(3) }}
            <span class="text-[10px] text-(--cs-text-secondary)">ms</span>
          </div>
          <div
            class="absolute left-1/2 bottom-full mb-2 -translate-x-1/2 px-3 py-2 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-xs rounded opacity-0 group-hover:opacity-100 transition-opacity whitespace-pre-line text-center pointer-events-none z-20 border border-(--cs-border) shadow-lg cs-mono w-max max-w-xs">
            {{ $t('dashboard.jitter_tooltip', {
              max: maxJitter === Number.MAX_VALUE ? '0.0' :
                maxJitter.toFixed(3), min: minJitter === Number.MAX_VALUE ? '0.0' : minJitter.toFixed(3)
            })
            }}
          </div>
        </div>

        <!-- 4. Samples -->
        <div class="p-2 rounded-lg bg-(--cs-bg-primary)/60">
          <div class="text-[10px] text-(--cs-text-secondary) uppercase flex items-center gap-1">
            <Hash class="h-3 w-3" />
            {{ $t('dashboard.samples') }}
          </div>
          <div class="cs-mono text-lg font-bold text-(--cs-text-primary)">
            {{ totalSamples }}
          </div>
        </div>
        </div>
      </div>

      <!-- Limit Selector & Clear -->
      <div class="flex items-center justify-between pt-1">
        <div class="text-[10px] text-(--cs-text-secondary) uppercase">{{ $t('dashboard.sampling_limit') }}</div>
        <div class="text-[10px] cs-mono text-(--cs-accent-blue)">{{ limit }} pts</div>
      </div>
      <div class="flex items-center gap-1.5">
        <RubberSegment
          :items="samplingLimitOptions"
          :model-value="limit"
          size="sm"
          full-width
          class="flex-1"
          @change="(val) => $emit('update:limit', Number(val))"
        />
        <CsTooltip :text="$t('dashboard.clear_history')">
          <button
            data-gp-focusable
            type="button"
            :aria-label="$t('dashboard.clear_history')"
            @click="$emit('clearHistory')"
            class="h-8 w-8 rounded-lg border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/10 text-(--cs-accent-red) hover:bg-(--cs-accent-red)/20 transition-colors flex items-center justify-center cursor-pointer shrink-0"
          >
            <Trash2 class="h-4 w-4" />
          </button>
        </CsTooltip>
      </div>


    </div>
  </div>
</template>

<script setup>
import { ref, computed, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { Activity, Clock, Zap, Hash, Trash2, BatteryCharging, BatteryFull, BatteryMedium, BatteryLow } from 'lucide-vue-next'
import CsTooltip from './CsTooltip.vue'
import RubberSegment from './RubberSegment.vue'
import { state } from '../composables/useAppState'
import { shouldShowBatteryIndicator, formatBatteryTooltip } from '../utils/batteryPresentation'

const samplingLimitOptions = [1000, 2500, 5000, 10000]

const props = defineProps({
  connected: { type: Boolean, default: false },
  deviceName: { type: String, default: '' },
  reportRate: { type: Number, default: 0 },
  latency: { type: Number, default: 0 },
  jitter: { type: Number, default: 0 },
  hasRecentGamepadData: { type: Boolean, default: false },
  hasSeenGamepadData: { type: Boolean, default: false },
  totalSamples: { type: Number, default: 0 },
  limit: { type: Number, default: 2500 },
  latencyBuf: Object,
  latencyBufTick: Number,
  isRecording: { type: Boolean, default: false }
})
const emit = defineEmits(['update:limit', 'clearHistory'])
const { t } = useI18n()

const showBattery = computed(() => {
  return shouldShowBatteryIndicator({
    connected: props.connected,
    batteryPercent: state.batteryPercent,
    batteryCharging: state.batteryCharging,
    layoutType: state.layoutType,
    deviceName: props.deviceName || state.deviceName,
    profileName: state.profileName
  })
})

const batteryTooltip = computed(() => {
  return formatBatteryTooltip(state.batteryPercent, state.batteryCharging, t)
})

// 统计数据的最值记录（Session 级别）
const maxReportRate = ref(0)
const minReportRate = ref(Number.MAX_VALUE)
const maxLatency = ref(0)
const minLatency = ref(Number.MAX_VALUE)
const maxJitter = ref(0)
const minJitter = ref(Number.MAX_VALUE)

// 重置所有统计最值
function resetStats() {
  maxReportRate.value = 0
  minReportRate.value = Number.MAX_VALUE
  maxLatency.value = 0
  minLatency.value = Number.MAX_VALUE
  maxJitter.value = 0
  minJitter.value = Number.MAX_VALUE
}

// 处理手动清空历史记录请求
function handleClearHistory() {
  resetStats()
  emit('clearHistory')
}

// 监听连接状态，断开连接时自动重置统计数据
watch(() => props.connected, (newVal) => {
  if (!newVal) resetStats()
})

// 监听回报率变化，更新最大/最小值
watch(() => props.reportRate, (val) => {
  if (props.connected && val > 0) {
    if (val > maxReportRate.value) maxReportRate.value = val;
    if (val < minReportRate.value) minReportRate.value = val;
  }
})

// 监听延迟变化，更新最大/最小值
watch(() => props.latency, (val) => {
  if (props.connected && val > 0) {
    if (val > maxLatency.value) maxLatency.value = val;
    if (val < minLatency.value) minLatency.value = val;
  }
})

// 监听抖动变化，更新最大/最小值
watch(() => props.jitter, (val) => {
  if (props.connected && props.reportRate > 0) {
    if (val > maxJitter.value) maxJitter.value = val;
    if (val < minJitter.value) minJitter.value = val;
  }
})
</script>
