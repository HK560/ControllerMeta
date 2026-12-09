<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { Crosshair, RotateCcw } from 'lucide-vue-next'

import ButtonDetectionIcon from '../components/ButtonDetectionIcon.vue'
import ButtonToken from '../components/ButtonToken.vue'
import DpadCrosstalkDialog from '../components/DpadCrosstalkDialog.vue'
import {
  buttonDetectionHistoryVersion,
  buttonDetectionPauseReason,
  buttonDetectionStatus,
  clearButtonDetection,
  getButtonDetectionHistoryEntry,
  getButtonDetectionHistoryLength,
  getButtonDetectionSnapshot,
  pauseButtonDetection,
  setButtonDetectionPageActive,
  startButtonDetection,
} from '../composables/useButtonDetection'
import type { AppState } from '../types/ipc'
import type {
  ButtonDetectionEvent,
  ButtonDetectionSample,
  ButtonDetectionSnapshot,
} from '../utils/buttonDetection'
import {
  getPressedButtonTokens,
  getTriggerToken,
  resolveControllerLayout,
  type ButtonTokenPresentation,
} from '../utils/buttonPresentation'

const props = defineProps<{
  state: AppState
}>()

const { t } = useI18n()

const ITEM_HEIGHT = 92
const OVERSCAN = 5
const HISTORY_LIMIT = 2_000
const NEAR_TOP_THRESHOLD = ITEM_HEIGHT * 2
const SNAPSHOT_REFRESH_MS = 100

interface CurrentToken {
  readonly token: ButtonTokenPresentation
  readonly valuePercent?: number
}

interface VisibleHistoryItem {
  readonly index: number
  readonly event: ButtonDetectionEvent
  readonly activeTokens: readonly ButtonTokenPresentation[]
  readonly pressedTokens: readonly ButtonTokenPresentation[]
  readonly releasedTokens: readonly ButtonTokenPresentation[]
}

const historyContainer = ref<HTMLElement | null>(null)
const scrollStart = ref(0)
const containerHeight = ref(0)
const snapshot = ref<ButtonDetectionSnapshot>(getButtonDetectionSnapshot())
const showDpadCrosstalk = ref(false)
let resizeObserver: ResizeObserver | null = null
let snapshotTimer: ReturnType<typeof setInterval> | null = null

const currentLayout = computed(() => resolveControllerLayout(
  props.state.layoutType,
  props.state.profileName,
  props.state.deviceName,
))

const currentTokens = computed<readonly CurrentToken[]>(() => {
  const tokens: CurrentToken[] = getPressedButtonTokens(
    props.state.buttons,
    currentLayout.value,
  ).map(token => ({ token }))

  if (props.state.triggerL > 0) {
    tokens.push({
      token: getTriggerToken('left', currentLayout.value),
      valuePercent: normalizedTriggerPercent(props.state.triggerL),
    })
  }
  if (props.state.triggerR > 0) {
    tokens.push({
      token: getTriggerToken('right', currentLayout.value),
      valuePercent: normalizedTriggerPercent(props.state.triggerR),
    })
  }
  return tokens
})

const historyLength = computed(() => {
  buttonDetectionHistoryVersion.value
  return getButtonDetectionHistoryLength()
})

const visibleHistoryItems = computed<readonly VisibleHistoryItem[]>(() => {
  buttonDetectionHistoryVersion.value
  const length = getButtonDetectionHistoryLength()
  const firstIndex = Math.max(0, Math.floor(scrollStart.value / ITEM_HEIGHT) - OVERSCAN)
  const lastIndex = Math.min(
    length,
    Math.ceil((scrollStart.value + containerHeight.value) / ITEM_HEIGHT) + OVERSCAN,
  )
  const items: VisibleHistoryItem[] = []

  for (let index = firstIndex; index < lastIndex; index += 1) {
    const event = getButtonDetectionHistoryEntry(index)
    if (event !== undefined) {
      items.push({
        index,
        event,
        activeTokens: eventTokens(event),
        pressedTokens: changedTokens(event, 'pressed'),
        releasedTokens: changedTokens(event, 'released'),
      })
    }
  }
  return items
})

const liveActiveCount = computed(() => (
  countSetBits(props.state.buttons)
  + Number(props.state.triggerL > 0)
  + Number(props.state.triggerR > 0)
))

const reportRateText = computed(() => {
  const reportRate = props.state.reportRate
  return Number.isFinite(reportRate) && reportRate > 0
    ? `${Math.round(props.state.reportRate)} Hz`
    : '--'
})

const pauseReasonKey = computed(() => {
  switch (buttonDetectionPauseReason.value) {
    case 'disconnected':
      return 'button_detection.pause_reason_disconnected'
    case 'device_changed':
      return 'button_detection.pause_reason_device_changed'
    case 'view_left':
      return 'button_detection.pause_reason_view_left'
    default:
      return ''
  }
})


function normalizedTriggerPercent(value: number): number {
  if (!Number.isFinite(value)) {
    return 0
  }
  return Math.min(100, Math.max(0, value * 100))
}

function countSetBits(value: number): number {
  let bits = value >>> 0
  let count = 0
  while (bits !== 0) {
    bits = (bits & (bits - 1)) >>> 0
    count += 1
  }
  return count
}

function lifecycleDeviceKey(): string {
  if (props.state.selectedDeviceId) {
    return `selected:${props.state.selectedDeviceId}`
  }
  const name = props.state.deviceName ?? ''
  const profile = props.state.profileName ?? ''
  return `name:${name.length}:${name}|profile:${profile.length}:${profile}`
}

function currentSample(): ButtonDetectionSample {
  return {
    connected: props.state.connected,
    deviceKey: lifecycleDeviceKey(),
    buttons: props.state.buttons >>> 0,
    triggerL: props.state.triggerL,
    triggerR: props.state.triggerR,
    layout: currentLayout.value,
  }
}

function refreshSnapshot(): void {
  snapshot.value = getButtonDetectionSnapshot()
}

function handleStart(): void {
  if (!props.state.connected) {
    return
  }
  startButtonDetection(currentSample())
  refreshSnapshot()
}

function handlePause(): void {
  pauseButtonDetection()
  refreshSnapshot()
}

function handleClear(): void {
  clearButtonDetection(currentSample())
  refreshSnapshot()
}

function handleHistoryScroll(event: Event): void {
  scrollStart.value = (event.currentTarget as HTMLElement).scrollTop
}

function updateContainerHeight(): void {
  containerHeight.value = historyContainer.value?.clientHeight ?? 0
}

function eventTokens(event: ButtonDetectionEvent): readonly ButtonTokenPresentation[] {
  const tokens = [...getPressedButtonTokens(event.state.buttons, event.layout)]
  if (event.state.triggerLPressed) {
    tokens.push(getTriggerToken('left', event.layout))
  }
  if (event.state.triggerRPressed) {
    tokens.push(getTriggerToken('right', event.layout))
  }
  return tokens
}

function changedTokens(
  event: ButtonDetectionEvent,
  change: 'pressed' | 'released',
): readonly ButtonTokenPresentation[] {
  const buttonMask = change === 'pressed' ? event.pressedButtons : event.releasedButtons
  const tokens = [...getPressedButtonTokens(buttonMask, event.layout)]
  if (event.triggerLChange === change) {
    tokens.push(getTriggerToken('left', event.layout))
  }
  if (event.triggerRChange === change) {
    tokens.push(getTriggerToken('right', event.layout))
  }
  return tokens
}

function formatElapsed(milliseconds: number): string {
  if (milliseconds < 1_000) {
    return `${Math.round(milliseconds)} ms`
  }
  return `${(milliseconds / 1_000).toFixed(milliseconds < 10_000 ? 2 : 1)} s`
}

function formatDuration(milliseconds: number): string {
  if (milliseconds < 1_000) {
    return `${Math.round(milliseconds)} ms`
  }
  const totalSeconds = milliseconds / 1_000
  if (totalSeconds < 60) {
    return `${totalSeconds.toFixed(1)} s`
  }
  const minutes = Math.floor(totalSeconds / 60)
  const seconds = Math.floor(totalSeconds % 60)
  return `${minutes}:${String(seconds).padStart(2, '0')}`
}

function formatAbsoluteTime(timestampEpochMs: number): string {
  const date = new Date(timestampEpochMs)
  return [
    String(date.getHours()).padStart(2, '0'),
    String(date.getMinutes()).padStart(2, '0'),
    String(date.getSeconds()).padStart(2, '0'),
  ].join(':') + `.${String(date.getMilliseconds()).padStart(3, '0')}`
}

watch(buttonDetectionHistoryVersion, async () => {
  refreshSnapshot()
  if (scrollStart.value > NEAR_TOP_THRESHOLD) {
    return
  }
  await nextTick()
  if (historyContainer.value !== null) {
    historyContainer.value.scrollTop = 0
    scrollStart.value = 0
  }
})

watch(buttonDetectionStatus, refreshSnapshot)

onMounted(() => {
  setButtonDetectionPageActive(true)
  updateContainerHeight()
  if (historyContainer.value !== null) {
    resizeObserver = new ResizeObserver(updateContainerHeight)
    resizeObserver.observe(historyContainer.value)
  }
  snapshotTimer = setInterval(refreshSnapshot, SNAPSHOT_REFRESH_MS)
})

onUnmounted(() => {
  setButtonDetectionPageActive(false)
  resizeObserver?.disconnect()
  if (snapshotTimer !== null) {
    clearInterval(snapshotTimer)
  }
})
</script>

<template>
  <div
    data-button-detection-page
    class="h-full min-h-0 overflow-hidden flex flex-col gap-4"
  >
    <header class="cs-card flex flex-wrap items-center justify-between gap-4 p-4 shrink-0">
      <div class="flex min-w-0 items-center gap-4">
        <ButtonDetectionIcon class="h-7 w-7 text-(--cs-accent-blue) shrink-0 ml-1" />
        <div class="min-w-0">
          <h1 class="text-base font-bold tracking-tight text-(--cs-text-primary)">
            {{ t('button_detection.title') }}
          </h1>
          <p class="mt-1 text-xs text-(--cs-text-secondary)">
            {{ t('button_detection.description') }}
          </p>
        </div>
      </div>

      <div class="flex items-center gap-4">
        <!-- Status / Instructions -->
        <div class="flex items-center gap-2">
          <!-- Disconnected -->
          <div v-if="!state.connected" class="flex items-center gap-1.5 ml-1">
            <span class="relative flex h-2 w-2">
              <span class="relative inline-flex rounded-full h-2 w-2 bg-(--cs-accent-red)"></span>
            </span>
            <span class="text-xs font-bold text-(--cs-accent-red) uppercase tracking-tighter">
              {{ t('button_detection.disconnected') }}
            </span>
          </div>

          <!-- Connected -->
          <template v-else>
            <!-- Recording -->
            <div v-if="buttonDetectionStatus === 'recording'" class="flex items-center gap-1.5 ml-1">
              <span class="relative flex h-2 w-2">
                <span class="animate-ping absolute inline-flex h-full w-full rounded-full bg-(--cs-accent-red) opacity-75"></span>
                <span class="relative inline-flex rounded-full h-2 w-2 bg-(--cs-accent-red)"></span>
              </span>
              <span class="text-xs font-bold text-(--cs-accent-red) uppercase tracking-tighter">
                {{ t('button_detection.status_recording') }}
              </span>
            </div>

            <!-- Paused -->
            <div v-else-if="buttonDetectionStatus === 'paused'" class="flex items-center gap-1.5 ml-1">
              <span class="relative flex h-2 w-2">
                <span class="relative inline-flex rounded-full h-2 w-2 bg-(--cs-accent-orange)"></span>
              </span>
              <span class="text-xs font-bold text-(--cs-accent-orange) uppercase tracking-tighter flex items-center gap-1.5">
                <span>{{ t('button_detection.status_paused') }}</span>
                <span v-if="pauseReasonKey" class="rounded bg-(--cs-accent-orange)/10 px-1.5 py-0.5 text-[10px] normal-case font-medium">
                  {{ t(pauseReasonKey) }}
                </span>
              </span>
            </div>

            <!-- Idle / Ready -->
            <div v-else class="flex items-center gap-1.5 ml-1">
              <span class="relative flex h-2 w-2">
                <span class="relative inline-flex rounded-full h-2 w-2 bg-(--cs-text-secondary)"></span>
              </span>
              <span class="text-xs font-bold text-(--cs-text-secondary) uppercase tracking-tighter">
                {{ t('button_detection.status_idle') }}
              </span>
            </div>
          </template>
        </div>

        <!-- Action Buttons -->
        <div class="flex items-center gap-2 border-l border-(--cs-border) pl-4">
          <button
            v-if="buttonDetectionStatus !== 'recording'"
            data-gp-focusable
            type="button"
            :disabled="!state.connected"
            class="px-4 py-2 rounded-xl flex items-center gap-2 transition-all font-bold text-xs uppercase tracking-wider bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20 disabled:cursor-not-allowed disabled:opacity-40"
            @click="handleStart"
          >
            <div class="w-2 h-2 rounded-full bg-white/50"></div>
            {{ t(buttonDetectionStatus === 'paused' ? 'button_detection.continue' : 'button_detection.start') }}
          </button>
          <button
            v-else
            data-gp-focusable
            type="button"
            class="px-4 py-2 rounded-xl flex items-center gap-2 transition-all font-bold text-xs uppercase tracking-wider bg-(--cs-accent-orange) text-white shadow-lg shadow-orange-900/20"
            @click="handlePause"
          >
            <div class="w-2 h-2 rounded-full bg-white animate-pulse"></div>
            {{ t('button_detection.pause') }}
          </button>
        </div>

        <button
          data-gp-focusable
          type="button"
          class="px-3 py-1.5 text-xs font-bold uppercase tracking-wider rounded-lg bg-(--cs-bg-primary)/60 border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-primary) hover:text-(--cs-text-primary) transition-colors flex items-center gap-2"
          @click="handleClear"
        >
          <RotateCcw class="h-3.5 w-3.5" />
          {{ t('button_detection.clear') }}
        </button>

        <!-- Dpad Crosstalk Entry -->
        <div class="flex items-center gap-2 border-l border-(--cs-border) pl-4">
          <button
            data-dpad-crosstalk-entry
            data-gp-focusable
            type="button"
            class="flex items-center gap-2 rounded-lg border border-(--cs-accent-blue)/30 bg-(--cs-accent-blue)/10 px-3 py-1.5 text-xs font-bold text-(--cs-accent-blue) transition-colors hover:bg-(--cs-accent-blue)/18"
            @click="showDpadCrosstalk = true"
          >
            <Crosshair class="size-3.5" />
            {{ t('button_detection.dpad_crosstalk_entry') }}
          </button>
        </div>
      </div>
    </header>

    <div class="grid min-h-0 flex-1 grid-cols-1 grid-rows-[minmax(0,1fr)_minmax(160px,35%)] gap-4 min-[900px]:grid-cols-[minmax(0,1fr)_minmax(220px,280px)] min-[900px]:grid-rows-1">
      <section class="cs-card flex min-h-0 min-w-0 flex-col overflow-hidden p-0">
        <div data-current-input class="shrink-0 border-b border-(--cs-border) p-4">
          <div class="flex flex-wrap items-start justify-between gap-3">
            <div>
              <h2 class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                {{ t('button_detection.current_input') }}
              </h2>
              <div class="mt-2 flex flex-wrap items-center gap-2 text-[10px] text-(--cs-text-secondary)">
                <span>{{ state.deviceName || t('button_detection.unknown_device') }}</span>
                <span class="opacity-40">·</span>
                <span>{{ state.profileName || t('button_detection.unknown_profile') }}</span>
                <span class="opacity-40">·</span>
                <span class="uppercase">{{ currentLayout }}</span>
              </div>
            </div>
            <span class="rounded-md bg-(--cs-bg-primary)/70 px-2 py-1 text-[10px] text-(--cs-text-secondary)">
              {{ liveActiveCount }} {{ t('button_detection.active_inputs') }}
            </span>
          </div>
          <div class="mt-4 flex min-h-10 flex-wrap items-center gap-2">
            <ButtonToken
              v-for="item in currentTokens"
              :key="item.token.key"
              :token="item.token"
              :value-percent="item.valuePercent"
            />
            <span v-if="currentTokens.length === 0" class="text-sm italic text-(--cs-text-secondary)">
              {{ t('button_detection.no_input') }}
            </span>
          </div>
        </div>

        <div class="flex shrink-0 items-center justify-between gap-3 border-b border-(--cs-border) px-4 py-3">
          <h2 class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">
            {{ t('button_detection.timeline') }}
          </h2>
          <span class="text-[10px] text-(--cs-text-secondary)">
            {{ t('button_detection.history_limit_hint', { count: historyLength, limit: HISTORY_LIMIT }) }}
          </span>
        </div>

        <div
          ref="historyContainer"
          data-button-history
          class="cs-scrollbar relative min-h-0 flex-1 overflow-y-auto"
          @scroll="handleHistoryScroll"
        >
          <div class="relative w-full" :style="{ height: `${historyLength * ITEM_HEIGHT}px` }">
            <article
              v-for="item in visibleHistoryItems"
              :key="item.event.id"
              class="absolute left-0 right-0 flex h-[92px] flex-col justify-center gap-2 border-b border-(--cs-border)/60 px-4 py-2 hover:bg-(--cs-bg-primary)/35"
              :style="{ top: `${item.index * ITEM_HEIGHT}px` }"
            >
              <div class="flex min-w-0 items-center justify-between gap-3">
                <div class="flex min-w-0 flex-wrap items-center gap-1.5">
                  <ButtonToken
                    v-for="token in item.activeTokens"
                    :key="token.key"
                    :token="token"
                    compact
                  />
                  <span v-if="item.activeTokens.length === 0" class="text-xs italic text-(--cs-text-secondary)">
                    {{ t('button_detection.no_input') }}
                  </span>
                </div>
                <div class="shrink-0 text-right cs-mono">
                  <div class="text-xs font-bold text-(--cs-text-primary)">
                    {{ formatElapsed(item.event.elapsedMs) }}
                  </div>
                  <div class="mt-0.5 text-[9px] text-(--cs-text-secondary)">
                    {{ formatAbsoluteTime(item.event.timestampEpochMs) }}
                  </div>
                </div>
              </div>
              <div class="flex min-w-0 flex-wrap items-center gap-x-3 gap-y-1 text-[9px]">
                <div v-if="item.pressedTokens.length" class="flex items-center gap-1 text-(--cs-accent-green)">
                  <span class="font-bold">{{ t('button_detection.pressed') }}</span>
                  <ButtonToken
                    v-for="token in item.pressedTokens"
                    :key="`pressed-${token.key}`"
                    :token="token"
                    compact
                  />
                </div>
                <div v-if="item.releasedTokens.length" class="flex items-center gap-1 text-(--cs-accent-red)">
                  <span class="font-bold">{{ t('button_detection.released') }}</span>
                  <ButtonToken
                    v-for="token in item.releasedTokens"
                    :key="`released-${token.key}`"
                    :token="token"
                    compact
                  />
                </div>
              </div>
            </article>
          </div>
          <div
            v-if="historyLength === 0"
            class="absolute inset-0 flex items-center justify-center p-6 text-center text-sm italic text-(--cs-text-secondary)"
          >
            {{ t('button_detection.empty_history') }}
          </div>
        </div>
      </section>

      <aside class="cs-scrollbar min-h-0 overflow-y-auto">
        <div class="grid grid-cols-2 gap-3 min-[900px]:grid-cols-1">
          <div data-button-stat="active-count" class="cs-card p-4">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ t('button_detection.stat_active_count') }}
            </div>
            <div class="mt-2 text-2xl font-black cs-mono text-(--cs-accent-blue)">{{ liveActiveCount }}</div>
          </div>
          <div data-button-stat="frequency" class="cs-card p-4">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ t('button_detection.stat_frequency') }}
            </div>
            <div class="mt-2 text-2xl font-black cs-mono text-(--cs-text-primary)">{{ snapshot.frequencyHz.toFixed(1) }} Hz</div>
          </div>
          <div data-button-stat="report-rate" class="cs-card p-4">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ t('button_detection.stat_report_rate') }}
            </div>
            <div class="mt-2 text-2xl font-black cs-mono text-(--cs-text-primary)">{{ reportRateText }}</div>
          </div>
          <div data-button-stat="total" class="cs-card p-4">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ t('button_detection.stat_total') }}
            </div>
            <div class="mt-2 text-2xl font-black cs-mono text-(--cs-text-primary)">{{ snapshot.totalChanges }}</div>
          </div>
          <div data-button-stat="peak" class="cs-card p-4">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ t('button_detection.stat_peak') }}
            </div>
            <div class="mt-2 text-2xl font-black cs-mono text-(--cs-accent-orange)">{{ snapshot.peakActiveCount }}</div>
          </div>
          <div data-button-stat="duration" class="cs-card p-4">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ t('button_detection.stat_duration') }}
            </div>
            <div class="mt-2 text-2xl font-black cs-mono text-(--cs-text-primary)">{{ formatDuration(snapshot.activeDurationMs) }}</div>
          </div>
        </div>
      </aside>
    </div>

    <DpadCrosstalkDialog
      v-if="showDpadCrosstalk"
      :sample="currentSample()"
      @close="showDpadCrosstalk = false"
    />
  </div>
</template>
