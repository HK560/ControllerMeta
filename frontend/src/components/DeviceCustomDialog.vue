<template>
  <Teleport to="body">
    <Transition name="dialog">
      <div
        v-if="visible"
        class="fixed inset-0 z-100 flex items-center justify-center"
        tabindex="-1"
        ref="overlayRef"
        @keydown.esc="onClose"
      >
        <!-- Backdrop -->
        <div class="absolute inset-0 bg-black/50" @click="onClose" />

        <!-- Panel -->
        <div
          data-gp-zone="modal"
          class="cs-dialog-panel relative z-10 w-full max-w-lg mx-4 rounded-2xl border shadow-2xl overflow-hidden bg-(--cs-bg-card) border-(--cs-border)"
          :style="panelStyle"
          @click.stop
        >
          <!-- Header -->
          <div class="px-6 pt-6 pb-4 flex items-start gap-4">
            <div class="shrink-0 w-10 h-10 rounded-full flex items-center justify-center bg-(--cs-accent-blue)/15">
              <Pencil class="w-5 h-5 text-(--cs-accent-blue)" />
            </div>
            <div class="flex-1 min-w-0">
              <h3 class="text-base font-semibold text-(--cs-text-primary) leading-snug">
                {{ $t('device_custom.title') }}
              </h3>
              <p class="mt-1 text-xs text-(--cs-text-secondary)">
                {{ $t('device_custom.subtitle') }}
              </p>
            </div>
          </div>

          <!-- VID / PID display -->
          <div class="px-6 pb-3">
            <div class="grid grid-cols-2 gap-2 p-2.5 rounded-lg bg-(--cs-bg-primary) border border-(--cs-border)">
              <div>
                <div class="text-(--cs-text-secondary) text-[10px] uppercase mb-0.5">VID</div>
                <div class="text-(--cs-accent-orange) font-bold font-mono text-sm">0x{{ vidHex }}</div>
              </div>
              <div>
                <div class="text-(--cs-text-secondary) text-[10px] uppercase mb-0.5">PID</div>
                <div class="text-(--cs-accent-orange) font-bold font-mono text-sm">0x{{ pidHex }}</div>
              </div>
            </div>
          </div>

          <!-- Form -->
          <div class="px-6 pb-4 space-y-4">
            <!-- Device Name -->
            <div>
              <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                {{ $t('device_custom.name_label') }}
              </label>
              <input
                data-gp-focusable
                v-model="formName"
                type="text"
                :placeholder="$t('device_custom.name_placeholder')"
                class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) placeholder:text-(--cs-text-secondary)/50 focus:outline-none focus:border-(--cs-accent-blue) transition-colors"
              />
            </div>

            <!-- Layout Type -->
            <div>
              <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                {{ $t('device_custom.layout_label') }}
              </label>
              <CsSelect
                v-model="formLayout"
                :options="layoutOptions"
                :zIndex="150"
              />
            </div>
          </div>

          <!-- User custom indicator -->
          <div v-if="hasUserEntry" class="px-6 pb-3">
            <div class="flex items-center gap-2 text-[11px] text-(--cs-accent-green)">
              <div class="w-1.5 h-1.5 rounded-full bg-(--cs-accent-green)"></div>
              {{ $t('device_custom.has_custom') }}
            </div>
          </div>

          <!-- Footer -->
          <div class="px-6 pb-6 flex items-center justify-between gap-3">
            <div class="flex items-center gap-2">
              <button
                data-gp-focusable
                v-if="hasUserEntry"
                @click="onDelete"
                class="px-3 py-2 text-xs rounded-lg border border-(--cs-accent-red)/30 text-(--cs-accent-red) bg-(--cs-accent-red)/10 hover:bg-(--cs-accent-red)/30 transition-colors"
              >
                {{ $t('device_custom.delete') }}
              </button>
            </div>

            <div class="flex items-center gap-2">
              <button
                data-gp-focusable
                @click="onClose"
                class="cs-btn-cancel px-4 py-2 text-sm rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('dialog.cancel') }}
              </button>
              <button
                data-gp-focusable
                @click="onSave"
                :disabled="!formName.trim()"
                class="px-4 py-2 text-sm rounded-lg font-medium bg-(--cs-accent-blue) text-white hover:opacity-85 transition-colors disabled:opacity-40 disabled:cursor-not-allowed"
              >
                {{ $t('device_custom.save') }}
              </button>
            </div>
          </div>
        </div>
      </div>
    </Transition>
  </Teleport>
</template>

<script setup>
import { ref, nextTick, computed, inject } from 'vue'
import { useI18n } from 'vue-i18n'
import { Pencil } from 'lucide-vue-next'
import CsSelect from './CsSelect.vue'
import { useTheme } from '../utils/themeManager'

const { t } = useI18n()
const toast = inject('toast')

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

// Form state
const vidHex = ref('0000')
const pidHex = ref('0000')
const formName = ref('')
const formLayout = ref('xbox')
const hasUserEntry = ref(false)

const layoutOptions = computed(() => [
  { value: 'xbox', label: 'Xbox' },
  { value: 'ds4', label: 'DualShock 4' },
  { value: 'ds5', label: 'DualSense' },
  { value: 'dse', label: 'DualSense Edge' },
  { value: 'playstation', label: 'PlayStation' },
  { value: 'nintendo', label: 'Nintendo' },
  { value: 'generic', label: 'Generic' }
])

// Pending WebView2 message handler
let _messageHandler = null

function show(options) {
  // options: { vid: number, pid: number, currentName: string, currentLayout: string }
  vidHex.value = (options.vid || 0).toString(16).toUpperCase().padStart(4, '0')
  pidHex.value = (options.pid || 0).toString(16).toUpperCase().padStart(4, '0')
  formName.value = options.currentName || ''
  formLayout.value = options.currentLayout || 'xbox'
  hasUserEntry.value = false
  visible.value = true
  nextTick(() => overlayRef.value?.focus())

  // Query backend for existing user entry
  if (window.chrome?.webview) {
    _messageHandler = (event) => {
      const data = typeof event.data === 'string' ? JSON.parse(event.data) : event.data
      if (data.type === 'user_device_result'
        && data.vid === vidHex.value
        && data.pid === pidHex.value) {
        hasUserEntry.value = data.exists
        if (data.exists) {
          formName.value = data.name || formName.value
          formLayout.value = data.layout || formLayout.value
        }
      } else if (data.type === 'user_device_saved'
        && data.vid === vidHex.value
        && data.pid === pidHex.value) {
        if (data.success) {
          hasUserEntry.value = true
          toast?.show(t('device_custom.save_success'), 'success')
        } else {
          toast?.show(t('device_custom.save_failed'), 'error')
        }
      } else if (data.type === 'user_device_deleted'
        && data.vid === vidHex.value
        && data.pid === pidHex.value) {
        if (data.success) {
          hasUserEntry.value = false
          toast?.show(t('device_custom.delete_success'), 'success')
        }
      }
    }
    window.chrome.webview.addEventListener('message', _messageHandler)

    window.chrome.webview.postMessage(JSON.stringify({
      type: 'get_user_device',
      vid: vidHex.value,
      pid: pidHex.value
    }))
  }
}

function onClose() {
  visible.value = false
  if (_messageHandler && window.chrome?.webview) {
    window.chrome.webview.removeEventListener('message', _messageHandler)
    _messageHandler = null
  }
}

function onSave() {
  if (!formName.value.trim()) return
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'save_user_device',
      vid: vidHex.value,
      pid: pidHex.value,
      name: formName.value.trim(),
      layout: formLayout.value
    }))
  }
}

function onDelete() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'delete_user_device',
      vid: vidHex.value,
      pid: pidHex.value
    }))
  }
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
