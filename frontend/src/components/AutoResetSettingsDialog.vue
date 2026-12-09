<template>
  <Teleport to="body">
    <Transition name="dialog">
      <div
        v-if="visible"
        class="fixed inset-0 z-100 flex items-center justify-center"
        tabindex="-1"
        ref="overlayRef"
        @keydown.esc="onCancel"
      >
        <div class="absolute inset-0 bg-black/50" @click="onCancel" />

        <div
          class="cs-dialog-panel relative z-10 w-full max-w-sm mx-4 rounded-2xl border shadow-2xl overflow-hidden bg-(--cs-bg-card) border-(--cs-border)"
          :style="panelStyle"
          @click.stop
        >
          <!-- Header -->
          <div class="px-5 pt-5 pb-3 flex items-start gap-4 border-b border-(--cs-border)/50">
            <div class="shrink-0 w-8 h-8 rounded-full flex items-center justify-center bg-(--cs-accent-blue)/15">
              <Settings class="w-4 h-4 text-(--cs-accent-blue)" />
            </div>
            <div class="flex-1 min-w-0 mt-1">
              <h3 class="text-sm font-bold text-(--cs-text-primary) uppercase tracking-wider">{{ $t('motion.auto_reset_settings') }}</h3>
            </div>
          </div>

          <!-- Body -->
          <div class="p-5 flex flex-col gap-5">
            <!-- Threshold Setting -->
            <div class="space-y-2">
              <div class="flex justify-between items-center text-xs">
                <span class="text-(--cs-text-secondary) font-bold">{{ $t('motion.auto_reset_threshold') }} ({{ threshold.toFixed(3) }} G)</span>
              </div>
              <input type="range" v-model.number="threshold" min="0.01" max="0.3" step="0.001"
                class="w-full accent-(--cs-accent-blue) cursor-pointer" />
              <p class="text-[10px] text-(--cs-text-tertiary)">{{ $t('motion.auto_reset_threshold_desc') }}</p>
            </div>

            <!-- Time Setting -->
            <div class="space-y-2">
              <div class="flex justify-between items-center text-xs">
                <span class="text-(--cs-text-secondary) font-bold">{{ $t('motion.auto_reset_time') }} ({{ timeMs }} ms)</span>
              </div>
              <input type="range" v-model.number="timeMs" min="50" max="2000" step="50"
                class="w-full accent-(--cs-accent-blue) cursor-pointer" />
              <p class="text-[10px] text-(--cs-text-tertiary)">{{ $t('motion.auto_reset_time_desc') }}</p>
            </div>
          </div>

          <!-- Footer -->
          <div class="px-5 pb-5 flex justify-end gap-3">
            <button
              @click="onCancel"
              class="px-4 py-2 text-xs rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors font-bold uppercase tracking-wider"
            >
              {{ $t('dialog.cancel') }}
            </button>
            <button
              @click="onConfirm"
              class="px-4 py-2 text-xs rounded-lg font-bold uppercase tracking-wider transition-colors bg-(--cs-accent-blue) text-white hover:opacity-85 shadow-lg shadow-blue-900/20"
            >
              {{ $t('dialog.confirm') }}
            </button>
          </div>
        </div>
      </div>
    </Transition>
  </Teleport>
</template>

<script setup>
import { ref, nextTick, computed } from 'vue'
import { Settings } from 'lucide-vue-next'
import { useTheme } from '../utils/themeManager'

const { bgImage, glassEnabled, glassOpacity, glassBlur } = useTheme()

const glassActive = computed(() => glassEnabled.value && !!bgImage.value)

const panelStyle = computed(() => {
  if (!glassActive.value) return {}
  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  return {
    background: `rgba(var(--cs-card-rgb), ${glassOpacity.value})`,
    backdropFilter: `blur(${glassBlur.value}px) saturate(1.4)`,
    WebkitBackdropFilter: `blur(${glassBlur.value}px) saturate(1.4)`,
    borderColor: isLight ? 'rgba(0, 0, 0, 0.08)' : 'rgba(255, 255, 255, 0.12)',
  }
})

const visible = ref(false)
const overlayRef = ref(null)

const threshold = ref(0.08)
const timeMs = ref(1000)

let _resolve = null

function show(currentThreshold, currentTimeMs) {
  threshold.value = currentThreshold
  timeMs.value = currentTimeMs
  visible.value = true
  nextTick(() => overlayRef.value?.focus())
  return new Promise((resolve) => {
    _resolve = resolve
  })
}

function onConfirm() {
  visible.value = false
  _resolve?.({ threshold: threshold.value, timeMs: timeMs.value })
  _resolve = null
}

function onCancel() {
  visible.value = false
  _resolve?.(null)
  _resolve = null
}

defineExpose({ show })
</script>

<style scoped>
.dialog-enter-active {
  transition: opacity 0.2s ease;
}
.dialog-leave-active {
  transition: opacity 0.15s ease;
}
.dialog-enter-from,
.dialog-leave-to {
  opacity: 0;
}
.dialog-enter-active .cs-dialog-panel {
  transition: transform 0.2s cubic-bezier(0.34, 1.56, 0.64, 1), opacity 0.2s ease;
}
.dialog-leave-active .cs-dialog-panel {
  transition: transform 0.15s ease-in, opacity 0.15s ease;
}
.dialog-enter-from .cs-dialog-panel {
  transform: scale(0.93) translateY(-8px);
  opacity: 0;
}
.dialog-leave-to .cs-dialog-panel {
  transform: scale(0.96) translateY(-4px);
  opacity: 0;
}
</style>
