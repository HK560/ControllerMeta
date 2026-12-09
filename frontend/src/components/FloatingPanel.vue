<template>
  <Teleport to="body">
    <div
      v-if="visible"
      ref="panelRef"
      class="floating-panel"
      :style="panelStyle"
      @mousedown="bringToFront"
    >
      <!-- Title Bar -->
      <div
        class="floating-panel__header"
        @mousedown.prevent="startDrag"
      >
        <span class="floating-panel__title">{{ title }}</span>
        <button
          class="floating-panel__close"
          @click="$emit('close')"
          title="Close"
        >✕</button>
      </div>

      <!-- Content -->
      <div class="floating-panel__body">
        <slot />
      </div>

      <!-- Resize Handle -->
      <div
        class="floating-panel__resize"
        @mousedown.prevent.stop="startResize"
      />
    </div>
  </Teleport>
</template>

<script setup>
import { ref, computed, onUnmounted } from 'vue'

const props = defineProps({
  title:   { type: String,  default: '' },
  visible: { type: Boolean, default: false },
  width:   { type: Number,  default: 420 },
  height:  { type: Number,  default: 800 },
})

defineEmits(['close'])

// Global z-index counter shared across all FloatingPanel instances
let _globalZ = 9000
function nextZIndex() { return ++_globalZ }

// ─── Panel Position & Size ───────────────────────────────────────────────────
const posX   = ref(Math.round(window.innerWidth / 2 - props.width / 2))
const posY   = ref(Math.round(window.innerHeight / 2 - props.height / 2))
const w      = ref(props.width)
const h      = ref(props.height)
const zIndex = ref(nextZIndex())
function bringToFront() { zIndex.value = nextZIndex() }

const panelStyle = computed(() => ({
  left:   `${posX.value}px`,
  top:    `${posY.value}px`,
  width:  `${w.value}px`,
  height: `${h.value}px`,
  zIndex: zIndex.value,
}))

// ─── Drag Logic ──────────────────────────────────────────────────────────────
let dragOffsetX = 0
let dragOffsetY = 0

function startDrag(e) {
  bringToFront()
  dragOffsetX = e.clientX - posX.value
  dragOffsetY = e.clientY - posY.value
  window.addEventListener('mousemove', onDrag)
  window.addEventListener('mouseup', stopDrag)
}

function onDrag(e) {
  posX.value = e.clientX - dragOffsetX
  posY.value = e.clientY - dragOffsetY
}

function stopDrag() {
  window.removeEventListener('mousemove', onDrag)
  window.removeEventListener('mouseup', stopDrag)
}

// ─── Resize Logic ────────────────────────────────────────────────────────────
const MIN_W = 280
const MIN_H = 300

let resizeStartX = 0
let resizeStartY = 0
let resizeStartW = 0
let resizeStartH = 0

function startResize(e) {
  bringToFront()
  resizeStartX = e.clientX
  resizeStartY = e.clientY
  resizeStartW = w.value
  resizeStartH = h.value
  window.addEventListener('mousemove', onResize)
  window.addEventListener('mouseup', stopResize)
}

function onResize(e) {
  w.value = Math.max(MIN_W, resizeStartW + (e.clientX - resizeStartX))
  h.value = Math.max(MIN_H, resizeStartH + (e.clientY - resizeStartY))
}

function stopResize() {
  window.removeEventListener('mousemove', onResize)
  window.removeEventListener('mouseup', stopResize)
}

onUnmounted(() => {
  // Safety cleanup in case component unmounts mid-drag
  stopDrag()
  stopResize()
})
</script>

<style scoped>
.floating-panel {
  position: fixed;
  display: flex;
  flex-direction: column;
  border-radius: 12px;
  border: 1px solid var(--cs-border);
  background: var(--cs-bg-card);
  box-shadow: 0 8px 32px rgba(0, 0, 0, 0.45), 0 0 0 1px rgba(255, 255, 255, 0.04);
  overflow: hidden;
  backdrop-filter: blur(12px);
}

.floating-panel__header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  height: 36px;
  padding: 0 12px;
  background: var(--cs-bg-primary);
  border-bottom: 1px solid var(--cs-border);
  cursor: grab;
  user-select: none;
  flex-shrink: 0;
}

.floating-panel__header:active {
  cursor: grabbing;
}

.floating-panel__title {
  font-size: 12px;
  font-weight: 700;
  color: var(--cs-text-primary);
  text-transform: uppercase;
  letter-spacing: 0.05em;
}

.floating-panel__close {
  width: 22px;
  height: 22px;
  display: flex;
  align-items: center;
  justify-content: center;
  border: none;
  background: transparent;
  color: var(--cs-text-secondary);
  font-size: 12px;
  border-radius: 6px;
  cursor: pointer;
  transition: background 0.15s, color 0.15s;
}

.floating-panel__close:hover {
  background: rgba(244, 63, 94, 0.2);
  color: var(--cs-accent-red);
}

.floating-panel__body {
  flex: 1;
  min-height: 0;
  padding: 12px;
  overflow-y: auto;
  overflow-x: hidden;
}

.floating-panel__resize {
  position: absolute;
  right: 0;
  bottom: 0;
  width: 16px;
  height: 16px;
  cursor: nwse-resize;
}

/* Diagonal grip lines */
.floating-panel__resize::after {
  content: '';
  position: absolute;
  right: 4px;
  bottom: 4px;
  width: 8px;
  height: 8px;
  border-right: 2px solid var(--cs-text-secondary);
  border-bottom: 2px solid var(--cs-text-secondary);
  opacity: 0.3;
}
</style>
