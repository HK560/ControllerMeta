<template>
  <div data-guide="stick-test-overview" class="h-full flex flex-col gap-4 overflow-hidden">
    <!-- Header / Controls -->
    <div class="cs-card flex flex-col gap-3 p-4 shrink-0">
      <div class="flex flex-wrap items-center justify-between gap-4">
        <div class="flex items-center gap-4">
          <!-- Axis Selector -->
          <div class="flex items-center">
            <RubberSegment
              :items="axisOptions"
              :model-value="currentAxis"
              size="sm"
              class="cs-mono font-medium"
              @change="(val) => setAxis(String(val))"
            />
          </div>

          <!-- Mode Selector -->
          <div class="flex items-center border-l border-(--cs-border) pl-4">
            <RubberSegment
              :items="modeOptions"
              :model-value="mode"
              size="sm"
              @change="(val) => setMode(String(val))"
            />
          </div>

          <div v-if="mode === 'resolution'" class="flex items-center gap-2 border-l border-(--cs-border) pl-4">
            <CsCheckbox data-gp-focusable v-model="useRecentStepWindow" color="blue">
              {{ $t('tests.recent_window_only') }}
            </CsCheckbox>
            <CsSelect v-model="selectedStepWindowSeconds" :options="STEP_FREQUENCY_WINDOW_OPTIONS"
              :disabled="!useRecentStepWindow" size="sm" class="w-16" />
          </div>
        </div>

        <div class="flex items-center gap-4">
          <!-- Action Buttons -->
          <div v-if="isRunning" class="flex items-center gap-1.5 ml-1">
            <span class="relative flex h-2 w-2">
              <span
                class="animate-ping absolute inline-flex h-full w-full rounded-full bg-(--cs-accent-red) opacity-75"></span>
              <span class="relative inline-flex rounded-full h-2 w-2 bg-(--cs-accent-red)"></span>
            </span>
            <span class="text-xs font-bold text-(--cs-accent-red) uppercase tracking-tighter">{{
              $t('latency.recording') }}</span>
          </div>
          <div class="flex items-center gap-2 border-l border-(--cs-border) pl-6">
            <button data-gp-focusable @click="toggleTest"
              class="px-4 py-2 rounded-xl flex items-center gap-2 transition-all font-bold text-xs uppercase tracking-wider"
              :class="isRunning ? 'bg-(--cs-accent-red) text-white shadow-lg shadow-red-900/20' : 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20'">
              <div class="w-2 h-2 rounded-full" :class="isRunning ? 'bg-white animate-pulse' : 'bg-white/50'"></div>
              {{ isRunning ? $t('latency.stop_recording') : $t('latency.start_recording') }}
            </button>
          </div>

          <button data-gp-focusable @click="resetTest"
            class="px-3 py-1.5 text-xs font-bold uppercase tracking-wider rounded-lg bg-(--cs-bg-primary)/60 border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-primary) hover:text-(--cs-text-primary) transition-colors flex items-center gap-2">
            <RotateCcw class="h-3.5 w-3.5" />
            {{ $t('common.reset') }}
          </button>
        </div>
      </div>

      <!-- Optional step estimation & signal filter toggles -->
      <div v-if="mode === 'resolution'"
        class="flex flex-wrap items-center gap-x-5 gap-y-2 border-t border-(--cs-border)/50 pt-2.5">
        <span class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
          {{ $t('tests.step_algorithm_options') }}
        </span>
        <CsTooltip :text="$t('tests.opt_robust_gcd_tip')" position="bottom">
          <CsCheckbox data-gp-focusable v-model="enableRobustGcd" color="blue" :box-size="15" :font-size="11">
            {{ $t('tests.opt_robust_gcd') }}
          </CsCheckbox>
        </CsTooltip>
        <CsTooltip :text="$t('tests.opt_merge_adjacent_tip')" position="bottom">
          <CsCheckbox data-gp-focusable v-model="enableMergeAdjacent" color="blue" :box-size="15" :font-size="11">
            {{ $t('tests.opt_merge_adjacent') }}
          </CsCheckbox>
        </CsTooltip>
        <CsTooltip :text="$t('tests.opt_filter_boundary_tip')" position="bottom">
          <CsCheckbox data-gp-focusable v-model="enableFilterBoundary" color="purple" :box-size="15" :font-size="11">
            {{ $t('tests.opt_filter_boundary') }}
          </CsCheckbox>
        </CsTooltip>
        <CsTooltip :text="$t('tests.opt_filter_jitter_tip')" position="bottom">
          <CsCheckbox data-gp-focusable v-model="enableFilterJitter" color="orange" :box-size="15" :font-size="11">
            {{ $t('tests.opt_filter_jitter') }}
          </CsCheckbox>
        </CsTooltip>
      </div>
    </div>

    <!-- Main Content Grid -->
    <div class="flex-1 grid grid-cols-1 lg:grid-cols-4 gap-4 min-h-100">

      <!-- Graph Area -->
      <div class="col-span-1 lg:col-span-3 cs-card relative flex flex-col overflow-hidden group"
        :class="isDragging ? 'cursor-grabbing' : 'cursor-crosshair'">
        <div class="absolute top-4 left-4 z-10 flex items-center gap-3 pointer-events-none">
          <div
            class="text-[10px] font-bold text-(--cs-text-secondary) uppercase bg-(--cs-bg-card)/80 px-2 py-1 rounded border border-(--cs-border) backdrop-blur-sm">
            {{ $t('tests.stick_data') }}
          </div>
          <div
            class="opacity-0 group-hover:opacity-65 transition-opacity text-[10px] text-(--cs-text-secondary) whitespace-nowrap">
            Scroll: Zoom Time &nbsp;•&nbsp; Shift+Scroll: Zoom Amp &nbsp;•&nbsp; Drag: Pan X/Y
          </div>
        </div>
        <div class="absolute top-4 right-4 z-10 flex gap-2 ">
          <div class="flex gap-2">
            <button v-if="isViewModified" @click="resetView"
              class="pointer-events-auto px-2 py-1 rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) text-[10px] border border-(--cs-accent-blue)/30 backdrop-blur-sm shadow-lg flex items-center h-6">

              {{ $t('common.reset') }}
            </button>
            <div
              class="pointer-events-auto px-2 py-1 rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) text-[10px] border border-(--cs-accent-blue)/30 backdrop-blur-sm shadow-lg flex items-center h-6">
              Time: {{ (timeWindow / zoomX / 1000).toFixed(1) }}s
              <span class="mx-1 opacity-30">|</span>
              Zoom: {{ zoomX.toFixed(1) }}x / {{ zoomY.toFixed(1) }}x
            </div>
          </div>
        </div>
        <div class="absolute top-12 right-4 z-10 flex gap-2 ">
          <button @click="graphMode = 'line'"
            class="pointer-events-auto px-2 py-1 rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) text-[10px] border border-(--cs-accent-blue)/30 backdrop-blur-sm shadow-lg flex items-center h-6"
            :class="graphMode === 'line'
              ? 'bg-(--cs-accent-blue) border-(--cs-accent-blue)'
              : 'border-(--cs-border) text-(--cs-text-secondary)  bg-(--cs-bg-card)'">
            {{ $t('tests.line') }}
          </button>
          <button @click="graphMode = 'point'"
            class="pointer-events-auto px-2 py-1 rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) text-[10px] border border-(--cs-accent-blue)/30 backdrop-blur-sm shadow-lg flex items-center h-6"
            :class="graphMode === 'point'
              ? 'bg-(--cs-accent-blue) border-(--cs-accent-blue)'
              : 'border-(--cs-border) text-(--cs-text-secondary)  bg-(--cs-bg-card)'">
            {{ $t('tests.dots') }}
          </button>
        </div>

        <canvas ref="canvasRef" class="w-full h-full select-none" @wheel.prevent="handleWheel"
          @pointerdown="handlePointerDown" @pointermove="handlePointerMove" @pointerup="handlePointerUp"
          @pointercancel="handlePointerUp" @pointerleave="handlePointerLeave" @dblclick="resetView"></canvas>

        <!-- Tooltip -->
        <div v-if="graphMode === 'point' && hoverPoint"
          class="absolute pointer-events-none z-20 bg-(--cs-bg-card) border border-(--cs-border) p-2 rounded shadow-lg backdrop-blur-md font-mono text-xs text-(--cs-text-primary) whitespace-nowrap"
          :style="{ left: hoverX + 'px', top: hoverY + 'px', transform: 'translate(-50%, -100%)', marginTop: '-10px' }">
          <div class="flex flex-col gap-1">
            <div class="flex justify-between gap-4">
              <span class="text-(--cs-text-secondary)">{{ $t('tests.value') }}:</span>
              <span class="text-(--cs-accent-blue)">{{ hoverPoint.v.toFixed(6) }}</span>
            </div>
            <div class="flex justify-between gap-4">
              <span class="text-(--cs-text-secondary)">{{ $t('tests.time') }}:</span>
              <span>{{ hoverPoint.t.toFixed(2) }}ms</span>
            </div>
            <div class="flex justify-between gap-4">
              <span class="text-(--cs-text-secondary)">{{ $t('tests.raw_hid') }}:</span>
              <span :class="hoverRawDisplay === 'N/A' ? 'text-(--cs-text-secondary)' : 'text-(--cs-accent-blue)'">
                {{ hoverRawDisplay }}
              </span>
            </div>
          </div>
        </div>
      </div>

      <!-- Stats Panel (Independent Panels) -->
      <div class="col-span-1 flex flex-col gap-4 overflow-y-auto">

        <template v-if="mode === 'resolution'">
          <!-- Panel 1: Value Grid -->
          <div class="cs-card p-3 flex flex-col gap-3">
            <div class="grid grid-cols-2 gap-2">
              <div class="border-b border-(--cs-border) pb-2">
                <div class="text-[10px] text-(--cs-text-secondary) uppercase">{{ $t('tests.unique_values') }}</div>
                <div class="my-1 text-xl font-bold text-(--cs-accent-blue) leading-none text-left">{{ uniqueCount }}
                </div>
              </div>

              <div class="border-b border-(--cs-border) pb-2">
                <div class="text-[10px] text-(--cs-text-secondary) uppercase">{{ $t('tests.current_value') }}</div>
                <div class="mt-1 text-xl font-mono text-(--cs-accent-orange) leading-none w-full text-left">{{
                  rawValue }}</div>
                <div class="my-1 text-[10px] font-mono text-(--cs-text-secondary) text-left">
                  {{ currentValue !== null ? `(${currentValue.toFixed(5)})` : '--' }}
                </div>
              </div>
            </div>

            <div class="grid grid-cols-2 gap-2">
              <div>
                <div class="text-[10px] text-(--cs-text-secondary) uppercase">{{ $t('tests.effective_step') }}</div>
                <div class="mt-1 text-xl font-bold cs-mono text-(--cs-accent-green) leading-none">
                  {{ hasWeightedEffectiveRawStep ? formatWeightedStepValue(weightedEffectiveRawStep, true) :
                    formatWeightedStepValue(weightedEffectiveStep) }}
                </div>
                <div class="mt-1 text-[10px] text-(--cs-text-secondary)">
                  {{ hasWeightedEffectiveRawStep ? `(${formatWeightedStepValue(weightedEffectiveStep)})` :
                    ""}}
                </div>
              </div>

              <div>
                <div class="text-[10px] text-(--cs-text-secondary) uppercase">{{ $t('tests.min_step') }}</div>
                <div class="mt-1 text-xl font-bold cs-mono text-(--cs-accent-purple) leading-none">
                  {{ formatStepValue(minRawStep, true) }}
                </div>
                <div class="mt-1 text-[10px] text-(--cs-text-secondary)">
                  {{ hasMinRawStep ? `(${formatStepValue(minStep)})` : "" }}
                </div>
              </div>
            </div>
          </div>

          <!-- Panel 2: Step Frequency Distribution -->
          <div class="cs-card p-3 flex flex-col">
            <div class="flex items-center justify-between gap-2">
              <div class="text-xs text-(--cs-text-secondary) uppercase">{{ $t('tests.step_frequency') }}</div>
              <div class="text-[10px] font-bold uppercase tracking-wide text-(--cs-text-secondary)">
                {{ displayUsesRawSteps ? $t('tests.step_source_raw') : $t('tests.step_source_normalized') }}
              </div>
            </div>
            <div class="text-[10px] text-(--cs-text-secondary) mt-1">{{ $t('tests.step_frequency_desc') }}</div>

            <div v-if="displayStepSummary.topBuckets.length > 0" class="mt-3 flex flex-col gap-1.5">
              <div v-for="bucket in displayStepSummary.topBuckets"
                :key="`${displayUsesRawSteps ? 'raw' : 'norm'}-${bucket.step}`"
                class="rounded-lg border border-(--cs-border)/70 bg-(--cs-bg-primary)/40 px-2.5 py-2">
                <div class="flex items-center justify-between gap-2">
                  <div class="flex items-center gap-2 min-w-0">
                    <span class="cs-mono text-sm font-bold"
                      :class="bucket.usedInEstimate ? 'text-(--cs-accent-blue)' : 'text-(--cs-text-secondary)/45'">
                      {{ formatStepValue(bucket.step, displayUsesRawSteps) }}
                    </span>
                    <!-- 计算对应位深 -->
                    <span class="text-[10px]"
                      :class="bucket.usedInEstimate ? 'text-(--cs-accent-blue)' : 'text-(--cs-text-secondary)/45'">
                      ({{ formatBucketBitDepth(bucket.step) }} bits)
                    </span>
                  </div>
                  <div class="cs-mono text-[11px] text-(--cs-text-secondary)">
                    {{ bucket.count }} · {{ formatBucketRatio(bucket.ratio) }}
                  </div>
                </div>
                <div class="mt-1.5 h-1.5 rounded-full bg-(--cs-border)/40 overflow-hidden">
                  <div class="h-full rounded-full transition-all duration-300"
                    :class="bucket.usedInEstimate ? 'bg-(--cs-accent-blue)' : 'bg-(--cs-text-secondary)/45'"
                    :style="{ width: Math.max(bucket.ratio * 100, 6) + '%' }"></div>
                </div>
              </div>
            </div>
            <div v-else class="mt-3 text-xs text-(--cs-text-secondary)">
              {{ $t('tests.step_frequency_empty') }}
            </div>
          </div>

          <!-- Panel 3: Estimated Bit Depth -->
          <div class="cs-card p-3 flex flex-col">
            <div class="flex items-center justify-between gap-2 mb-1">
              <div class="text-xs text-(--cs-text-secondary) uppercase">{{ $t('tests.est_bit_depth') }}</div>
              <CsTooltip :text="$t('tests.attention_desc')" position="left">
                <CircleQuestionMark class="w-3.5 h-3.5"></CircleQuestionMark>
              </CsTooltip>
            </div>
            <div class="text-3xl font-black text-(--cs-text-primary)">
              {{ bitDepth }} <span class="text-sm font-normal text-(--cs-text-secondary)">bits</span>
            </div>
            <div class="mt-1 h-1.5 w-full bg-(--cs-border) rounded-full overflow-hidden">
              <div
                class="h-full bg-gradient-to-r from-(--cs-accent-red) via-(--cs-accent-orange) to-(--cs-accent-green) transition-all duration-500"
                :style="{ width: Math.min((parseFloat(bitDepth) / 16) * 100, 100) + '%' }"></div>
            </div>
            <div class="mt-2 text-xs font-bold" :class="gradeColor">
              {{ $t('tests.grade_' + grade) }}
            </div>
          </div>
        </template>

        <template v-else>
          <div class="cs-card p-3 flex flex-col">
            <div class="text-xs text-(--cs-text-secondary) uppercase mb-1">{{ $t('tests.jitter_mean') }}</div>
            <div class="text-2xl font-bold text-(--cs-text-primary) cs-mono">{{ noiseStats.mean.toFixed(5) }}</div>
          </div>
          <div class="cs-card p-3 flex flex-col">
            <div class="text-xs text-(--cs-text-secondary) uppercase mb-1">{{ $t('tests.jitter_std') }}</div>
            <div class="text-2xl font-bold cs-mono text-(--cs-accent-orange)">{{ noiseStats.std.toFixed(6) }}</div>
            <div class="text-[10px] text-(--cs-text-secondary) mt-1">{{ $t('tests.jitter_std_desc') }}</div>
          </div>
          <div class="cs-card p-3 flex flex-col">
            <div class="text-xs text-(--cs-text-secondary) uppercase mb-1">{{ $t('tests.jitter_max_min') }}</div>
            <div class="text-2xl font-bold text-(--cs-text-primary) cs-mono">{{ (noiseStats.max -
              noiseStats.min).toFixed(5) }}</div>
          </div>
          <div class="cs-card p-3">
            <div class="text-xs text-(--cs-text-secondary) uppercase mb-1">{{ $t('tests.attention') }}</div>
            <div class="text-xs text-(--cs-text-secondary) mt-1">{{ $t('tests.attention_desc') }}</div>
          </div>
        </template>

        <!-- Panel 4: Samples Buffer Progress -->
        <div class="mt-auto cs-card p-3 flex flex-col gap-2">
          <div class="flex justify-between items-center text-[10px] uppercase font-bold text-(--cs-text-secondary)">
            <span>Samples</span>
            <span :class="historyBuffer.length >= MAX_SAMPLES ? 'text-(--cs-accent-red)' : ''">
              {{ historyBuffer.length.toLocaleString() }} / {{ MAX_SAMPLES.toLocaleString() }}
            </span>
          </div>
          <div class="h-1.5 bg-(--cs-bg-primary) rounded-full overflow-hidden border border-(--cs-border)/30">
            <div class="h-full bg-(--cs-accent-blue) transition-all duration-300"
              :style="{ width: (historyBuffer.length / MAX_SAMPLES * 100) + '%' }"></div>
          </div>
        </div>

      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, reactive, computed, onMounted, onUnmounted, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { RotateCcw, CircleQuestionMark } from 'lucide-vue-next'
import RubberSegment from '../components/RubberSegment.vue'
import CsSelect from '../components/CsSelect.vue'
import CsCheckbox from '../components/CsCheckbox.vue'
import CsTooltip from '../components/CsTooltip.vue'
import {
  AxisStepTransitionFilter,
  SlidingStepCounter,
  createEmptyStepFrequencySummary,
  getStepFrequencyCutoffTime,
  incrementStepFrequency,
  isNormalizedBoundaryValue,
  isRawBoundaryValue,
  quantizeBitDepth,
  stepToFullRangeBitDepth,
  summarizeStepFrequencies,
} from '../utils/resolutionStepStats.ts'
import {
  findDebugAxisForResolutionAxis,
  getLatestRawValueForResolutionAxis,
  getRawValueCountForDebugAxis,
} from '../utils/resolutionAxisRaw.ts'
import {
  applyResolutionPan,
  applyResolutionResetView,
  applyResolutionWheelX,
  applyResolutionWheelY,
  computeResolutionAxisTicks,
  createResolutionViewportState,
  getResolutionVerticalMetrics,
  resetResolutionViewportImmediate,
  stepResolutionViewport,
} from '../utils/resolutionPlotScale.ts'

const props = defineProps({
  state: Object,
  isActive: { type: Boolean, default: true },
  leftStickBatch: { type: Array, default: () => [] },
  rightStickBatch: { type: Array, default: () => [] }
})

const { t } = useI18n()

const canvasRef = ref(null)
const currentAxis = ref('lx')
const mode = ref('resolution') // 'resolution' | 'noise'
const graphMode = ref('line') // 'line' | 'point'
const isRunning = ref(false)
const MAX_SAMPLES = 560000
const STEP_FREQUENCY_DISPLAY_LIMIT = 3
const SUMMARY_REFRESH_INTERVAL_MS = 80
const NORMALIZED_STEP_EPSILON = 0.000001
const STEP_FREQUENCY_WINDOW_OPTIONS = [1, 2, 5, 8, 10].map((seconds) => ({
  label: `${seconds}s`,
  value: seconds,
}))
const MAX_STEP_FREQUENCY_WINDOW_SECONDS = STEP_FREQUENCY_WINDOW_OPTIONS[STEP_FREQUENCY_WINDOW_OPTIONS.length - 1].value
const useRecentStepWindow = ref(true)
const selectedStepWindowSeconds = ref(5)

// 可选步进估计算法与信号过滤开关
const enableRobustGcd = ref(false)
const enableMergeAdjacent = ref(false)
const enableFilterBoundary = ref(false)
const enableFilterJitter = ref(false)

// Session Tracking
const sessionTime = ref(0)
const scrollX = ref(0) // Time offset in ms
const autoFollow = ref(true)

let recordingStartHardwareMs = null
let recordingStartSoftwareMs = null
let lastBatchPerfMs = 0
let latestSampleTimeMs = 0
let lastWindowEndMs = 0
let lastSummaryRefreshPerfMs = 0
let lastProcessedBatch = null

// Data Aggregation
const uniqueValues = new Set() // Non-reactive for performance
const uniqueCount = ref(0)
const normalizedStepCounts = new Map()
const rawStepCounts = new Map()
const normalizedSlidingCounter = new SlidingStepCounter(6)
const rawSlidingCounter = new SlidingStepCounter(0)
const normalizedTransitionFilter = new AxisStepTransitionFilter(NORMALIZED_STEP_EPSILON)
const rawTransitionFilter = new AxisStepTransitionFilter(0)
const normalizedStepSummary = ref(createEmptyStepFrequencySummary())
const rawStepSummary = ref(createEmptyStepFrequencySummary())

// Raw value tracking for hardware bit depth
let noiseData = [] // Non-reactive for extreme performance
const noiseStats = ref({ mean: 0, std: 0, min: 0, max: 0 })

// Visualization Buffer
const timeWindow = 5000 // Default 5s view
const maxHistoryTime = 20000 // Keep 20s in buffer
let historyBuffer = []

// Zoom & Pan State
const viewport = createResolutionViewportState()
const zoomX = ref(1.0)
const zoomY = ref(1.0)
const offsetY = ref(0) // Vertical pan
const isViewModified = ref(false)
const isDragging = ref(false)
let activePointerId = null
let lastMouseX = 0
let lastMouseY = 0
let cssWidth = 0
let cssHeight = 0
let currentDpr = 1
let lastFrameTime = 0

const hoverPoint = ref(null)
const hoverX = ref(0)
const hoverY = ref(0)

const currentValue = computed(() => {
  if (!props.state) return 0
  switch (currentAxis.value) {
    case 'lx': return props.state.leftStickCurrent.x
    case 'ly': return props.state.leftStickCurrent.y
    case 'rx': return props.state.rightStickCurrent.x
    case 'ry': return props.state.rightStickCurrent.y
    default: return 0
  }
})

const axes = [
  { id: 'lx', label: 'Left X' },
  { id: 'ly', label: 'Left Y' },
  { id: 'rx', label: 'Right X' },
  { id: 'ry', label: 'Right Y' },
]

const axisOptions = [
  { value: 'lx', label: 'Left X' },
  { value: 'ly', label: 'Left Y' },
  { value: 'rx', label: 'Right X' },
  { value: 'ry', label: 'Right Y' },
]

function setAxis(newAxis) {
  if (currentAxis.value !== newAxis) {
    currentAxis.value = newAxis
    resetTest()
  }
}

const modeOptions = computed(() => [
  {
    value: 'resolution',
    label: t('tests.mode_resolution'),
    color: 'var(--cs-accent-blue)',
  },
  {
    value: 'noise',
    label: t('tests.mode_noise'),
    color: 'var(--cs-accent-orange)',
  },
])

const minStep = computed(() => normalizedStepSummary.value.minStep)
const effectiveStep = computed(() => normalizedStepSummary.value.effectiveStep)
const weightedEffectiveStep = computed(() => normalizedStepSummary.value.weightedEffectiveStep)
const minRawStep = computed(() => rawStepSummary.value.minStep)
const effectiveRawStep = computed(() => rawStepSummary.value.effectiveStep)
const weightedEffectiveRawStep = computed(() => rawStepSummary.value.weightedEffectiveStep)
const hasMinRawStep = computed(() => Number.isFinite(minRawStep.value))
const hasEffectiveRawStep = computed(() => Number.isFinite(effectiveRawStep.value))
const hasWeightedEffectiveRawStep = computed(() => Number.isFinite(weightedEffectiveRawStep.value))
const displayStepSummary = computed(() => (
  rawStepSummary.value.totalCount > 0 ? rawStepSummary.value : normalizedStepSummary.value
))
const displayUsesRawSteps = computed(() => rawStepSummary.value.totalCount > 0)
const currentDebugAxis = computed(() => {
  return findDebugAxisForResolutionAxis(currentAxis.value, props.state?.debugAxes)
})
const currentAxisRawValueCount = computed(() => {
  return getRawValueCountForDebugAxis(currentDebugAxis.value)
})

const currentAxisRawBounds = computed(() => {
  const axis = currentDebugAxis.value
  if (!axis) return null
  return { min: axis.min, max: axis.max }
})

const normalizedBitDepth = computed(() => {
  return stepToFullRangeBitDepth(effectiveStep.value)
})

// Hardware bit depth from debugAxes
const hardwareBitDepth = computed(() => {
  if (!Number.isFinite(effectiveRawStep.value) || effectiveRawStep.value <= 0) return null
  if (!Number.isFinite(currentAxisRawValueCount.value) || currentAxisRawValueCount.value <= 0) return null

  const bits = Math.log2(currentAxisRawValueCount.value / effectiveRawStep.value)
  return Math.max(0, Math.min(16, bits))
})

const bitDepth = computed(() => {
  return quantizeBitDepth(hardwareBitDepth.value ?? normalizedBitDepth.value).toString()
})

function formatBucketBitDepth(step) {
  const bits = stepToFullRangeBitDepth(step, {
    isRawStep: displayUsesRawSteps.value,
    rawValueCount: displayUsesRawSteps.value ? currentAxisRawValueCount.value ?? undefined : undefined,
  })
  return bits === null ? '--' : bits.toFixed(2)
}

// Raw value from debugAxes
const rawValue = computed(() => {
  return getLatestRawValueForResolutionAxis(
    currentAxis.value,
    props.leftStickBatch,
    props.rightStickBatch,
  ) ?? currentDebugAxis.value?.raw ?? null
})

const hoverRawDisplay = computed(() => {
  if (!hoverPoint.value) return 'N/A'
  if (hoverPoint.value.raw !== null && hoverPoint.value.raw !== undefined) {
    return String(hoverPoint.value.raw)
  }
  if (rawValue.value !== null && rawValue.value !== undefined) {
    return String(rawValue.value)
  }
  return 'N/A'
})

const grade = computed(() => {
  const bits = parseFloat(bitDepth.value)
  if (bits < 8) return 'low'
  if (bits < 10) return 'mid'
  if (bits < 12) return 'high'
  return 'pro'
})

const gradeColor = computed(() => {
  switch (grade.value) {
    case 'low': return 'text-(--cs-accent-red)'
    case 'mid': return 'text-(--cs-accent-orange)'
    case 'high': return 'text-(--cs-accent-blue)'
    case 'pro': return 'text-(--cs-accent-purple)'
    default: return 'text-(--cs-text-secondary)'
  }
})

function formatStepValue(step, isRaw = false) {
  if (!Number.isFinite(step)) return '--'
  return isRaw ? String(Math.round(step)) : step.toFixed(6)
}

function formatWeightedStepValue(step, isRaw = false) {
  if (!Number.isFinite(step)) return '--'
  if (!isRaw) return step.toFixed(6)
  return Number.isInteger(step) ? String(step) : step.toFixed(0)
}

function formatBucketRatio(ratio) {
  if (!Number.isFinite(ratio)) return '--'
  const percent = ratio * 100
  return `${percent >= 10 ? percent.toFixed(0) : percent.toFixed(1)}%`
}

function getSummaryReferenceTimeMs() {
  return Math.max(lastWindowEndMs, latestSampleTimeMs, sessionTime.value)
}

function pruneSlidingCounters(currentTimeMs) {
  const retainCutoffMs = Math.max(0, currentTimeMs - MAX_STEP_FREQUENCY_WINDOW_SECONDS * 1000)
  const activeCutoffMs = getStepFrequencyCutoffTime(
    currentTimeMs,
    true,
    selectedStepWindowSeconds.value,
  ) ?? retainCutoffMs
  normalizedSlidingCounter.prune(activeCutoffMs, retainCutoffMs)
  rawSlidingCounter.prune(activeCutoffMs, retainCutoffMs)
}

function realignSlidingWindowCutoffs(currentTimeMs = getSummaryReferenceTimeMs()) {
  const activeCutoffMs = getStepFrequencyCutoffTime(
    currentTimeMs,
    true,
    selectedStepWindowSeconds.value,
  ) ?? 0
  normalizedSlidingCounter.setActiveCutoff(activeCutoffMs)
  rawSlidingCounter.setActiveCutoff(activeCutoffMs)
}

function refreshResolutionStepSummaries(currentTimeMs = getSummaryReferenceTimeMs()) {
  const normalizedCounts = useRecentStepWindow.value
    ? normalizedSlidingCounter.getCounts()
    : normalizedStepCounts
  const rawCounts = useRecentStepWindow.value
    ? rawSlidingCounter.getCounts()
    : rawStepCounts

  uniqueCount.value = uniqueValues.size
  normalizedStepSummary.value = summarizeStepFrequencies(normalizedCounts, {
    topBucketCount: STEP_FREQUENCY_DISPLAY_LIMIT,
    isRawStep: false,
    robustGcd: enableRobustGcd.value,
    mergeAdjacent: enableMergeAdjacent.value,
  })
  rawStepSummary.value = summarizeStepFrequencies(rawCounts, {
    topBucketCount: STEP_FREQUENCY_DISPLAY_LIMIT,
    isRawStep: true,
    robustGcd: enableRobustGcd.value,
    mergeAdjacent: enableMergeAdjacent.value,
  })
}

function refreshNoiseStats() {
  const n = noiseData.length
  if (n === 0) {
    noiseStats.value = { mean: 0, std: 0, min: 0, max: 0 }
    return
  }
  let sum = 0
  let min = Infinity
  let max = -Infinity
  for (let i = 0; i < n; i++) {
    const v = noiseData[i]
    sum += v
    if (v < min) min = v
    if (v > max) max = v
  }
  const mean = sum / n
  let varSum = 0
  for (let i = 0; i < n; i++) {
    const diff = noiseData[i] - mean
    varSum += diff * diff
  }
  noiseStats.value = {
    mean,
    std: Math.sqrt(varSum / n),
    min,
    max,
  }
}

/**
 * 当用户切换边界过滤或防微抖开关时，基于当前已录制的 historyBuffer 即时重放统计，
 * 无需重新录制即可直观对比过滤前后效果。
 */
function rebuildStepCountersFromHistory() {
  normalizedStepCounts.clear()
  rawStepCounts.clear()
  normalizedSlidingCounter.clear()
  rawSlidingCounter.clear()
  normalizedTransitionFilter.reset()
  rawTransitionFilter.reset()

  const refTimeMs = getSummaryReferenceTimeMs()
  const retainCutoffMs = Math.max(0, refTimeMs - MAX_STEP_FREQUENCY_WINDOW_SECONDS * 1000)
  const filterOptions = {
    filterBoundary: enableFilterBoundary.value,
    filterJitter: enableFilterJitter.value,
  }
  const rawBounds = currentAxisRawBounds.value

  for (let i = 0; i < historyBuffer.length; i++) {
    const p = historyBuffer[i]
    const normBoundary = isNormalizedBoundaryValue(p.v)
    const delta = normalizedTransitionFilter.push(p.v, normBoundary, filterOptions)
    if (delta !== null) {
      incrementStepFrequency(normalizedStepCounts, delta)
      if (p.t >= retainCutoffMs) {
        normalizedSlidingCounter.push(p.t, delta)
      }
    }

    if (p.raw !== null && p.raw !== undefined) {
      const rawBoundary = isRawBoundaryValue(p.raw, rawBounds) || normBoundary
      const rawDelta = rawTransitionFilter.push(p.raw, rawBoundary, filterOptions)
      if (rawDelta !== null) {
        incrementStepFrequency(rawStepCounts, rawDelta, 0)
        if (p.t >= retainCutoffMs) {
          rawSlidingCounter.push(p.t, rawDelta)
        }
      }
    }
  }

  realignSlidingWindowCutoffs(refTimeMs)
  refreshResolutionStepSummaries(refTimeMs)
}


// Lifecycle & Control
function setMode(newMode) {
  mode.value = newMode
  resetTest()
}

function toggleTest() {
  if (!isRunning.value) {
    // Starting a new test: auto-clear data
    resetTest()
    isRunning.value = true
  } else {
    isRunning.value = false
    if (mode.value === 'resolution') {
      const refTimeMs = getSummaryReferenceTimeMs()
      pruneSlidingCounters(refTimeMs)
      refreshResolutionStepSummaries(refTimeMs)
    } else {
      refreshNoiseStats()
    }
  }
}

function resetTest() {
  isRunning.value = false
  historyBuffer.splice(0, historyBuffer.length)
  uniqueValues.clear()
  normalizedStepCounts.clear()
  rawStepCounts.clear()
  normalizedSlidingCounter.clear()
  rawSlidingCounter.clear()
  normalizedTransitionFilter.reset()
  rawTransitionFilter.reset()
  uniqueCount.value = 0
  normalizedStepSummary.value = createEmptyStepFrequencySummary()
  rawStepSummary.value = createEmptyStepFrequencySummary()
  noiseData.length = 0
  noiseStats.value = { mean: 0, std: 0, min: 0, max: 0 }
  sessionTime.value = 0
  resetResolutionViewportImmediate(viewport)
  recordingStartHardwareMs = null
  recordingStartSoftwareMs = null
  lastBatchPerfMs = 0
  latestSampleTimeMs = 0
  lastWindowEndMs = 0
  lastSummaryRefreshPerfMs = 0
  lastProcessedBatch = null
  autoFollow.value = true
  syncViewRefs()
}

function prefersReducedMotion() {
  return typeof window !== 'undefined' && window.matchMedia?.('(prefers-reduced-motion: reduce)').matches === true
}

function syncViewRefs() {
  const roundedX = Math.round(viewport.zoomX * 1000) / 1000
  const roundedY = Math.round(viewport.zoomY * 1000) / 1000
  if (zoomX.value !== roundedX) zoomX.value = roundedX
  if (zoomY.value !== roundedY) zoomY.value = roundedY
  if (offsetY.value !== viewport.offsetY) offsetY.value = viewport.offsetY
  if (scrollX.value !== viewport.scrollX) scrollX.value = viewport.scrollX
  const modified =
    Math.abs(viewport.targetZoomX - 1.0) > 1e-3 ||
    Math.abs(viewport.targetZoomY - 1.0) > 1e-3 ||
    Math.abs(viewport.targetOffsetY) > 1e-4 ||
    !autoFollow.value
  if (isViewModified.value !== modified) isViewModified.value = modified
}

function resetView() {
  autoFollow.value = true
  applyResolutionResetView(viewport, {
    sessionTimeMs: sessionTime.value,
    immediate: prefersReducedMotion()
  })
  syncViewRefs()
}

// Interaction Handlers
function handleWheel(e) {
  const canvas = canvasRef.value
  if (!canvas || cssWidth <= 0 || cssHeight <= 0) return
  const rect = canvas.getBoundingClientRect()
  if (rect.width <= 0 || rect.height <= 0) return

  const mx = ((e.clientX - rect.left) / rect.width) * cssWidth
  const my = ((e.clientY - rect.top) / rect.height) * cssHeight
  const immediate = prefersReducedMotion()

  // Shift key: Zoom Amplitude (Y)
  if (e.shiftKey) {
    applyResolutionWheelY(viewport, {
      deltaY: e.deltaY,
      cursorY: my,
      cssHeight,
      immediate
    })
  }
  // Default: Zoom Time (X)
  else {
    autoFollow.value = false
    applyResolutionWheelX(viewport, {
      deltaY: e.deltaY,
      cursorX: mx,
      cssWidth,
      timeWindow,
      immediate
    })
  }
  syncViewRefs()
}

function handlePointerDown(e) {
  if (e.button === 1 || e.button === 0) { // Middle or Left click to drag
    if (e.button === 1) e.preventDefault()
    isDragging.value = true
    activePointerId = e.pointerId
    lastMouseX = e.clientX
    lastMouseY = e.clientY
    autoFollow.value = false
    e.currentTarget?.setPointerCapture?.(e.pointerId)
    syncViewRefs()
  }
}

function handlePointerMove(e) {
  const canvas = canvasRef.value
  if (!canvas || cssWidth <= 0 || cssHeight <= 0) return
  const rect = canvas.getBoundingClientRect()
  if (rect.width <= 0 || rect.height <= 0) return

  const scaleX = cssWidth / rect.width
  const scaleY = cssHeight / rect.height

  if (isDragging.value) {
    if (e.pointerId !== activePointerId) return
    const dxCss = (e.clientX - lastMouseX) * scaleX
    const dyCss = (e.clientY - lastMouseY) * scaleY
    lastMouseX = e.clientX
    lastMouseY = e.clientY

    applyResolutionPan(viewport, {
      dxCss,
      dyCss,
      cssWidth,
      cssHeight,
      timeWindow
    })
    hoverPoint.value = null
    syncViewRefs()
  } else if (graphMode.value === 'point' && historyBuffer.length > 0) {
    const mx = (e.clientX - rect.left) * scaleX
    const my = (e.clientY - rect.top) * scaleY

    const currentWindow = timeWindow / viewport.zoomX
    const tEnd = viewport.scrollX
    const tStart = tEnd - currentWindow
    const { midY, scaleY: vertScaleY } = getResolutionVerticalMetrics(cssHeight, viewport.zoomY, viewport.offsetY, 1)

    let bestPoint = null
    let minDist = 20 // Hover radius in pixels

    const startIdx = findStartIndex(tStart - 100)
    for (let i = startIdx; i < historyBuffer.length; i++) {
      const p = historyBuffer[i]
      if (p.t > tEnd + 10) break

      // Spatial culling (x coordinates are monotonic since time is monotonic)
      const px = ((p.t - tStart) / currentWindow) * cssWidth
      if (px < mx - 20) continue
      if (px > mx + 20) break

      const effectiveVal = (p.v - viewport.offsetY)
      const py = midY - (effectiveVal * vertScaleY)

      const dist = Math.hypot(mx - px, my - py)
      if (dist < minDist) {
        minDist = dist
        bestPoint = { t: p.t, v: p.v, raw: p.raw ?? null, px, py }
      }
    }

    if (bestPoint) {
      hoverPoint.value = bestPoint
      hoverX.value = bestPoint.px
      hoverY.value = bestPoint.py
    } else {
      hoverPoint.value = null
    }
  } else {
    hoverPoint.value = null
  }
}

function handlePointerUp(e) {
  if (e && activePointerId !== null && e.pointerId !== undefined && e.pointerId !== activePointerId) return
  if (activePointerId !== null) {
    try {
      e?.currentTarget?.releasePointerCapture?.(activePointerId)
    } catch {
      // Ignore if pointer capture was already released
    }
  }
  isDragging.value = false
  activePointerId = null
  hoverPoint.value = null
}

function handlePointerLeave() {
  if (!isDragging.value) {
    hoverPoint.value = null
  }
}

// Helper for binary search in historyBuffer
function findStartIndex(time) {
  let low = 0
  let high = historyBuffer.length - 1
  let result = historyBuffer.length

  while (low <= high) {
    const mid = (low + high) >>> 1
    if (historyBuffer[mid].t >= time) {
      result = mid
      high = mid - 1
    } else {
      low = mid + 1
    }
  }
  return result
}

// Loop
let animFrame = null

// Cached theme colors — updated on mount and theme change, not per-frame
const cachedColors = {
  bg: '#161b22',
  grid: '#30363d',
  gridMinor: 'rgba(255, 255, 255, 0.06)',
  gridMajor: 'rgba(255, 255, 255, 0.09)',
  zeroLine: 'rgba(255, 255, 255, 0.16)',
  boundaryLine: 'rgba(79, 140, 255, 0.22)',
  accentResolution: '#4f8cff',
  accentNoise: '#fb923c',
  textPrimary: '#e4e6ef',
  tickText: '#8b8fa3',
  tickMark: 'rgba(148, 163, 184, 0.42)',
  tickBg: 'rgba(15, 17, 23, 0.82)',
  tickBorder: 'rgba(255, 255, 255, 0.11)',
  tickBorderZero: 'rgba(79, 140, 255, 0.38)'
}

function updateCachedColors() {
  const style = getComputedStyle(document.documentElement)
  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  const hasBg = document.documentElement.classList.contains('has-bg')
  const cardRgb = style.getPropertyValue('--cs-card-rgb').trim() || (isLight ? '255, 255, 255' : '26, 29, 39')

  cachedColors.bg = style.getPropertyValue('--cs-bg-card').trim() || '#161b22'
  cachedColors.grid = style.getPropertyValue('--cs-border').trim() || '#30363d'
  cachedColors.gridMinor = style.getPropertyValue('--cs-grid-color').trim() || (isLight ? 'rgba(0, 0, 0, 0.04)' : 'rgba(255, 255, 255, 0.06)')
  cachedColors.gridMajor = isLight ? 'rgba(15, 23, 42, 0.085)' : 'rgba(255, 255, 255, 0.09)'
  cachedColors.zeroLine = style.getPropertyValue('--cs-grid-line').trim() || (isLight ? 'rgba(15, 23, 42, 0.16)' : 'rgba(255, 255, 255, 0.16)')
  cachedColors.boundaryLine = isLight ? 'rgba(59, 130, 246, 0.22)' : 'rgba(79, 140, 255, 0.22)'
  cachedColors.accentResolution = style.getPropertyValue('--cs-accent-blue').trim() || (isLight ? '#3b82f6' : '#4f8cff')
  cachedColors.accentNoise = style.getPropertyValue('--cs-accent-orange').trim() || (isLight ? '#f59e0b' : '#fb923c')
  cachedColors.textPrimary = style.getPropertyValue('--cs-text-primary').trim() || (isLight ? '#1e293b' : '#e4e6ef')
  cachedColors.tickText = style.getPropertyValue('--cs-viz-text').trim() || (isLight ? '#64748b' : '#8b8fa3')
  cachedColors.tickMark = isLight ? 'rgba(100, 116, 139, 0.48)' : 'rgba(148, 163, 184, 0.42)'
  cachedColors.tickBg = hasBg
    ? `rgba(${cardRgb}, 0.76)`
    : (isLight ? 'rgba(248, 250, 252, 0.88)' : 'rgba(15, 17, 23, 0.82)')
  cachedColors.tickBorder = isLight ? 'rgba(148, 163, 184, 0.28)' : 'rgba(255, 255, 255, 0.11)'
  cachedColors.tickBorderZero = isLight ? 'rgba(59, 130, 246, 0.35)' : 'rgba(79, 140, 255, 0.38)'
}

let themeObserver = null

/**
 * 由 IPC 批次更新同步驱动采集（flush: 'sync' + 引用去重），
 * 彻底消除 rAF 与后端推送频率不一致导致的漏批和重复计批。
 */
function ingestStickBatch(batch) {
  if (!isRunning.value || !props.state?.connected) return
  if (!batch || batch.length === 0 || batch === lastProcessedBatch) return
  lastProcessedBatch = batch

  const now = performance.now()
  if (recordingStartSoftwareMs === null) {
    recordingStartSoftwareMs = now
  }

  const spanMs = lastBatchPerfMs > 0
    ? Math.min(32, Math.max(1, now - lastBatchPerfMs))
    : 8
  lastBatchPerfMs = now

  const axisKey = currentAxis.value.endsWith('x') ? 'x' : 'y'
  const len = batch.length
  const batchEndMs = Math.max(latestSampleTimeMs + 1, now - recordingStartSoftwareMs)
  const batchStartMs = Math.max(latestSampleTimeMs, batchEndMs - spanMs)
  const timePerPoint = (batchEndMs - batchStartMs) / len
  const filterOptions = {
    filterBoundary: enableFilterBoundary.value,
    filterJitter: enableFilterJitter.value,
  }
  const rawBounds = currentAxisRawBounds.value
  let currentST = batchStartMs
  let reachedLimit = false

  for (let i = 0; i < len; i++) {
    if (historyBuffer.length >= MAX_SAMPLES) {
      isRunning.value = false
      reachedLimit = true
      break
    }

    const p = batch[i]
    if (p.t > 0) {
      const tMs = p.t / 1000.0
      if (recordingStartHardwareMs === null) {
        recordingStartHardwareMs = tMs
        currentST = now - recordingStartSoftwareMs
      } else {
        currentST = tMs - recordingStartHardwareMs
      }
    } else {
      currentST += timePerPoint
    }

    if (currentST > latestSampleTimeMs) {
      latestSampleTimeMs = currentST
    }

    const val = p[axisKey]
    // 仅在采样点自身携带逐点原始值时计入 raw 步进，不再用静态 debugAxes 快照伪造批内差分
    const pointRaw = axisKey === 'x' ? p.rawX : p.rawY
    const rawVal = (typeof pointRaw === 'number' && Number.isFinite(pointRaw)) ? pointRaw : null

    if (historyBuffer.length === 0 || currentST >= historyBuffer[historyBuffer.length - 1].t) {
      historyBuffer.push({ t: currentST, v: val, raw: rawVal })
    }

    if (mode.value === 'resolution') {
      uniqueValues.add(val)
      const normBoundary = isNormalizedBoundaryValue(val)
      const delta = normalizedTransitionFilter.push(val, normBoundary, filterOptions)
      if (delta !== null) {
        incrementStepFrequency(normalizedStepCounts, delta)
        normalizedSlidingCounter.push(currentST, delta)
      }

      if (rawVal !== null) {
        const rawBoundary = isRawBoundaryValue(rawVal, rawBounds) || normBoundary
        const rawDelta = rawTransitionFilter.push(rawVal, rawBoundary, filterOptions)
        if (rawDelta !== null) {
          incrementStepFrequency(rawStepCounts, rawDelta, 0)
          rawSlidingCounter.push(currentST, rawDelta)
        }
      }
    } else if (mode.value === 'noise') {
      noiseData.push(val)
      if (noiseData.length > 2000) noiseData.shift()
    }
  }

  lastWindowEndMs = Math.max(lastWindowEndMs, latestSampleTimeMs)

  if (reachedLimit) {
    if (mode.value === 'resolution') {
      pruneSlidingCounters(lastWindowEndMs)
      refreshResolutionStepSummaries(lastWindowEndMs)
    } else {
      refreshNoiseStats()
    }
  }
}

function update(now = performance.now()) {
  const dtMs = lastFrameTime > 0 ? now - lastFrameTime : 16
  lastFrameTime = now

  if (props.state && props.state.connected && isRunning.value) {
    if (recordingStartSoftwareMs === null) {
      recordingStartSoftwareMs = now
    }

    // 连续推进图表时间轴以保持高刷平滑滚动
    sessionTime.value = now - recordingStartSoftwareMs
    lastWindowEndMs = Math.max(lastWindowEndMs, latestSampleTimeMs, sessionTime.value)

    // 将汇总与响应式状态刷新节流到 ~12.5Hz，避免 8KHz/高刷下每帧重复汇总
    if (now - lastSummaryRefreshPerfMs >= SUMMARY_REFRESH_INTERVAL_MS) {
      lastSummaryRefreshPerfMs = now
      if (mode.value === 'resolution') {
        pruneSlidingCounters(lastWindowEndMs)
        refreshResolutionStepSummaries(lastWindowEndMs)
      } else if (mode.value === 'noise') {
        refreshNoiseStats()
      }
    }
  }

  if (stepResolutionViewport(viewport, {
    dtMs,
    cssWidth,
    cssHeight,
    timeWindow,
    autoFollow: autoFollow.value,
    sessionTimeMs: sessionTime.value
  })) {
    syncViewRefs()
  }

  draw()
  animFrame = requestAnimationFrame(update)
}

watch(
  () => (currentAxis.value.startsWith('l') ? props.leftStickBatch : props.rightStickBatch),
  (batch) => {
    ingestStickBatch(batch)
  },
  { deep: false, flush: 'sync' },
)

// Pause/resume rAF loop based on tab visibility
watch(() => props.isActive, (active) => {
  if (active) {
    lastFrameTime = 0
    if (!animFrame) {
      animFrame = requestAnimationFrame(update)
    }
  } else {
    lastFrameTime = 0
    if (animFrame) {
      cancelAnimationFrame(animFrame)
      animFrame = null
    }
  }
})

watch(selectedStepWindowSeconds, () => {
  realignSlidingWindowCutoffs()
  refreshResolutionStepSummaries()
})

watch([useRecentStepWindow, enableRobustGcd, enableMergeAdjacent], () => {
  refreshResolutionStepSummaries()
})

watch([enableFilterBoundary, enableFilterJitter], () => {
  if (mode.value === 'resolution') {
    rebuildStepCountersFromHistory()
  }
})

function drawRoundedRect(c, x, y, w, h, r) {
  const radius = Math.min(r, w / 2, h / 2)
  c.beginPath()
  c.moveTo(x + radius, y)
  c.lineTo(x + w - radius, y)
  c.quadraticCurveTo(x + w, y, x + w, y + radius)
  c.lineTo(x + w, y + h - radius)
  c.quadraticCurveTo(x + w, y + h, x + w - radius, y + h)
  c.lineTo(x + radius, y + h)
  c.quadraticCurveTo(x, y + h, x, y + h - radius)
  c.lineTo(x, y + radius)
  c.quadraticCurveTo(x, y, x + radius, y)
  c.closePath()
}

function drawTickPill(c, { isZero, label, rx, ry, pw, ph, accentColor }) {
  drawRoundedRect(c, rx, ry, pw, ph, 3.5)
  c.fillStyle = cachedColors.tickBg
  c.fill()
  c.lineWidth = 0.75
  c.strokeStyle = isZero ? cachedColors.tickBorderZero : cachedColors.tickBorder
  c.stroke()

  c.fillStyle = isZero ? accentColor : cachedColors.tickText
  c.fillText(label, rx + pw / 2, ry + ph / 2 + 0.5)
}

// Drawing using Canvas API
function draw() {
  const canvas = canvasRef.value
  if (!canvas || cssWidth <= 0 || cssHeight <= 0) return
  const ctx = canvas.getContext('2d')
  if (!ctx) return
  const width = canvas.width
  const height = canvas.height
  const dpr = currentDpr || 1

  const accent = mode.value === 'resolution' ? cachedColors.accentResolution : cachedColors.accentNoise
  const curZoomX = viewport.zoomX
  const curZoomY = viewport.zoomY
  const curScrollX = viewport.scrollX
  const curOffsetY = viewport.offsetY

  ctx.clearRect(0, 0, width, height)

  const scaleLayout = computeResolutionAxisTicks({
    cssWidth,
    cssHeight,
    timeWindow,
    zoomX: curZoomX,
    zoomY: curZoomY,
    scrollX: curScrollX,
    offsetY: curOffsetY
  })

  // 1. 自适应背景网格与基准轴（按 CSS 逻辑像素绘制并对齐半像素）
  ctx.save()
  ctx.scale(dpr, dpr)
  ctx.lineWidth = 1

  ctx.globalAlpha = 0.45
  ctx.strokeStyle = cachedColors.gridMinor
  for (const line of scaleLayout.xGridLines) {
    if (line.isMajor) continue
    const p = Math.round(line.pos) + 0.5
    ctx.beginPath(); ctx.moveTo(p, 0); ctx.lineTo(p, cssHeight); ctx.stroke()
  }
  for (const line of scaleLayout.yGridLines) {
    if (line.isMajor) continue
    const p = Math.round(line.pos) + 0.5
    ctx.beginPath(); ctx.moveTo(0, p); ctx.lineTo(cssWidth, p); ctx.stroke()
  }

  ctx.globalAlpha = 1
  ctx.strokeStyle = cachedColors.gridMajor
  for (const line of scaleLayout.xGridLines) {
    if (!line.isMajor) continue
    const p = Math.round(line.pos) + 0.5
    ctx.beginPath(); ctx.moveTo(p, 0); ctx.lineTo(p, cssHeight); ctx.stroke()
  }
  for (const line of scaleLayout.yGridLines) {
    if (!line.isMajor || line.isZero) continue
    const p = Math.round(line.pos) + 0.5
    ctx.beginPath(); ctx.moveTo(0, p); ctx.lineTo(cssWidth, p); ctx.stroke()
  }

  // ±1.0 满幅度参考虚线
  ctx.strokeStyle = cachedColors.boundaryLine
  ctx.setLineDash([3, 3])
  for (const boundY of [scaleLayout.upperBoundY, scaleLayout.lowerBoundY]) {
    if (boundY >= -2 && boundY <= cssHeight + 2) {
      const p = Math.round(boundY) + 0.5
      ctx.beginPath(); ctx.moveTo(0, p); ctx.lineTo(cssWidth, p); ctx.stroke()
    }
  }

  // 0 中心基准线（虚线强调）
  if (scaleLayout.zeroAxisY >= -2 && scaleLayout.zeroAxisY <= cssHeight + 2) {
    const p = Math.round(scaleLayout.zeroAxisY) + 0.5
    ctx.strokeStyle = cachedColors.zeroLine
    ctx.lineWidth = 1.5
    ctx.setLineDash([5, 5])
    ctx.beginPath(); ctx.moveTo(0, p); ctx.lineTo(cssWidth, p); ctx.stroke()
  }
  ctx.setLineDash([])
  ctx.restore()

  // 2. 波形与采样点数据层（物理像素绘制，保持高频性能）
  if (historyBuffer.length > 0) {
    const currentWindow = timeWindow / curZoomX
    const tEnd = curScrollX
    const tStart = tEnd - currentWindow
    const { midY, scaleY } = getResolutionVerticalMetrics(height, curZoomY, curOffsetY, dpr)

    if (isRunning.value) {
      ctx.fillStyle = accent + '33'
      ctx.fillRect(width - 2, 0, 2, height)
    }

    ctx.strokeStyle = accent
    ctx.fillStyle = accent
    ctx.lineWidth = 1.5
    ctx.lineJoin = 'round'

    const startIdx = findStartIndex(tStart - 100)

    if (graphMode.value === 'line') {
      ctx.beginPath()
      let first = true
      let lastPx = -1
      let lastPy = -1

      for (let i = startIdx; i < historyBuffer.length; i++) {
        const p = historyBuffer[i]
        if (p.t > tEnd + 100) break

        const x = ((p.t - tStart) / currentWindow) * width
        const effectiveVal = (p.v - curOffsetY)
        const y = midY - (effectiveVal * scaleY)

        const px = Math.floor(x)
        const py = Math.floor(y)

        if (!first && px === lastPx && py === lastPy) continue
        lastPx = px
        lastPy = py

        if (first) {
          ctx.moveTo(x, y)
          first = false
        } else {
          ctx.lineTo(x, y)
        }
      }
      ctx.stroke()

      if (isRunning.value && historyBuffer.length > 0) {
        const lastP = historyBuffer[historyBuffer.length - 1]
        if (sessionTime.value > lastP.t && sessionTime.value >= tStart) {
          ctx.beginPath()
          ctx.moveTo(((lastP.t - tStart) / currentWindow) * width, midY - ((lastP.v - curOffsetY) * scaleY))
          ctx.lineTo(((sessionTime.value - tStart) / currentWindow) * width, midY - ((currentValue.value - curOffsetY) * scaleY))
          ctx.stroke()
        }
      }
    } else {
      // 采用与 LatencyPlot 一样的极大优化，拆解 ctx.beginPath/arc() 产生的超量 GPU 带宽堆积，改为直写 fillRect 及像素级合并
      const maxPy = Math.ceil(height) + 10
      if (!window._resPlotCache || window._resPlotCache.length < maxPy) window._resPlotCache = new Int32Array(maxPy * 2)
      const pixelCache = window._resPlotCache
      pixelCache.fill(-1, 0, maxPy)

      for (let i = startIdx; i < historyBuffer.length; i++) {
        const p = historyBuffer[i]
        if (p.t > tEnd + 100) break

        const x = ((p.t - tStart) / currentWindow) * width
        const effectiveVal = (p.v - curOffsetY)
        const y = midY - (effectiveVal * scaleY)

        const px = Math.floor(x)
        const py = Math.floor(y)

        if (py >= 0 && py < maxPy) {
          if (pixelCache[py] === px) continue
          pixelCache[py] = px
        }

        ctx.fillRect(x - 1.5, y - 1.5, 3, 3)
      }
    }

    const lastP = historyBuffer[historyBuffer.length - 1]
    if (lastP && lastP.t >= tStart && lastP.t <= tEnd) {
      const lx = ((lastP.t - tStart) / currentWindow) * width
      const effectiveVal = (lastP.v - curOffsetY)
      const ly = midY - (effectiveVal * scaleY)

      ctx.fillStyle = cachedColors.textPrimary
      ctx.shadowBlur = 4
      ctx.shadowColor = 'rgba(0,0,0,0.5)'
      ctx.beginPath()
      ctx.arc(lx, ly, 4, 0, Math.PI * 2)
      ctx.fill()
      ctx.shadowBlur = 0
    }

    if (graphMode.value === 'point' && hoverPoint.value) {
      const lx = ((hoverPoint.value.t - tStart) / currentWindow) * width
      const effectiveVal = (hoverPoint.value.v - curOffsetY)
      const ly = midY - (effectiveVal * scaleY)

      ctx.fillStyle = cachedColors.accentResolution
      ctx.strokeStyle = '#ffffff'
      ctx.lineWidth = 1.5
      ctx.beginPath()
      ctx.arc(lx, ly, 5, 0, Math.PI * 2)
      ctx.fill()
      ctx.stroke()
    }
  }

  // 3. 动态刻度尺与磨砂数值胶囊层（绘制于波形之上，保证任意缩放下读数清晰）
  ctx.save()
  ctx.scale(dpr, dpr)

  ctx.globalAlpha = 0.45
  ctx.strokeStyle = cachedColors.tickMark
  ctx.lineWidth = 1
  for (const line of scaleLayout.xGridLines) {
    if (line.isMajor || line.pos < 4 || line.pos > cssWidth - 4) continue
    const p = Math.round(line.pos) + 0.5
    ctx.beginPath(); ctx.moveTo(p, cssHeight - 1); ctx.lineTo(p, cssHeight - 3.5); ctx.stroke()
  }
  for (const line of scaleLayout.yGridLines) {
    if (line.isMajor || line.pos < 4 || line.pos > cssHeight - 4) continue
    const p = Math.round(line.pos) + 0.5
    ctx.beginPath(); ctx.moveTo(1, p); ctx.lineTo(3.5, p); ctx.stroke()
  }

  const fontSize = 10
  ctx.font = `600 ${fontSize}px "JetBrains Mono", "Cascadia Code", Consolas, monospace`
  ctx.textAlign = 'center'
  ctx.textBaseline = 'middle'

  let lastRightEdge = -Infinity
  for (const tick of scaleLayout.xTicks) {
    ctx.globalAlpha = tick.alpha
    const snapPos = Math.round(tick.pos) + 0.5
    ctx.strokeStyle = tick.isZero ? cachedColors.accentResolution : cachedColors.tickMark
    ctx.lineWidth = tick.isZero ? 1.5 : 1
    ctx.beginPath(); ctx.moveTo(snapPos, cssHeight - 1); ctx.lineTo(snapPos, cssHeight - 6); ctx.stroke()

    const tw = ctx.measureText(tick.label).width
    const pw = Math.ceil(tw + 8)
    const ph = fontSize + 5
    const rx = Math.round(Math.max(4, Math.min(cssWidth - pw - 4, tick.pos - pw / 2)))
    const ry = cssHeight - 7 - ph

    if (rx < lastRightEdge + 4) continue
    lastRightEdge = rx + pw

    drawTickPill(ctx, {
      isZero: tick.isZero,
      label: tick.label,
      rx,
      ry,
      pw,
      ph,
      accentColor: cachedColors.accentResolution
    })
  }

  let lastBottomEdge = -Infinity
  for (const tick of scaleLayout.yTicks) {
    ctx.globalAlpha = tick.alpha
    const snapPos = Math.round(tick.pos) + 0.5
    ctx.strokeStyle = tick.isZero ? cachedColors.accentResolution : cachedColors.tickMark
    ctx.lineWidth = tick.isZero ? 1.5 : 1
    ctx.beginPath(); ctx.moveTo(1, snapPos); ctx.lineTo(6, snapPos); ctx.stroke()

    const tw = ctx.measureText(tick.label).width
    const pw = Math.ceil(tw + 8)
    const ph = fontSize + 5
    const rx = 8
    const ry = Math.round(Math.max(4, Math.min(cssHeight - ph - 4, tick.pos - ph / 2)))

    if (ry < lastBottomEdge + 4) continue
    lastBottomEdge = ry + ph

    drawTickPill(ctx, {
      isZero: tick.isZero,
      label: tick.label,
      rx,
      ry,
      pw,
      ph,
      accentColor: cachedColors.accentResolution
    })
  }

  ctx.restore()
}

// Resize Handling
let resizeObserver = null

function handleResize() {
  const canvas = canvasRef.value
  if (!canvas) return
  const rect = canvas.getBoundingClientRect()
  const nextWidth = Math.floor(canvas.clientWidth || rect.width)
  const nextHeight = Math.floor(canvas.clientHeight || rect.height)
  if (nextWidth <= 0 || nextHeight <= 0) return

  currentDpr = window.devicePixelRatio || 1
  cssWidth = nextWidth
  cssHeight = nextHeight
  canvas.width = Math.round(cssWidth * currentDpr)
  canvas.height = Math.round(cssHeight * currentDpr)
}

onMounted(() => {
  updateCachedColors()
  handleResize()

  if (canvasRef.value) {
    resizeObserver = new ResizeObserver(() => handleResize())
    resizeObserver.observe(canvasRef.value.parentElement)
  }

  // Watch for theme changes (class on <html> or <body>)
  themeObserver = new MutationObserver(updateCachedColors)
  themeObserver.observe(document.documentElement, { attributes: true, attributeFilter: ['class', 'data-theme'] })

  window.addEventListener('resize', handleResize)
  animFrame = requestAnimationFrame(update)
})

onUnmounted(() => {
  if (animFrame) cancelAnimationFrame(animFrame)
  if (resizeObserver) resizeObserver.disconnect()
  if (themeObserver) themeObserver.disconnect()
  window.removeEventListener('resize', handleResize)
})

</script>
