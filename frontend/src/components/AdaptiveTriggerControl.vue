<template>
  <div class="adaptive-trigger-control">
    <!-- Header: Title & Linkage Switch -->
    <div class="flex items-center justify-between mb-2">
      <div class="flex items-center gap-2">
        <h4 class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">
          {{ $t('adaptive_trigger.title') }}
        </h4>
        <span class="text-[10px] px-1.5 py-0.2 rounded bg-(--cs-accent-blue)/10 text-(--cs-accent-blue) border border-(--cs-accent-blue)/20 font-mono">
          DS5 / DSE
        </span>
      </div>
      <SquishSwitch
        data-gp-focusable
        size="sm"
        v-model="linkTriggers"
        :label="$t('adaptive_trigger.link_triggers')"
        @change="handleLinkChange"
      />
    </div>

    <!-- Mode Selector using RubberSegment (Equal slots, compact, never overflows) -->
    <div class="mb-2.5">
      <RubberSegment
        :items="modes"
        :model-value="currentMode"
        size="sm"
        :height="28"
        :font-size="11"
        :padding="4"
        equal-slots
        full-width
        @change="(val) => selectMode(val as AdaptiveTriggerMode)"
      />
    </div>

    <!-- Sliders: 1 Slider if Linked; 2 Sliders (LT & RT) if Unlinked -->
    <div class="space-y-2 mb-2.5">
      <!-- Linked Slider -->
      <div v-if="linkTriggers">
        <div class="flex items-center justify-between mb-1">
          <span class="text-[11px] text-(--cs-text-secondary)">{{ $t('adaptive_trigger.strength') }}</span>
          <span class="cs-mono text-[11px] text-(--cs-accent-orange)">{{ strengthL }} / 8</span>
        </div>
        <input
          data-gp-focusable
          type="range"
          min="0"
          max="8"
          v-model.number="strengthL"
          @input="onStrengthChange('both')"
          class="cs-slider cs-slider-orange"
          :style="{ background: `linear-gradient(90deg, var(--cs-accent-orange) ${(strengthL / 8) * 100}%, var(--cs-border) ${(strengthL / 8) * 100}%)` }"
        />
      </div>

      <!-- Unlinked Sliders: LT & RT -->
      <template v-else>
        <div>
          <div class="flex items-center justify-between mb-1">
            <span class="text-[11px] text-(--cs-text-secondary)">{{ $t('adaptive_trigger.left_trigger') }}</span>
            <span class="cs-mono text-[11px] text-(--cs-accent-purple)">{{ strengthL }} / 8</span>
          </div>
          <input
            data-gp-focusable
            type="range"
            min="0"
            max="8"
            v-model.number="strengthL"
            @input="onStrengthChange('left')"
            class="cs-slider cs-slider-purple"
            :style="{ background: `linear-gradient(90deg, var(--cs-accent-purple) ${(strengthL / 8) * 100}%, var(--cs-border) ${(strengthL / 8) * 100}%)` }"
          />
        </div>

        <div>
          <div class="flex items-center justify-between mb-1">
            <span class="text-[11px] text-(--cs-text-secondary)">{{ $t('adaptive_trigger.right_trigger') }}</span>
            <span class="cs-mono text-[11px] text-(--cs-accent-orange)">{{ strengthR }} / 8</span>
          </div>
          <input
            data-gp-focusable
            type="range"
            min="0"
            max="8"
            v-model.number="strengthR"
            @input="onStrengthChange('right')"
            class="cs-slider cs-slider-orange"
            :style="{ background: `linear-gradient(90deg, var(--cs-accent-orange) ${(strengthR / 8) * 100}%, var(--cs-border) ${(strengthR / 8) * 100}%)` }"
          />
        </div>
      </template>
    </div>

    <!-- Quick Action & Diagnostic Buttons (3 in 1 Row) -->
    <div class="flex gap-2">
      <button
        data-gp-focusable
        type="button"
        @click="resetAll()"
        class="flex-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary)/60 text-(--cs-text-secondary) hover:text-(--cs-accent-red) border border-(--cs-border) hover:border-(--cs-border-hover) transition-colors flex items-center justify-center gap-1 cursor-pointer"
      >
        <Ban class="h-3 w-3 inline-block" />
        {{ $t('adaptive_trigger.action_reset') }}
      </button>

      <button
        data-gp-focusable
        type="button"
        @click="runSnapPulse"
        class="flex-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary)/60 text-(--cs-text-secondary) hover:text-(--cs-accent-blue) border border-(--cs-border) hover:border-(--cs-border-hover) transition-colors flex items-center justify-center gap-1 cursor-pointer"
      >
        <Zap class="h-3 w-3 inline-block" />
        {{ $t('adaptive_trigger.action_pulse') }}
      </button>

      <button
        data-gp-focusable
        type="button"
        @click="runActuatorSweep"
        :class="[
          'flex-1 px-2 py-1 text-[10px] rounded border transition-colors flex items-center justify-center gap-1 cursor-pointer',
          isSweeping
            ? 'bg-(--cs-accent-orange)/20 text-(--cs-accent-orange) border-(--cs-accent-orange)/50 animate-pulse'
            : 'bg-(--cs-bg-primary)/60 text-(--cs-text-secondary) hover:text-(--cs-accent-orange) border-(--cs-border) hover:border-(--cs-border-hover)'
        ]"
      >
        <Activity class="h-3 w-3 inline-block" />
        {{ $t('adaptive_trigger.action_sweep') }}
      </button>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, computed, watch, onMounted, onUnmounted } from 'vue'
import { useI18n } from 'vue-i18n'
import { Ban, Zap, Activity } from 'lucide-vue-next'
import SquishSwitch from './SquishSwitch.vue'
import RubberSegment, { type RubberSegmentItem } from './RubberSegment.vue'
import { state } from '../composables/useAppState'
import { getDeviceFeatures } from '../utils/deviceFeatures'
import type { AdaptiveTriggerMode, AdaptiveTriggerEffect } from '@/types/ipc'

const { t } = useI18n()

const linkTriggers = ref(true)
const currentMode = ref<AdaptiveTriggerMode>('off')
const strengthL = ref(0)
const strengthR = ref(0)
const isSweeping = ref(false)

const modes = computed<RubberSegmentItem<AdaptiveTriggerMode>[]>(() => [
  { value: 'off', label: t('adaptive_trigger.mode_off') },
  { value: 'feedback', label: t('adaptive_trigger.mode_feedback') },
  { value: 'weapon', label: t('adaptive_trigger.mode_weapon') },
  { value: 'vibration', label: t('adaptive_trigger.mode_vibration') },
  { value: 'machine', label: t('adaptive_trigger.mode_machine') }
])

function buildEffect(mode: AdaptiveTriggerMode, strength: number): AdaptiveTriggerEffect {
  if (mode === 'off' || strength <= 0) {
    return { mode: 'off', startPos: 0, endPos: 0, strength: 0, endStrength: 0, frequency: 0 }
  }
  switch (mode) {
    case 'feedback':
      return { mode: 'feedback', startPos: 1, endPos: 0, strength, endStrength: 0, frequency: 0 }
    case 'weapon':
      return { mode: 'weapon', startPos: 2, endPos: 6, strength, endStrength: 0, frequency: 0 }
    case 'vibration':
      return { mode: 'vibration', startPos: 0, endPos: 0, strength, endStrength: 0, frequency: 40 }
    case 'machine':
      return { mode: 'machine', startPos: 1, endPos: 8, strength, endStrength: strength, frequency: 25 }
    default:
      return { mode: 'off', startPos: 0, endPos: 0, strength: 0, endStrength: 0, frequency: 0 }
  }
}

let lastSentAt = 0
let outputTarget = ''
const currentTarget = () => `${state.selectedDeviceId}\0${state.rumbleSession}`
let sweepTimeoutId: any = null

function sendIpcEffect(force = false) {
  if (!getDeviceFeatures(state).adaptiveTriggers) return
  const now = performance.now()
  if (!force && now - lastSentAt < 30) {
    return
  }
  lastSentAt = now
  outputTarget = currentTarget()

  const effL = buildEffect(currentMode.value, strengthL.value)
  const effR = buildEffect(currentMode.value, linkTriggers.value ? strengthL.value : strengthR.value)

  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_adaptive_trigger',
      left: effL,
      right: effR
    }))
  }
}

function handleLinkChange() {
  if (linkTriggers.value) {
    strengthR.value = strengthL.value
    sendIpcEffect(true)
  }
}

function selectMode(mode: AdaptiveTriggerMode) {
  stopSweep()
  currentMode.value = mode
  if (mode === 'off') {
    strengthL.value = 0
    strengthR.value = 0
  } else if (strengthL.value === 0) {
    strengthL.value = 6
    strengthR.value = 6
  }
  sendIpcEffect(true)
}

function onStrengthChange(target: 'both' | 'left' | 'right') {
  stopSweep()
  if (target === 'both' || linkTriggers.value) {
    strengthR.value = strengthL.value
  }
  sendIpcEffect(false)
}

function resetAll(sendOutput = true) {
  stopSweep()
  currentMode.value = 'off'
  strengthL.value = 0
  strengthR.value = 0
  if (sendOutput) sendIpcEffect(true)
}

// Reset to off when device connects, disconnects, or switches
watch(
  () => [state.selectedDeviceId, state.connected, state.rumbleSession],
  () => resetAll(false),
  { flush: 'sync' }
)

onMounted(() => {
  resetAll(false)
})

function runSnapPulse() {
  stopSweep()
  currentMode.value = 'weapon'
  strengthL.value = 7
  strengthR.value = 7
  sendIpcEffect(true)
}

function stopSweep() {
  if (sweepTimeoutId) {
    clearTimeout(sweepTimeoutId)
    sweepTimeoutId = null
  }
  isSweeping.value = false
}

function runActuatorSweep() {
  if (isSweeping.value) {
    resetAll()
    return
  }
  stopSweep()
  isSweeping.value = true

  let step = 0
  const sweepTarget = currentTarget()
  const totalSteps = 10

  function sweepNext() {
    if (!isSweeping.value) return
    if (sweepTarget !== currentTarget() || !getDeviceFeatures(state).adaptiveTriggers) {
      stopSweep()
      return
    }

    if (step < totalSteps) {
      // Step motor feedback position 0..9 across full gear range
      const eff: AdaptiveTriggerEffect = {
        mode: 'feedback',
        startPos: step,
        endPos: 0,
        strength: 6,
        endStrength: 0,
        frequency: 0
      }
      if (window.chrome?.webview) {
        outputTarget = currentTarget()
        window.chrome.webview.postMessage(JSON.stringify({
          type: 'set_adaptive_trigger',
          left: eff,
          right: eff
        }))
      }
      step++
      sweepTimeoutId = setTimeout(sweepNext, 300)
    } else {
      resetAll()
      isSweeping.value = false
    }
  }

  sweepNext()
}

onUnmounted(() => {
  stopSweep()
  if (window.chrome?.webview && outputTarget === currentTarget()) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_adaptive_trigger',
      left: { mode: 'off' },
      right: { mode: 'off' }
    }))
  }
})
</script>

<style scoped>
.adaptive-trigger-control {
  user-select: none;
}
</style>
