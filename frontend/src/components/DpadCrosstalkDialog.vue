<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, watch, type CSSProperties } from 'vue'
import { ChevronDown, ChevronLeft, ChevronRight, ChevronUp, Play, RotateCcw, X } from 'lucide-vue-next'
import { useI18n } from 'vue-i18n'

import {
  dpadCrosstalkStatus,
  dpadCrosstalkVersion,
  getDpadCrosstalkHistoryEntry,
  getDpadCrosstalkSnapshot,
  resetDpadCrosstalkDetection,
  startDpadCrosstalkDetection,
  stopDpadCrosstalkDetection,
} from '../composables/useButtonDetection'
import type { ButtonDetectionSample, DpadCrosstalkEntry, DpadDirection } from '../utils/buttonDetection'
import {
  DPAD_CROSSTALK_MAX_TARGET,
  DPAD_DIRECTIONS,
  normalizeDpadCrosstalkTarget,
  resolveDpadDirection,
} from '../utils/buttonDetection'
import { CM_BTN } from '../utils/GamepadButtons'
import CsSelect from './CsSelect.vue'
import SquishSwitch from './SquishSwitch.vue'

const props = defineProps<{
  sample: ButtonDetectionSample
}>()

const emit = defineEmits<{
  close: []
}>()

const { t } = useI18n()
const dialogRoot = ref<HTMLElement | null>(null)
const historyContainer = ref<HTMLElement | null>(null)
const initialSnapshot = getDpadCrosstalkSnapshot()
const STORAGE_KEY_TARGET = 'dpad-crosstalk-target'
const STORAGE_KEY_INCLUDE_DIAGONALS = 'dpad-crosstalk-include-diagonals'
const STORAGE_KEY_INDEPENDENT_COUNTING = 'dpad-crosstalk-independent-counting'

function loadSavedTarget(): number {
  try {
    const saved = localStorage.getItem(STORAGE_KEY_TARGET)
    if (saved !== null) {
      const parsed = Number(saved)
      if (Number.isFinite(parsed) && parsed > 0) {
        return normalizeDpadCrosstalkTarget(parsed)
      }
    }
  } catch (e) {
    console.error('Failed to load dpad crosstalk target:', e)
  }
  return initialSnapshot.target
}

function loadSavedIncludeDiagonals(): boolean {
  try {
    const saved = localStorage.getItem(STORAGE_KEY_INCLUDE_DIAGONALS)
    if (saved !== null) {
      return saved === 'true'
    }
  } catch (e) {
    console.error('Failed to load dpad crosstalk include diagonals:', e)
  }
  return true
}

function loadSavedIndependentCounting(): boolean {
  try {
    return localStorage.getItem(STORAGE_KEY_INDEPENDENT_COUNTING) === 'true'
  } catch (e) {
    console.error('Failed to load dpad crosstalk independent counting:', e)
    return false
  }
}

const targetInput = ref(String(loadSavedTarget()))
const includeDiagonals = ref(loadSavedIncludeDiagonals())
const independentCounting = ref(loadSavedIndependentCounting())

const TARGET_OPTIONS = [
  { label: '40', value: 40 },
  { label: '80', value: 80 },
  { label: '120', value: 120 },
  { label: '200', value: 200 },
  { label: '360', value: 360 },
]

const snapshot = computed(() => {
  dpadCrosstalkVersion.value
  return getDpadCrosstalkSnapshot()
})

const historyRows = computed<readonly (readonly (DpadCrosstalkEntry | undefined)[])[]>(() => {
  dpadCrosstalkVersion.value
  const rows: (DpadCrosstalkEntry | undefined)[][] = []
  for (let index = 0; index < snapshot.value.total; index += 4) {
    rows.push(Array.from({ length: 4 }, (_, offset) => (
      getDpadCrosstalkHistoryEntry(index + offset)
    )))
  }
  return rows
})

const currentDirection = computed(() => resolveDpadDirection(props.sample.buttons))

const displayedDirections = computed(() => (
  includeDiagonals.value
    ? DPAD_DIRECTIONS
    : DPAD_DIRECTIONS.filter(direction => !direction.includes('-'))
))

const directionColors: Record<DpadDirection, string> = {
  up: 'var(--cs-accent-blue)',
  down: 'var(--cs-accent-orange)',
  left: 'var(--cs-accent-purple)',
  right: 'var(--cs-accent-green)',
  'up-left': 'color-mix(in srgb, var(--cs-accent-purple) 55%, var(--cs-accent-blue))',
  'up-right': 'color-mix(in srgb, var(--cs-accent-blue) 55%, var(--cs-accent-green))',
  'down-left': 'color-mix(in srgb, var(--cs-accent-orange) 55%, var(--cs-accent-red))',
  'down-right': 'color-mix(in srgb, var(--cs-accent-green) 45%, var(--cs-accent-orange))',
}

function directionLabel(direction: DpadDirection): string {
  return t(`button_detection.dpad_direction_${direction.replace('-', '_')}`)
}

function directionStyle(direction: DpadDirection): CSSProperties {
  const color = directionColors[direction]
  return {
    color,
    borderColor: `color-mix(in srgb, ${color} 42%, transparent)`,
    backgroundColor: `color-mix(in srgb, ${color} 12%, transparent)`,
  }
}

function historyCellBgStyle(direction?: DpadDirection): CSSProperties | undefined {
  if (!direction) {
    return undefined
  }
  const color = directionColors[direction]
  return {
    backgroundColor: `color-mix(in srgb, ${color} 20%, transparent)`,
  }
}

function statHeaderStyle(direction: DpadDirection): CSSProperties {
  const color = directionColors[direction]
  return {
    color,
    backgroundColor: `color-mix(in srgb, ${color} 10%, transparent)`,
  }
}

function statBodyStyle(direction: DpadDirection): CSSProperties {
  const color = directionColors[direction]
  return {
    backgroundColor: `color-mix(in srgb, ${color} 20%, transparent)`,
  }
}

function isPressed(mask: number): boolean {
  return (props.sample.buttons & mask) !== 0
}

function normalizedTarget(): number {
  const raw = String(targetInput.value ?? '').trim()
  const value = raw === '' ? Number.NaN : Number(raw)
  const normalized = normalizeDpadCrosstalkTarget(value)
  targetInput.value = String(normalized)
  try {
    localStorage.setItem(STORAGE_KEY_TARGET, String(normalized))
  } catch (e) {
    console.error('Failed to save dpad crosstalk target:', e)
  }
  return normalized
}

function handleStart(): void {
  if (!props.sample.connected) {
    return
  }
  startDpadCrosstalkDetection(
    props.sample, normalizedTarget(), includeDiagonals.value, undefined, independentCounting.value,
  )
}

function handleReset(): void {
  resetDpadCrosstalkDetection()
}

function handleIncludeDiagonalsChange(): void {
  try {
    localStorage.setItem(STORAGE_KEY_INCLUDE_DIAGONALS, String(includeDiagonals.value))
  } catch (e) {
    console.error('Failed to save dpad crosstalk include diagonals:', e)
  }
  resetDpadCrosstalkDetection()
}

function handleIndependentCountingChange(): void {
  try {
    localStorage.setItem(STORAGE_KEY_INDEPENDENT_COUNTING, String(independentCounting.value))
  } catch (e) {
    console.error('Failed to save dpad crosstalk independent counting:', e)
  }
  resetDpadCrosstalkDetection()
}

function close(): void {
  stopDpadCrosstalkDetection()
  emit('close')
}

function formatElapsed(elapsedMs: number | null): string {
  if (elapsedMs === null) {
    return '--'
  }
  return elapsedMs < 1_000
    ? `${elapsedMs.toFixed(1)} ms`
    : `${(elapsedMs / 1_000).toFixed(2)} s`
}

watch(dpadCrosstalkVersion, async () => {
  await nextTick()
  if (historyContainer.value !== null) {
    historyContainer.value.scrollTop = historyContainer.value.scrollHeight
  }
})

onMounted(async () => {
  await nextTick()
  dialogRoot.value?.focus()
})

onUnmounted(stopDpadCrosstalkDetection)
</script>

<template>
  <Teleport to="body">
    <Transition name="dialog" appear>
      <div
        ref="dialogRoot"
        data-dpad-crosstalk-dialog
        class="fixed inset-0 z-100 flex items-center justify-center p-4"
        role="dialog"
        aria-modal="true"
        aria-labelledby="dpad-crosstalk-title"
        tabindex="-1"
        @keydown.esc.stop="close"
      >
        <div class="absolute inset-0 bg-black/55 backdrop-blur-sm" @click="close" />

        <section
          data-gp-zone="modal"
          class="cs-dialog-panel relative z-10 flex h-[min(720px,calc(100vh-2rem))] w-full max-w-5xl flex-col overflow-hidden rounded-2xl border border-(--cs-border) bg-(--cs-bg-card) shadow-2xl"
          @click.stop
        >
          <header class="flex shrink-0 items-start justify-between gap-4 border-b border-(--cs-border) px-5 py-4">
            <div>
              <h2 id="dpad-crosstalk-title" class="text-base font-bold text-(--cs-text-primary)">
                {{ t('button_detection.dpad_crosstalk_title') }}
              </h2>
              <p class="mt-1 text-xs text-(--cs-text-secondary)">
                {{ t('button_detection.dpad_crosstalk_description') }}
              </p>
            </div>
            <button
              data-gp-focusable
              type="button"
              class="rounded-lg p-2 text-(--cs-text-secondary) transition-colors hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)"
              :aria-label="t('button_detection.dpad_close')"
              @click="close"
            >
              <X class="size-4" />
            </button>
          </header>

          <div class="grid min-h-0 flex-1 grid-cols-[220px_minmax(0,1fr)] overflow-hidden max-[760px]:grid-cols-1 max-[760px]:overflow-y-auto">
            <aside class="flex flex-col items-center justify-center gap-5 border-r border-(--cs-border) p-5 max-[760px]:border-r-0 max-[760px]:border-b">
              <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                {{ t('button_detection.dpad_current_state') }}
              </h3>

              <div class="grid size-40 grid-cols-3 grid-rows-3 gap-1" aria-hidden="true">
                <div
                  class="col-start-2 row-start-1 flex items-center justify-center rounded-t-xl border border-(--cs-border) bg-(--cs-bg-primary)/70 text-(--cs-text-secondary) transition-colors"
                  :class="isPressed(CM_BTN.UP) ? 'border-(--cs-accent-blue)! bg-(--cs-accent-blue)/25! text-(--cs-accent-blue)!' : ''"
                >
                  <ChevronUp class="size-5" />
                </div>
                <div
                  class="col-start-1 row-start-2 flex items-center justify-center rounded-l-xl border border-(--cs-border) bg-(--cs-bg-primary)/70 text-(--cs-text-secondary) transition-colors"
                  :class="isPressed(CM_BTN.LEFT) ? 'border-(--cs-accent-blue)! bg-(--cs-accent-blue)/25! text-(--cs-accent-blue)!' : ''"
                >
                  <ChevronLeft class="size-5" />
                </div>
                <div class="col-start-2 row-start-2 rounded-md border border-(--cs-border) bg-(--cs-bg-primary)" />
                <div
                  class="col-start-3 row-start-2 flex items-center justify-center rounded-r-xl border border-(--cs-border) bg-(--cs-bg-primary)/70 text-(--cs-text-secondary) transition-colors"
                  :class="isPressed(CM_BTN.RIGHT) ? 'border-(--cs-accent-blue)! bg-(--cs-accent-blue)/25! text-(--cs-accent-blue)!' : ''"
                >
                  <ChevronRight class="size-5" />
                </div>
                <div
                  class="col-start-2 row-start-3 flex items-center justify-center rounded-b-xl border border-(--cs-border) bg-(--cs-bg-primary)/70 text-(--cs-text-secondary) transition-colors"
                  :class="isPressed(CM_BTN.DOWN) ? 'border-(--cs-accent-blue)! bg-(--cs-accent-blue)/25! text-(--cs-accent-blue)!' : ''"
                >
                  <ChevronDown class="size-5" />
                </div>
              </div>

              <div class="min-h-8 text-center">
                <span
                  v-if="currentDirection"
                  class="inline-flex rounded-lg border px-3 py-1.5 text-sm font-bold"
                  :style="directionStyle(currentDirection)"
                >
                  {{ directionLabel(currentDirection) }}
                </span>
                <span v-else class="text-sm text-(--cs-text-secondary)">
                  {{ t('button_detection.dpad_neutral') }}
                </span>
              </div>
            </aside>

            <div class="flex min-h-0 flex-col p-5">
              <div class="flex shrink-0 flex-wrap items-end gap-3">
                <div class="flex w-36 flex-col gap-1.5">
                  <label for="dpad-crosstalk-target" class="text-xs font-medium text-(--cs-text-secondary)">
                    {{ t('button_detection.dpad_target_count') }}
                  </label>
                  <CsSelect
                    id="dpad-crosstalk-target"
                    v-model="targetInput"
                    data-dpad-target-select
                    :options="TARGET_OPTIONS"
                    :editable="true"
                    type="number"
                    input-class="cs-mono"
                    :min="1"
                    :max="DPAD_CROSSTALK_MAX_TARGET"
                    step="1"
                    :disabled="dpadCrosstalkStatus === 'recording'"
                    :z-index="150"
                    class="w-full"
                    @blur="normalizedTarget"
                    @change="normalizedTarget"
                  />
                </div>

                <div class="flex h-9 items-center">
                  <SquishSwitch
                    v-model="includeDiagonals"
                    data-dpad-diagonal-toggle
                    size="sm"
                    :disabled="dpadCrosstalkStatus === 'recording'"
                    :label="t('button_detection.dpad_include_diagonals')"
                    label-class="text-xs text-(--cs-text-secondary)"
                    @change="handleIncludeDiagonalsChange"
                  />
                </div>

                <div class="flex h-9 items-center">
                  <SquishSwitch
                    v-model="independentCounting"
                    data-dpad-independent-toggle
                    size="sm"
                    :disabled="includeDiagonals || dpadCrosstalkStatus === 'recording'"
                    :label="t('button_detection.dpad_independent_counting')"
                    label-class="text-xs text-(--cs-text-secondary)"
                    @change="handleIndependentCountingChange"
                  />
                </div>

                <button
                  data-gp-focusable
                  type="button"
                  :disabled="!sample.connected || dpadCrosstalkStatus === 'recording'"
                  class="flex h-9 items-center gap-2 rounded-lg bg-(--cs-accent-blue) px-4 text-xs font-bold text-white transition-opacity hover:opacity-90 disabled:cursor-not-allowed disabled:opacity-40"
                  @click="handleStart"
                >
                  <Play class="size-3.5" />
                  {{ t('common.start') }}
                </button>
                <button
                  data-gp-focusable
                  type="button"
                  class="flex h-9 items-center gap-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 px-4 text-xs font-bold text-(--cs-text-primary) transition-colors hover:bg-(--cs-bg-card-hover)"
                  @click="handleReset"
                >
                  <RotateCcw class="size-3.5" />
                  {{ t('common.reset') }}
                </button>

                <span
                  class="ml-auto rounded-lg border px-3 py-2 text-xs font-bold"
                  :class="{
                    'border-(--cs-accent-red)/30 bg-(--cs-accent-red)/10 text-(--cs-accent-red)': dpadCrosstalkStatus === 'recording',
                    'border-(--cs-accent-green)/30 bg-(--cs-accent-green)/10 text-(--cs-accent-green)': dpadCrosstalkStatus === 'complete',
                    'border-(--cs-border) bg-(--cs-bg-primary)/45 text-(--cs-text-secondary)': dpadCrosstalkStatus === 'idle',
                  }"
                >
                  {{ t(`button_detection.dpad_status_${dpadCrosstalkStatus}`) }} · {{ snapshot.total }} / {{ snapshot.target }}
                </span>
              </div>

              <div class="mt-4 flex min-h-0 flex-1 flex-col overflow-hidden rounded-xl border border-(--cs-border)">
                <div class="shrink-0 border-b border-(--cs-border) bg-(--cs-bg-primary)/45 px-3 py-2 text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                  {{ t('button_detection.dpad_history') }}
                </div>
                <div ref="historyContainer" data-dpad-history class="cs-scrollbar relative min-h-48 flex-1 overflow-y-auto">
                  <table v-if="snapshot.total" class="w-full table-fixed border-collapse">
                    <tbody>
                      <tr v-for="(row, rowIndex) in historyRows" :key="rowIndex">
                        <td
                          v-for="(entry, columnIndex) in row"
                          :key="columnIndex"
                          class="h-16 border-b border-r border-(--cs-border)/60 p-2 align-middle transition-colors last:border-r-0"
                          :style="historyCellBgStyle(entry?.direction)"
                        >
                          <div v-if="entry" class="flex items-center gap-2">
                            <span class="w-6 shrink-0 text-right text-[10px] cs-mono text-(--cs-text-secondary)">
                              {{ entry.id }}
                            </span>
                            <div class="min-w-0">
                              <div class="truncate text-xs font-bold" :style="{ color: directionColors[entry.direction] }">
                                {{ directionLabel(entry.direction) }}
                              </div>
                              <div class="mt-1 text-[10px] cs-mono text-(--cs-text-secondary)">
                                {{ formatElapsed(entry.elapsedMs) }}
                              </div>
                            </div>
                          </div>
                        </td>
                      </tr>
                    </tbody>
                  </table>
                  <div v-else class="absolute inset-0 flex items-center justify-center p-6 text-center text-sm text-(--cs-text-secondary)">
                    {{ t('button_detection.dpad_empty_history') }}
                  </div>
                </div>
              </div>
            </div>
          </div>

          <div class="shrink-0 border-t border-(--cs-border) px-5 py-4">
            <div class="cs-scrollbar overflow-x-auto rounded-xl border border-(--cs-border)">
              <table
                data-dpad-statistics
                class="w-full table-fixed border-collapse text-center"
                :class="includeDiagonals ? 'min-w-180' : 'min-w-100'"
              >
                <thead class="bg-(--cs-bg-primary)/60">
                  <tr>
                    <th
                      v-for="direction in displayedDirections"
                      :key="direction"
                      class="border-r border-(--cs-border) px-2 py-2 text-[10px] font-bold last:border-r-0"
                      :style="statHeaderStyle(direction)"
                    >
                      {{ directionLabel(direction) }}
                    </th>
                    <th class="px-2 py-2 text-[10px] font-bold text-(--cs-text-primary)">
                      {{ t('button_detection.dpad_total') }}
                    </th>
                  </tr>
                </thead>
                <tbody>
                  <tr>
                    <td
                      v-for="direction in displayedDirections"
                      :key="direction"
                      class="border-r border-t border-(--cs-border) px-2 py-2 text-sm font-bold cs-mono text-(--cs-text-primary) last:border-r-0"
                      :style="statBodyStyle(direction)"
                    >
                      {{ snapshot.counts[direction] }}
                    </td>
                    <td class="border-t border-(--cs-border) px-2 py-2 text-sm font-black cs-mono text-(--cs-accent-blue)">
                      {{ snapshot.total }}
                    </td>
                  </tr>
                </tbody>
              </table>
            </div>
          </div>
        </section>
      </div>
    </Transition>
  </Teleport>
</template>

<style scoped>
.dialog-enter-active,
.dialog-leave-active {
  transition: opacity 0.18s ease;
}

.dialog-enter-active .cs-dialog-panel,
.dialog-leave-active .cs-dialog-panel {
  transition: transform 0.18s ease, opacity 0.18s ease;
}

.dialog-enter-from,
.dialog-leave-to,
.dialog-enter-from .cs-dialog-panel,
.dialog-leave-to .cs-dialog-panel {
  opacity: 0;
}

.dialog-enter-from .cs-dialog-panel {
  transform: translateY(8px) scale(0.98);
}

.dialog-leave-to .cs-dialog-panel {
  transform: translateY(4px) scale(0.99);
}
</style>
