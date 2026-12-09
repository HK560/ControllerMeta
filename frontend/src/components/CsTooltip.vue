<script setup>
import { ref, watch, nextTick, onUnmounted } from 'vue'

const props = defineProps({
  text: { type: String, default: '' },
  position: { type: String, default: 'top' }, // top, bottom, left, right
  disabled: { type: Boolean, default: false },
  zIndex: { type: Number, default: 60 },
  delay: { type: Number, default: 200 } // delay in ms
})

const isOpen = ref(false)
const triggerRef = ref(null)
const tooltipRef = ref(null)
const tooltipStyle = ref({})
let timeoutId = null

function show() {
  if (props.disabled) return
  clearTimeout(timeoutId)
  timeoutId = setTimeout(() => {
    isOpen.value = true
  }, props.delay)
}

function hide() {
  clearTimeout(timeoutId)
  isOpen.value = false
}

watch(() => props.disabled, (disabled) => {
  if (disabled) hide()
})

function updatePosition() {
  if (!triggerRef.value || !tooltipRef.value || !isOpen.value) return
  
  const targetRect = triggerRef.value.getBoundingClientRect()
  const tooltipRect = tooltipRef.value.getBoundingClientRect()
  
  // Calculate current body scale from transform (vital for WebView2 / Zoom)
  let scale = 1
  const transform = document.body.style.transform
  if (transform) {
    const match = transform.match(/scale\(([^)]+)\)/)
    if (match && !isNaN(parseFloat(match[1]))) {
      scale = parseFloat(match[1])
    }
  }

  let top = 0
  let left = 0

  if (props.position === 'top') {
    top = targetRect.top - tooltipRect.height - 8
    left = targetRect.left + (targetRect.width / 2) - (tooltipRect.width / 2)
  } else if (props.position === 'bottom') {
    top = targetRect.bottom + 8
    left = targetRect.left + (targetRect.width / 2) - (tooltipRect.width / 2)
  } else if (props.position === 'left') {
    top = targetRect.top + (targetRect.height / 2) - (tooltipRect.height / 2)
    left = targetRect.left - tooltipRect.width - 8
  } else if (props.position === 'right') {
    top = targetRect.top + (targetRect.height / 2) - (tooltipRect.height / 2)
    left = targetRect.right + 8
  }

  // Prevent breaking out of the left/right edges roughly (optional but good practice)
  const margin = 4
  const scaledLeft = left / scale
  const maxLeft = (window.innerWidth / scale) - (tooltipRect.width / scale) - margin
  const finalLeft = Math.max(margin, Math.min(scaledLeft, maxLeft))

  tooltipStyle.value = {
    top: `${top / scale}px`,
    left: `${finalLeft}px`,
    zIndex: props.zIndex,
    pointerEvents: 'none' // Pass clicks through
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

onUnmounted(() => {
  clearTimeout(timeoutId)
  window.removeEventListener('resize', updatePosition)
  window.removeEventListener('scroll', updatePosition, true)
})
</script>

<template>
  <div class="inline-flex relative" ref="triggerRef" @mouseenter="show" @mouseleave="hide" @focus="show" @blur="hide">
    <slot></slot>
    
    <Teleport to="body">
      <Transition name="ds-tooltip">
        <div v-if="isOpen" 
             ref="tooltipRef" 
             class="absolute px-2 py-1.5 bg-(--cs-bg-tooltip) text-(--cs-text-tooltip) text-[10px] rounded-lg shadow-xl border border-(--cs-border) whitespace-normal w-max max-w-[192px] backdrop-blur-md" 
             :style="tooltipStyle">
          <slot name="content">{{ text }}</slot>
        </div>
      </Transition>
    </Teleport>
  </div>
</template>

<style scoped>
.ds-tooltip-enter-active,
.ds-tooltip-leave-active {
  transition: opacity 0.15s ease, transform 0.15s ease;
}

.ds-tooltip-enter-from,
.ds-tooltip-leave-to {
  opacity: 0;
  transform: translateY(4px) scale(0.97);
}
</style>
