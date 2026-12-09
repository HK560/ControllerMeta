<script setup>
import { ref, computed, onMounted, onUnmounted, watch, nextTick, inject } from 'vue'
import { ChevronDown } from 'lucide-vue-next'

const props = defineProps({
  modelValue: { type: [String, Number, Boolean, Object], default: null },
  options: { type: Array, default: () => [] },
  placeholder: { type: String, default: 'Select...' },
  disabled: { type: Boolean, default: false },
  zIndex: { type: Number, default: 50 },
  size: { type: String, default: 'md' }, // sm, md
  editable: { type: Boolean, default: false },
  type: { type: String, default: 'text' },
  inputClass: { type: String, default: '' },
  min: { type: Number, default: undefined },
  max: { type: Number, default: undefined },
  step: { type: [Number, String], default: undefined },
})

const emit = defineEmits(['update:modelValue', 'change', 'blur', 'keydown'])

const isOpen = ref(false)
const triggerRef = ref(null)
const panelRef = ref(null)
const dropdownStyle = ref({})

const componentId = 'select_' + Math.random().toString(36).slice(2)

const selectedOption = computed(() =>
  props.options.find(opt => opt.value == props.modelValue)
)

function select(value) {
  emit('update:modelValue', value)
  emit('change', value)
  isOpen.value = false
}

function handleInput(e) {
  emit('update:modelValue', e.target.value)
  emit('change', e.target.value)
}

function handleBlur(e) {
  emit('blur', e)
}

function handleKeydown(e) {
  emit('keydown', e)
  if (e.key === 'Enter') {
    isOpen.value = false
    e.target.blur()
  }
}

function handleClickOutside(e) {
  const isTrigger = triggerRef.value && triggerRef.value.contains(e.target)
  const isPanel = panelRef.value && panelRef.value.contains(e.target)
  if (!isTrigger && !isPanel) {
    isOpen.value = false
  }
}

function updatePosition() {
  if (!triggerRef.value || !isOpen.value) return
  const rect = triggerRef.value.getBoundingClientRect()
  
  // Calculate current body scale from transform
  let scale = 1
  const transform = document.body.style.transform
  if (transform) {
    const match = transform.match(/scale\(([^)]+)\)/)
    if (match && !isNaN(parseFloat(match[1]))) {
      scale = parseFloat(match[1])
    }
  }
  
  const inModal = Boolean(triggerRef.value?.closest('[role="dialog"], [data-gp-zone="modal"], .cs-dialog-panel'))
  const effectiveZIndex = props.zIndex !== 50 ? props.zIndex : (inModal ? 150 : 50)

  // Account for scale when calculating positional coordinates relative to the body
  dropdownStyle.value = {
    top: `${(rect.bottom / scale) + 4}px`,
    left: `${rect.left / scale}px`,
    width: `${rect.width / scale}px`,
    zIndex: effectiveZIndex
  }
}

watch(isOpen, async (val) => {
  if (val) {
    await nextTick()
    updatePosition()
    window.addEventListener('resize', updatePosition)
    window.addEventListener('scroll', updatePosition, true)
  } else {
    window.removeEventListener('resize', updatePosition)
    window.removeEventListener('scroll', updatePosition, true)
  }
})

onMounted(() => document.addEventListener('mousedown', handleClickOutside))
onUnmounted(() => {
  document.removeEventListener('mousedown', handleClickOutside)
  window.removeEventListener('resize', updatePosition)
  window.removeEventListener('scroll', updatePosition, true)
})
// Gamepad Nav context (optional)
const gamepadNav = inject('gamepadNav', null)
const isInModal = computed(() => {
  return Boolean(triggerRef.value?.closest('[data-gp-zone="modal"], [role="dialog"], .cs-dialog-panel'))
})
</script>

<template>
  <div
    ref="triggerRef"
    :data-gp-id="componentId"
    class="relative rounded-lg border border-(--cs-border) transition-colors"
    :class="[
      { 'opacity-50 pointer-events-none': disabled, 'rounded-sm': size === 'sm' },
      editable ? 'bg-(--cs-bg-primary)/60 focus-within:border-(--cs-accent-blue)' : ''
    ]"
  >
    <!-- Editable Combobox Trigger -->
    <div
      v-if="editable"
      class="flex items-center justify-between w-full"
      :class="size === 'sm' ? 'h-7 text-xs' : 'h-9 text-sm'"
    >
      <input
        :type="type"
        :value="modelValue"
        :placeholder="placeholder"
        :disabled="disabled"
        :min="min"
        :max="max"
        :step="step"
        data-gp-focusable
        class="h-full w-full min-w-0 bg-transparent pl-3 pr-1 text-sm text-(--cs-text-primary) outline-none [appearance:textfield] [&::-webkit-inner-spin-button]:appearance-none [&::-webkit-outer-spin-button]:appearance-none disabled:cursor-not-allowed"
        :class="inputClass"
        @input="handleInput"
        @blur="handleBlur"
        @keydown="handleKeydown"
        @focus="isOpen = false"
      />
      <button
        type="button"
        data-gp-focusable
        :disabled="disabled"
        class="flex h-full items-center px-2.5 text-(--cs-text-secondary) transition-colors hover:text-(--cs-accent-blue) disabled:cursor-not-allowed"
        @click="!disabled && (isOpen = !isOpen)"
      >
        <ChevronDown
          class="shrink-0 transition-transform opacity-70"
          :class="[
            { 'rotate-180 text-(--cs-accent-blue)': isOpen },
            size === 'sm' ? 'h-3 w-3' : 'h-3.5 w-3.5'
          ]"
        />
      </button>
    </div>

    <!-- Standard Trigger Button -->
    <button
      v-else
      data-gp-focusable
      @click="!disabled && (isOpen = !isOpen)"
      type="button"
      class="group flex items-center justify-between gap-1.5 rounded-lg font-medium transition-all select-none relative w-full"
      :class="[
        isOpen ? 'bg-(--cs-accent-blue)/10 text-(--cs-accent-blue)' : 'bg-(--cs-bg-primary)/60 text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-accent-blue)',
        size === 'sm' ? 'px-1.5 py-0.5 text-[10px] rounded-sm' : 'px-3 py-1.5 text-sm'
      ]">
      
      <!-- Selected label -->
      <span class="flex min-w-0 items-center gap-2">
        <span
          v-if="selectedOption?.color"
          class="h-3.5 w-3.5 shrink-0 rounded-full border border-white/15"
          :style="{ backgroundColor: selectedOption.color }"
        />
        <span class="truncate">
          {{ selectedOption ? selectedOption.label : placeholder }}
        </span>
      </span>

      <!-- Chevron -->
      <ChevronDown class="shrink-0 transition-transform opacity-70" 
        :class="[
          { 'rotate-180': isOpen, 'text-(--cs-accent-blue)': isOpen },
          size === 'sm' ? 'h-3 w-3' : 'h-3.5 w-3.5'
        ]" />
    </button>

    <!-- Dropdown Panel -->
    <Teleport to="body">
      <Transition name="ds-dropdown">
        <div v-if="isOpen"
          ref="panelRef"
          :data-gp-zone="isInModal ? 'modal' : 'content'"
          :data-gp-teleport-from="componentId"
          class="absolute rounded-xl border bg-(--cs-bg-card) border-(--cs-border) shadow-xl shadow-black/20 overflow-hidden py-1 max-h-60 overflow-y-auto w-max"
          :style="dropdownStyle">
          
          <button data-gp-focusable v-for="opt in options" :key="opt.value" 
            @click="select(opt.value)" 
            type="button"
            class="w-full flex items-center gap-2.5 transition-all text-left whitespace-nowrap" 
            :class="[
              opt.value == modelValue ? 'bg-(--cs-accent-blue)/12 text-(--cs-accent-blue) font-semibold' : 'text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover)',
              size === 'sm' ? 'px-2 py-1 text-[11px]' : 'px-3 py-2 text-sm'
            ]">
            <span
              v-if="opt.color"
              class="h-3.5 w-3.5 shrink-0 rounded-full border border-white/15"
              :style="{ backgroundColor: opt.color }"
            />
            <span class="truncate">{{ opt.label }}</span>
          </button>
        </div>
      </Transition>
    </Teleport>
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

/* Custom properties for scrollbar if any */
::-webkit-scrollbar {
  width: 6px;
}
::-webkit-scrollbar-thumb {
  background: var(--cs-border);
  border-radius: 3px;
}
::-webkit-scrollbar-thumb:hover {
  background: var(--cs-accent-blue);
}

/* 隐藏 Webkit 和 Firefox 的 spin button */
input[type='number']::-webkit-inner-spin-button,
input[type='number']::-webkit-outer-spin-button {
  -webkit-appearance: none;
  margin: 0;
}
input[type='number'] {
  -moz-appearance: textfield;
}
</style>
