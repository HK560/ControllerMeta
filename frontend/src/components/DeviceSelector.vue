<script setup>
import { ref, computed, onMounted, onUnmounted } from 'vue'
import { Gamepad2, ChevronDown, RefreshCw, ShieldBan } from 'lucide-vue-next'

const props = defineProps({
  devices: { type: Array, default: () => [] },
  selectedId: { type: String, default: '' },
  blockedCount: { type: Number, default: 0 }
})

const emit = defineEmits(['select', 'refresh', 'manage-filter'])

const isOpen = ref(false)
const isRefreshing = ref(false)
const dropdownRef = ref(null)
let refreshTimer = null

const selectedDevice = computed(() =>
  props.devices.find(d => d.id === props.selectedId) || props.devices[0]
)

function protocolLabel(dev) {
  return dev?.protocolLabel || dev?.protocol || ''
}

function select(id) {
  emit('select', id)
  isOpen.value = false
}

function openFilterManager() {
  emit('manage-filter')
  isOpen.value = false
}

function triggerRefresh() {
  if (isRefreshing.value) return
  isRefreshing.value = true
  emit('refresh')
  if (refreshTimer) clearTimeout(refreshTimer)
  refreshTimer = setTimeout(() => {
    isRefreshing.value = false
    refreshTimer = null
  }, 600)
}

function handleClickOutside(e) {
  if (dropdownRef.value && !dropdownRef.value.contains(e.target)) {
    isOpen.value = false
  }
}

onMounted(() => document.addEventListener('mousedown', handleClickOutside))
onUnmounted(() => {
  document.removeEventListener('mousedown', handleClickOutside)
  if (refreshTimer) clearTimeout(refreshTimer)
})
</script>

<template>
  <div ref="dropdownRef" class="relative">
    <!-- Trigger Button -->
    <button data-gp-focusable @click="isOpen = !isOpen"
      class="group flex items-center gap-2 px-2.5 py-1.5 rounded-lg border text-xs transition-all select-none relative"
      :class="isOpen
        ? 'bg-(--cs-accent-blue)/10 border-(--cs-accent-blue)/50 text-(--cs-accent-blue)'
        : 'bg-(--cs-bg-primary)/60 border-(--cs-border) text-(--cs-text-primary) hover:border-(--cs-accent-blue)/50 hover:text-(--cs-accent-blue)'">
      <Gamepad2 class="h-3.5 w-3.5 shrink-0 opacity-80" />


      <!-- Device name -->
      <span class="max-w-[280px] truncate font-medium">
        {{ selectedDevice?.name ?? '...' }}
      </span>
      <span v-if="protocolLabel(selectedDevice)"
        class="cs-mono text-[10px] px-1.5 py-px rounded border border-(--cs-border) text-(--cs-text-secondary) shrink-0">
        {{ protocolLabel(selectedDevice) }}
      </span>

      <!-- Count badge when multiple devices -->
      <span v-if="devices.length > 1" class="cs-mono text-[10px] px-1.5 py-px rounded-full leading-none" :class="isOpen
        ? 'bg-(--cs-accent-blue)/25 text-(--cs-accent-blue)'
        : 'bg-(--cs-border) text-(--cs-text-secondary)'">
        {{ devices.length }}
      </span>

      <!-- Chevron -->
      <ChevronDown class="h-3 w-3 shrink-0 opacity-50 transition-transform" :class="{ 'rotate-180': isOpen }" />

      <!-- Tooltip: full device name, only when dropdown is closed -->
      <span v-if="selectedDevice?.name && !isOpen"
        class="absolute left-1/2 -translate-x-1/2 top-full mt-1.5 px-2 py-1 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-[11px] rounded whitespace-nowrap pointer-events-none z-50 border border-(--cs-border) opacity-0 group-hover:opacity-100 transition-opacity duration-150">
        {{ selectedDevice.name }}
      </span>
    </button>

    <!-- Dropdown Panel -->
    <Transition name="ds-dropdown">
      <div v-if="isOpen"
        class="absolute right-0 top-full mt-1.5 min-w-[240px] max-w-[400px] rounded-xl border bg-(--cs-bg-card) border-(--cs-border) shadow-2xl shadow-black/40 z-50 overflow-hidden">
        <!-- Header -->
        <div class="px-3 pt-2.5 pb-1.5 border-b border-(--cs-border)/60 flex items-center justify-between gap-2">
          <span class="text-[10px] cs-mono uppercase tracking-widest text-(--cs-text-secondary)">
            {{ $t('device_inspector.connected_devices') }}
          </span>
          <button data-gp-focusable type="button" @click.stop="triggerRefresh" :disabled="isRefreshing"
            :title="$t('device_inspector.force_reset_devices')"
            :aria-label="$t('device_inspector.force_reset_devices')"
            class="inline-flex items-center justify-center w-6 h-6 -mr-1 rounded-md text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover) transition-colors disabled:opacity-50 cursor-pointer">
            <RefreshCw class="h-3.5 w-3.5" :class="{ 'animate-spin': isRefreshing }" />
          </button>
        </div>

        <!-- Device list -->
        <div class="p-1">
          <button data-gp-focusable v-for="dev in devices" :key="dev.id" @click="select(dev.id)" :title="dev.name"
            class="w-full flex items-center gap-2.5 px-3 py-2 rounded-lg text-xs transition-all text-left group" :class="dev.id === selectedId
              ? 'bg-(--cs-accent-blue)/12 text-(--cs-accent-blue)'
              : 'text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover)'">
            <!-- Check / Dot indicator -->
            <span class="shrink-0 w-3.5 h-3.5 flex items-center justify-center">
              <svg v-if="dev.id === selectedId" xmlns="http://www.w3.org/2000/svg" class="h-3.5 w-3.5"
                viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="3" stroke-linecap="round"
                stroke-linejoin="round">
                <polyline points="20 6 9 17 4 12" />
              </svg>
              <span v-else
                class="w-1.5 h-1.5 rounded-full bg-(--cs-border) group-hover:bg-(--cs-accent-blue)/40 transition-colors"></span>
            </span>

            <!-- Device name -->
            <span class="min-w-0 flex-1 truncate font-medium">{{ dev.name }}</span>
            <span v-if="protocolLabel(dev)"
              class="cs-mono text-[10px] px-1.5 py-px rounded border border-(--cs-border) text-(--cs-text-secondary) shrink-0">
              {{ protocolLabel(dev) }}
            </span>
          </button>
        </div>

        <!-- Device Filter Shortcut Footer -->
        <div class="border-t border-(--cs-border)/60 p-1">
          <button
            data-gp-focusable
            type="button"
            class="w-full flex items-center justify-between gap-2 px-3 py-1.5 rounded-lg text-[11px] font-medium text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer"
            @click="openFilterManager"
          >
            <span class="inline-flex items-center gap-1.5 truncate">
              <ShieldBan class="h-3.5 w-3.5 shrink-0 text-(--cs-accent-orange)" />
              <span class="truncate">{{ $t('device_filter.quick_manage') }}</span>
            </span>
            <span
              v-if="blockedCount > 0"
              class="shrink-0 rounded-full border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/12 px-1.5 py-px text-[10px] font-semibold text-(--cs-accent-red) cs-mono"
            >
              {{ $t('device_filter.blocked_count_pill', { count: blockedCount }) }}
            </span>
          </button>
        </div>
      </div>
    </Transition>
  </div>
</template>

<style scoped>
.ds-dropdown-enter-active,
.ds-dropdown-leave-active {
  transition: opacity 0.15s ease, transform 0.15s ease;
}

.ds-dropdown-enter-from,
.ds-dropdown-leave-to {
  opacity: 0;
  transform: translateY(-6px) scale(0.97);
}
</style>
