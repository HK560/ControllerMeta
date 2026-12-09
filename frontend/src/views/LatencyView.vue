<template>
  <div data-guide="latency-overview" class="h-full flex flex-col gap-4 overflow-hidden">
    <div class="cs-card flex flex-wrap items-center justify-between gap-4 py-4 shrink-0">
      <div class="flex items-center">
        <RubberSegment
          :items="[
            { value: 'legacy', label: $t('latency.algorithm_legacy') },
            { value: 'decent', label: $t('latency.algorithm_decent') }
          ]"
          :model-value="algorithm"
          size="sm"
          class="mr-6"
          @change="(val) => setAlgorithm(val as 'legacy' | 'decent')"
        />

      </div>

      <div class="flex items-center gap-4">

        <div v-if="isRecording" class="flex items-center gap-1.5 ml-1">
          <span class="relative flex h-2 w-2">
            <span
              class="animate-ping absolute inline-flex h-full w-full rounded-full bg-(--cs-accent-red) opacity-75"></span>
            <span class="relative inline-flex rounded-full h-2 w-2 bg-(--cs-accent-red)"></span>
          </span>
          <span class="text-xs font-bold text-(--cs-accent-red) uppercase tracking-tighter">{{
            $t('latency.recording') }}</span>
        </div>
        <div class="flex items-center gap-2 border-l border-(--cs-border) pl-6">
          <button data-gp-focusable @click="toggleRecording"
            class="px-4 py-2 rounded-xl flex items-center gap-2 transition-all font-bold text-xs uppercase tracking-wider"
            :class="isRecording ? 'bg-(--cs-accent-red) text-white shadow-lg shadow-red-900/20' : 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20'">
            <div class="w-2 h-2 rounded-full" :class="isRecording ? 'bg-white animate-pulse' : 'bg-white/50'"></div>
            {{ isRecording ? $t('latency.stop_recording') : $t('latency.start_recording') }}
          </button>
        </div>
        <button data-gp-focusable @click="clearHistory"
          class="px-3 py-1.5 text-xs font-bold uppercase tracking-wider rounded-lg bg-(--cs-bg-primary)/60 border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-primary) hover:text-(--cs-text-primary) transition-colors flex items-center gap-2">
          <RotateCcw class="h-3.5 w-3.5" />
          {{ $t('common.reset') }}
        </button>


      </div>
    </div>

    <p v-if="device && !features.rawLatency" class="px-4 text-xs leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.raw_latency_unavailable') }}</p>
    <!-- Main Content -->
    <div class="flex-1 flex gap-4 min-h-0 overflow-hidden">
      <!-- Chart Area -->
      <div class="flex-1 flex flex-col gap-4 min-h-0">
        <!-- Stats Cards -->
        <div class="grid grid-cols-2 lg:grid-cols-4 gap-4">
          <div class="cs-card p-4 flex flex-col items-center justify-center text-center">
            <div class="text-[10px] uppercase tracking-wider text-(--cs-text-secondary) mb-1">{{
              $t('latency.avg_latency') }}</div>
            <div class="text-3xl font-black tabular-nums leading-none">
              {{ displayMetricsState.values.latency.toFixed(3) }} <span
                class="text-sm font-normal text-(--cs-text-secondary)">{{
                  $t('latency.ms') }}</span>
            </div>
          </div>
          <div class="cs-card p-4 flex flex-col items-center justify-center text-center">
            <div class="text-[10px] uppercase tracking-wider text-(--cs-text-secondary) mb-1">{{ $t('latency.avg_rate')
            }}</div>
            <div class="text-3xl font-black tabular-nums leading-none text-(--cs-accent-blue)">
              {{ displayMetricsState.values.reportRate.toFixed(1) }} <span
                class="text-sm font-normal text-(--cs-text-secondary)">{{ $t('latency.hz') }}</span>
            </div>
          </div>

          <!-- Extended Stats for Decent Mode -->
          <div class="cs-card p-4 flex flex-col items-center justify-center text-center transition-all duration-300"
               :class="algorithm === 'decent' ? 'opacity-100' : 'opacity-30 grayscale pointer-events-none'">
            <div class="text-[10px] uppercase tracking-wider text-(--cs-text-secondary) mb-1 flex items-center gap-1">
              {{ $t('latency.timing_spread') }}
              <CsTooltip :text="$t('latency.timing_spread_hint')">
                <CircleHelp class="h-3 w-3 opacity-50" />
              </CsTooltip>
            </div>
            <div class="text-2xl font-black tabular-nums leading-none" :class="getLatencyColor(currentMad)">
               ±{{ currentMad.toFixed(3) }} <span class="text-xs font-normal text-(--cs-text-secondary)">ms</span>
            </div>
          </div>

          <div class="cs-card p-4 flex flex-col items-center justify-center text-center transition-all duration-300"
               :class="algorithm === 'decent' ? 'opacity-100' : 'opacity-30 grayscale pointer-events-none'">
            <div class="text-[10px] uppercase tracking-wider text-(--cs-text-secondary) mb-1 flex items-center gap-1">
              {{ $t('latency.os_stutter') }}
              <CsTooltip :text="$t('latency.os_stutter_hint')">
                <CircleHelp class="h-3 w-3 opacity-50" />
              </CsTooltip>
            </div>
            <div class="text-2xl font-black tabular-nums leading-none"
                 :class="osStutter.stutterRatio > 0.1 ? 'text-(--cs-accent-red)' : osStutter.stutterRatio > 0.03 ? 'text-(--cs-accent-orange)' : 'text-(--cs-text-primary)'">
              {{ (osStutter.stutterRatio * 100).toFixed(1) }} <span class="text-xs font-normal text-(--cs-text-secondary)">%</span>
            </div>
          </div>
        </div>

        <!-- Latency Chart Area -->
        <div class="flex-1 cs-card relative group gap-3 overflow-hidden flex flex-col">
          <div class="absolute top-6 left-6 z-10 flex items-center gap-3 pointer-events-none">
            <div
              class="text-[10px] font-bold text-(--cs-text-secondary) uppercase bg-(--cs-bg-card)/80 px-2 py-1 rounded border border-(--cs-border) backdrop-blur-md">
              {{ $t('latency.freq_dist') }}
            </div>
            <div
              class="opacity-0 group-hover:opacity-65 transition-opacity text-[10px] text-(--cs-text-secondary) whitespace-nowrap">
              {{ $t('latency.interaction_hint') }}
            </div>
          </div>

          <div class="flex-1 min-h-0 relative">
            <LatencyPlot ref="chartRef" :buf="props.state?.latencyBuf" :tick="props.state?.latencyBufTick"
              :timeWindow="timeWindow" :maxMs="maxMs" :isActive="isActive" :isRecording="isRecording" />
          </div>

          <!-- P50 -> P99 Percentile Ladder -->
          <div v-if="algorithm === 'decent' && percentiles.p50 > 0" class="h-40 shrink-0 border-t border-(--cs-border) bg-(--cs-bg-primary)/30 p-3 flex flex-col justify-center gap-1.5 overflow-hidden">
            <div class="flex items-center text-[10px] font-bold text-(--cs-text-secondary) uppercase mb-1 shrink-0 justify-between">
              <span class="flex items-center gap-1">
                {{ $t('latency.percentile_ladder') }}
                <CsTooltip :text="$t('latency.percentile_overview_hint')">
                  <CircleHelp class="h-3 w-3 opacity-50" />
                </CsTooltip>
              </span>
              <span class="flex items-center gap-1 cs-mono text-[9px] opacity-70">
                <span>{{ $t('latency.percentile_max', { max: percentiles.max.toFixed(2) }) }}</span>
                <CsTooltip :text="$t('latency.percentile_bar_hint')" position="left">
                  <CircleHelp class="h-3 w-3 opacity-50 hover:opacity-80" />
                </CsTooltip>
              </span>
            </div>
            
            <div class="text-[9px] text-(--cs-text-secondary)/80 cs-mono leading-tight mb-0.5">
              {{ $t('latency.percentile_bar_legend') }}
            </div>

            <div class="flex-1 flex flex-col gap-[2px] w-full max-w-full overflow-hidden shrink-0 min-h-0">
               <div v-for="(pVal, pKey) in { p50: percentiles.p50, p90: percentiles.p90, p95: percentiles.p95, p99: percentiles.p99, p999: percentiles.p999 }" 
                    :key="pKey" class="flex items-center gap-2 group flex-1">
                  <div class="w-16 text-[9px] cs-mono text-right text-(--cs-text-secondary) group-hover:text-(--cs-text-primary) flex items-center justify-end gap-1">
                     <span>{{ pKey.toUpperCase() }}</span>
                     <CsTooltip :text="$t(`latency.percentile_${pKey}_hint`)">
                       <CircleHelp class="h-3 w-3 opacity-35 group-hover:opacity-70" />
                     </CsTooltip>
                  </div>
                  <div class="flex-1 h-full min-h-[4px] bg-(--cs-bg-primary) rounded overflow-hidden relative">
                     <div class="absolute top-0 left-0 bottom-0 bg-(--cs-accent-green) opacity-50 transition-all duration-300 group-hover:opacity-80"
                          :class="{
                            'bg-(--cs-accent-green)': pVal <= percentiles.p50 * 1.5,
                            'bg-(--cs-accent-orange)': pVal > percentiles.p50 * 1.5 && pVal < percentiles.p50 * 3,
                            'bg-(--cs-accent-red)': pVal >= percentiles.p50 * 3
                          }"
                          :style="{ width: percentiles.max > 0 ? `${(pVal / percentiles.max) * 100}%` : '0%' }">
                     </div>
                  </div>
                  <div class="w-24 text-[9px] cs-mono text-right text-(--cs-text-secondary) group-hover:text-(--cs-text-primary) whitespace-nowrap">
                     {{ pVal.toFixed(2) }}ms / {{ percentiles.max > 0 ? ((pVal / percentiles.max) * 100).toFixed(1) : '0.0' }}%
                  </div>
               </div>
            </div>
          </div>

        </div>
      </div>

      <div v-show="showList"
        class="w-[300px] flex flex-col cs-card p-0 min-h-0 overflow-hidden border-l border-(--cs-border) relative">
        <div class="flex-1 overflow-y-auto p-2 cs-scrollbar relative" ref="listRef" @scroll="onScroll">
          <div :style="{ height: `${historyItemsCount * 36}px` }" class="relative w-full">
            <div v-for="item in visibleItems" :key="item.id"
              class="absolute left-0 right-0 flex items-center justify-between p-2 rounded hover:bg-(--cs-bg-primary) transition-colors text-xs h-[32px] box-border"
              :style="{ top: `${item.listIndex * 36}px` }">
              <span class="cs-mono opacity-30 text-[10px]">#{{ item.id }}</span>
              <div class="flex items-baseline gap-2">
                <span class="font-bold cs-mono"
                  :class="item.v > 8 ? 'text-(--cs-accent-red)' : 'text-(--cs-accent-green)'">{{ item.v.toFixed(5)
                  }}</span>
                <span class="text-[10px] text-(--cs-text-secondary)">ms</span>
              </div>
              <div class="w-12 text-right">
                <span class="text-[10px] text-(--cs-text-secondary) cs-mono">{{ (1000 / item.v).toFixed(0) }}Hz</span>
              </div>
            </div>
          </div>
          <div v-if="historyItemsCount === 0"
            class="absolute inset-0 flex items-center justify-center text-(--cs-text-secondary) text-sm italic z-10 pointer-events-none">
            Waiting for data...
          </div>
        </div>


        <div class="mt-auto pt-4 flex flex-col gap-3">
          <!-- Sample Progress -->
          <div class="flex flex-col gap-1.5">
            <div class="flex justify-between items-center text-[10px] uppercase font-bold text-(--cs-text-secondary)">
              <span>Samples</span>
              <span :class="historyItemsCount >= 131072 ? 'text-(--cs-accent-red)' : ''">
                {{ historyItemsCount.toLocaleString() }} / 131072
              </span>
            </div>
            <div class="h-1 bg-(--cs-bg-primary) rounded-full overflow-hidden border border-(--cs-border)/30">
              <div class="h-full bg-(--cs-accent-blue) transition-all duration-300"
                :style="{ width: (historyItemsCount / 131072 * 100) + '%' }"></div>
            </div>
          </div>

          <div class="pt-2 border-t border-(--cs-border) flex justify-between items-end">
            <span class="text-xs text-(--cs-text-secondary)">{{ $t('tests.current_value') }}</span>
            <span class="text-xl font-mono text-(--cs-text-primary)">{{ displayMetricsState.values.latency.toFixed(5) }}</span>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, computed, watch, inject, onMounted, onBeforeUnmount, type Ref } from 'vue'
import { useI18n } from 'vue-i18n'
import { RotateCcw, CircleHelp } from 'lucide-vue-next'
import LatencyPlot from '../components/LatencyPlot.vue'
import CsTooltip from '../components/CsTooltip.vue'
import RubberSegment from '../components/RubberSegment.vue'
import { useLatencyStats } from '../composables/useLatencyStats'
import { useDisplayMetrics } from '../composables/useDisplayMetrics'
import type { DeviceDataSource } from '../types/ipc'
import { useDeviceFeatures } from '../composables/useDeviceFeatures'
import { getStatsOnlyCommand } from '../utils/deviceFeatures'

const { t } = useI18n()
const toast = inject('toast') as any

const props = defineProps({
  state: Object,
  isActive: { type: Boolean, default: true }
})
const { displayMetricsState } = useDisplayMetrics()
const { device, features } = useDeviceFeatures()
const actualSource = computed(() => device.value?.dataSource ?? 'auto')

// 进入本视图时自动切换到 stats_only 模式（最低开销检测回报率），离开时恢复之前的采集模式。
let previousAcquisitionMode = 'wm_input'
let previousDataSource: DeviceDataSource = 'auto'

let restoreStatsOnlyCommand: ReturnType<typeof getStatsOnlyCommand> = null

function restoreStatsOnlyMode() {
  if (restoreStatsOnlyCommand && window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify(restoreStatsOnlyCommand))
  }
  restoreStatsOnlyCommand = null
}

function syncStatsOnlySource() {
  restoreStatsOnlyMode()
  previousDataSource = actualSource.value
  if (!props.state?.connected || !features.value.statsOnly || !window.chrome?.webview) return
  const command = getStatsOnlyCommand(previousDataSource, device.value?.protocol ?? '', true)
  if (!command) return
  window.chrome.webview.postMessage(JSON.stringify(command))
  restoreStatsOnlyCommand = getStatsOnlyCommand(previousDataSource, device.value?.protocol ?? '', false, previousAcquisitionMode)
  toast?.show(t('latency.stats_only_enabled'), 'info', 3000)
}

onMounted(() => {
  if (window.chrome?.webview) {
    // 记住进入时的模式和数据源
    previousAcquisitionMode = localStorage.getItem('acquisition-mode') === 'wm_input' ? 'wm_input' : 'direct_hid'
    syncStatsOnlySource()

    // Recover algorithm choice and keep raw sample mode in sync.
    const savedAlgo = localStorage.getItem('latency-algorithm') as 'legacy' | 'decent' | null
    const initialAlgo = (savedAlgo === 'legacy' || savedAlgo === 'decent') ? savedAlgo : algorithm.value
    setAlgorithm(initialAlgo, {
      persist: false,
      clearRawHistoryOnChange: false,
      showRawHintToast: false
    })
  }
})

onBeforeUnmount(restoreStatsOnlyMode)

watch(() => [device.value?.id, actualSource.value, features.value.statsOnly, features.value.rawLatency, props.state?.connected], () => {
  syncStatsOnlySource()
  syncRawLatencyMode(algorithm.value === 'decent', { clearOnChange: false, showHintToast: false })
}, { flush: 'post' })

const listRef = ref(null)
const chartRef = ref(null)
const onlyOnStickChange = ref(false)
const statsOnlyRawLatency = ref(true)
const isRecording = ref(false)
const showList = ref(true)
const algorithm = ref<'legacy' | 'decent'>('legacy')

const timeWindow = ref(5000) 
const maxMs = ref(8)

const bufTickRef = computed(() => props.state?.latencyBufTick || 0)

const { percentiles, osStutter, currentMad } = useLatencyStats(
  computed(() => props.state?.latencyBuf),
  bufTickRef,
  algorithm,
  timeWindow
)

const buf = computed(() => props.state?.latencyBuf)
const historyItemsCount = computed(() => {
  void props.state?.latencyBufTick  // reactive dep
  return props.state?.latencyBuf?.count ?? 0
})

const scrollStartIdx = ref(0)
const ITEM_HEIGHT = 36 // 每行高度：h-32 (32px) + mb-1 间距类似 (4px) = 36px

function onScroll(e: Event) {
  const newStartIdx = Math.max(0, Math.floor((e.target as HTMLElement).scrollTop / ITEM_HEIGHT) - 5)
  if (scrollStartIdx.value !== newStartIdx) {
    scrollStartIdx.value = newStartIdx
  }
}

// 虚拟列表：根据滚动高度计算可视区域元素，解决海量DOM卡顿，同时允许访问所有历史记录
const visibleItems = computed(() => {
  void props.state?.latencyBufTick  // 响应延迟数据更新
  const b = buf.value
  if (!b || b.count === 0) return []

  const total = b.count
  const startIdx = scrollStartIdx.value
  // 固定渲染 60 条即可覆盖日常绝大部分屏幕高度
  const limit = 60
  const endIdx = Math.min(total, startIdx + limit)

  const result = []
  for (let i = startIdx; i < endIdx; i++) {
    // 逆序：最新的在最前面 (i=0 是相对最新的，列表最顶部)
    const historicalIndex = total - 1 - i
    if (historicalIndex < 0) break 

    const idx = (b.head + historicalIndex) % b.capacity
    result.push({ 
      t: b.t[idx], 
      v: b.v[idx], 
      id: historicalIndex + 1,
      listIndex: i // 用于 absolute 的 top 定位
    })
  }
  return result
})

watch(() => props.state?.latencyRecording, (newVal) => {
  if (typeof newVal === 'boolean') isRecording.value = newVal
}, { immediate: true })

watch(() => props.state?.latencyOnlyOnStickChange, (newVal) => {
  if (typeof newVal === 'boolean') onlyOnStickChange.value = newVal
}, { immediate: true })

watch(() => props.state?.statsOnlyRawLatency, (newVal) => {
  if (typeof newVal === 'boolean') statsOnlyRawLatency.value = newVal
}, { immediate: true })

function updateSettings() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'update_latency_settings',
      onlyOnStickChange: onlyOnStickChange.value
    }))
  }
}

function syncRawLatencyMode(
  enabled: boolean,
  options: { clearOnChange?: boolean, showHintToast?: boolean } = {}
) {
  if (!features.value.rawLatency) return
  const { clearOnChange = true, showHintToast = true } = options
  const changed = statsOnlyRawLatency.value !== enabled
  statsOnlyRawLatency.value = enabled

  if (clearOnChange && changed) {
    clearHistory()
  }

  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: actualSource.value === 'gameinput' ? 'set_gameinput_stats_only_raw_latency' : 'set_stats_only_raw_latency',
      enabled
    }))
  }

  if (showHintToast && changed && enabled) {
    toast?.show(t('messages.stats_only_raw_latency'), 'warning', 5500)
  }
}

function toggleRecording() {
  const target = !isRecording.value

  // 开始新一轮采集前清空历史样本
  if (target) {
    clearHistory()
  }

  isRecording.value = target
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_latency_recording',
      recording: target
    }))
  }
}

function clearHistory() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'clear_latency_history'
    }))
  }
}

function setAlgorithm(
  mode: 'legacy' | 'decent',
  options: { persist?: boolean, clearRawHistoryOnChange?: boolean, showRawHintToast?: boolean } = {}
) {
  const { persist = true, clearRawHistoryOnChange = true, showRawHintToast = true } = options
  const changed = algorithm.value !== mode
  algorithm.value = mode
  if (persist) {
    localStorage.setItem('latency-algorithm', mode)
  }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_latency_algorithm',
      algorithm: mode
    }))
  }
  syncRawLatencyMode(mode === 'decent', {
    clearOnChange: clearRawHistoryOnChange && changed,
    showHintToast: showRawHintToast
  })
}

function getLatencyColor(val: number) {
  if (val <= 0.05) return 'text-(--cs-accent-blue)'  // Ultra consistent (8K)
  if (val <= 0.3)  return 'text-(--cs-accent-green)' // Great (1K)
  if (val <= 0.8)  return 'text-(--cs-accent-orange)'// Jittery
  return 'text-(--cs-accent-red)'                    // Poor consistency
}
</script>

<style scoped>
.cs-mono {
  font-family: 'JetBrains Mono', 'Fira Code', monospace;
}

.custom-scrollbar::-webkit-scrollbar {
  width: 4px;
}

.custom-scrollbar::-webkit-scrollbar-track {
  background: transparent;
}

.custom-scrollbar::-webkit-scrollbar-thumb {
  background: var(--cs-border);
  border-radius: 2px;
}

.custom-scrollbar::-webkit-scrollbar-thumb:hover {
  background: var(--cs-text-secondary);
}
</style>
