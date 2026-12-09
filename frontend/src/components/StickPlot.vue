<template>
  <div class="stick-plot-container relative">
    <div class="flex items-center justify-between mb-2" v-if="!hideControls">
      <h3 class="text-sm font-bold text-(--cs-text-primary) uppercase tracking-wider">{{ label }}</h3>
      <div class="flex gap-0.5 items-center">
        <PopoutButton @popout="$emit('popout')" />
        <button @click="cycleMode"
          class="px-1.5 py-1 text-[10px] uppercase font-bold tracking-wider rounded text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover) transition-colors border border-transparent">
          {{ $t('stick.' + renderMode) }}
        </button>
        <CsTooltip :text="$t('stick.zoom_help', { zoom: zoomLevel.toFixed(1) })" position="bottom">
          <button @click="resetZoom"
            class="px-1.5 py-1 text-[10px] rounded transition-colors font-mono font-medium border border-transparent"
            :class="isViewModified ? 'text-(--cs-accent-blue) bg-(--cs-accent-blue)/5 border-(--cs-accent-blue)/20' : 'text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover)'">
            {{ zoomLevel.toFixed(1) }}x
          </button>
        </CsTooltip>
        <button @click="locked = !locked"
          class="p-1 rounded transition-colors flex items-center justify-center border border-transparent"
          :class="locked ? 'text-(--cs-accent-orange) bg-(--cs-accent-orange)/5 border-(--cs-accent-orange)/20' : 'text-(--cs-text-secondary) hover:text-(--cs-accent-orange) hover:bg-(--cs-bg-card-hover)'">
          <Pause v-if="locked" class="w-3.5 h-3.5" />
          <Play v-else class="w-3.5 h-3.5" />
        </button>
        <button @click="clearTrail"
          class="p-1 rounded text-(--cs-text-secondary) hover:text-(--cs-accent-red) hover:bg-(--cs-accent-red)/10 transition-colors flex items-center justify-center border border-transparent">
          <X class="w-3.5 h-3.5" />
        </button>
      </div>
    </div>
    <div class="relative w-full overflow-hidden rounded-lg select-none" style="padding-bottom: 100%;"
      :class="hideControls ? 'cursor-default' : (isDragging ? 'cursor-grabbing' : 'cursor-grab')"
      @wheel.prevent="handleWheel" @pointerdown="handlePointerDown" @pointermove="handlePointerMove"
      @pointerup="handlePointerUp" @pointercancel="handlePointerUp" @dblclick="handleDoubleClick">
      <canvas ref="canvasRef" class="absolute inset-0 w-full h-full" style="background: var(--cs-bg-primary-canvas);"></canvas>

      <!-- Circularity Stats Overlay -->
      <div v-if="isCircularityMode" class="absolute inset-0 flex items-center justify-center pointer-events-none">
        <div class="text-center bg-black/50 backdrop-blur-sm p-2 rounded-lg">
          <div class="text-[10px] text-white/70 uppercase">{{ $t('stick.avg_error') }}</div>
          <div class="text-xl font-bold font-mono text-white">{{ (avgError * 100).toFixed(1) }}%</div>
        </div>
      </div>
      <div class="absolute top-2 right-2" @pointerdown.stop @dblclick.stop>
        <CsTooltip :text="$t('stick.circularity_help')" position="bottom">
          <CircleDotDashed @click="isCircularityMode = !isCircularityMode"
            class="w-5 h-5 cursor-pointer hover:text-(--cs-text-primary) transition-colors select-none opacity-80 hover:opacity-100"
            :class="isCircularityMode ? 'text-(--cs-accent-blue)' : 'text-(--cs-text-secondary)'" />
        </CsTooltip>
      </div>
    </div>
    <div class="mt-2 flex flex-wrap justify-between items-center gap-y-2 cs-mono text-[11px] text-(--cs-text-secondary)"
      v-if="!hideControls">
      <div class="flex gap-2 tabular-nums tracking-tight">
        <span class="inline-flex w-[72px]">X: <span class="text-(--cs-text-primary) ml-1">{{ currentX.toFixed(5) }}</span></span>
        <span class="inline-flex w-[72px]">Y: <span class="text-(--cs-text-primary) ml-1">{{ currentY.toFixed(5) }}</span></span>
        <CsTooltip :text="$t('stick.radius_help')" position="top">
          <span class="cursor-help inline-flex w-[72px]">r: <span class="text-(--cs-text-primary) ml-1">{{
            currentRadius.toFixed(5) }}</span></span>
        </CsTooltip>
      </div>


    </div>

  </div>
</template>

<script setup>
import { ref, computed, watch, onMounted, onUnmounted, nextTick } from 'vue'
import PopoutButton from './PopoutButton.vue'
import CsTooltip from './CsTooltip.vue'
import { CircleDotDashed, Play, Pause, X } from 'lucide-vue-next';
import {
  STICK_PADDING_PX,
  applyPanDelta,
  applyResetOrToggleZoom,
  applyWheelZoom,
  computeStickAxisTicks,
  createStickViewportState,
  stepViewportAnimation
} from '../utils/stickPlotScale'

defineEmits(['popout'])

const props = defineProps({
  label: { type: String, default: 'Stick' },
  points: { type: Array, default: () => [] }, // [{x, y, t}, ...]
  maxPoints: { type: Number, default: 2500 },
  isActive: { type: Boolean, default: true },
  hideControls: { type: Boolean, default: false },  // overlay mode: hide all UI chrome
  resetSignal: { type: Number, default: 0 }          // increment to clear the trail
})

const canvasRef = ref(null)
const renderMode = ref('dots') // 'dots' | 'line' | 'both'
const viewport = createStickViewportState()
const zoomLevel = ref(1.0)
const offsetX = ref(0)
const offsetY = ref(0)
const isViewModified = ref(false)
const locked = ref(false)
const pointCount = ref(0) // Separate reactive counter for UI
const currentX = ref(0)
const currentY = ref(0)
const currentRadius = computed(() => {
  return Math.sqrt(currentX.value * currentX.value + currentY.value * currentY.value)
})

// Circularity State
const isCircularityMode = ref(false)
const circularityData = new Float32Array(360).fill(0)
const avgError = ref(0)

// Auto-clear when disabling circularity mode
watch(isCircularityMode, (newVal) => {
  if (!newVal) {
    clearTrail()
  }
})

// Non-reactive circular buffer for high performance trail rendering
// Avoids array allocation when buffer exceeds maxPoints
let trailBuffer = []
let trailHead = 0   // write pointer
let trailSize = 0   // current number of valid points

// Theme color management
const themeColors = {
  bg: '#0f1117',
  grid: 'rgba(255, 255, 255, 0.05)',
  gridMajor: 'rgba(255, 255, 255, 0.09)',
  gridLine: 'rgba(255, 255, 255, 0.12)',
  dot: '#f43f5e',
  circle: 'rgba(79, 140, 255, 0.3)',
  accent: '#4f8cff',
  text: '#ffffff',
  tickText: '#8b8fa3',
  tickMark: 'rgba(148, 163, 184, 0.42)',
  tickBg: 'rgba(15, 17, 23, 0.82)',
  tickBorder: 'rgba(255, 255, 255, 0.11)',
  tickBorderZero: 'rgba(79, 140, 255, 0.38)',
  // New colors
  fillBlue: 'rgba(79, 140, 255, 0.5)',
  fillOrange: 'rgba(255, 140, 0, 0.8)', // For overshoot
  fillGreen: 'rgba(50, 200, 100, 0.6)'
}

function updateThemeColors() {
  const style = getComputedStyle(document.documentElement)
  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  const hasBg = document.documentElement.classList.contains('has-bg')
  const cardRgb = style.getPropertyValue('--cs-card-rgb').trim() || (isLight ? '255, 255, 255' : '26, 29, 39')
  // 在覆盖层模式下使用透明 canvas 背景，使 OBS 只采集绘制的元素
  themeColors.bg = (hasBg || props.hideControls) ? 'transparent' : (style.getPropertyValue('--cs-bg-primary').trim() || '#0f1117')
  themeColors.grid = style.getPropertyValue('--cs-grid-color').trim() || 'rgba(255, 255, 255, 0.05)'
  themeColors.gridMajor = isLight ? 'rgba(15, 23, 42, 0.085)' : 'rgba(255, 255, 255, 0.09)'
  themeColors.gridLine = style.getPropertyValue('--cs-grid-line').trim() || 'rgba(255, 255, 255, 0.12)'
  themeColors.dot = style.getPropertyValue('--cs-viz-dot').trim() || '#f43f5e'
  themeColors.circle = style.getPropertyValue('--cs-viz-circle').trim() || 'rgba(79, 140, 255, 0.3)'
  themeColors.accent = style.getPropertyValue('--cs-accent-blue').trim() || (isLight ? '#3b82f6' : '#4f8cff')
  themeColors.text = style.getPropertyValue('--cs-text-primary').trim() || '#ffffff'
  themeColors.tickText = style.getPropertyValue('--cs-viz-text').trim() || (isLight ? '#64748b' : '#8b8fa3')
  themeColors.tickMark = isLight ? 'rgba(100, 116, 139, 0.48)' : 'rgba(148, 163, 184, 0.42)'
  themeColors.tickBg = (hasBg || props.hideControls)
    ? `rgba(${cardRgb}, 0.76)`
    : (isLight ? 'rgba(248, 250, 252, 0.86)' : 'rgba(15, 17, 23, 0.82)')
  themeColors.tickBorder = isLight ? 'rgba(148, 163, 184, 0.28)' : 'rgba(255, 255, 255, 0.11)'
  themeColors.tickBorderZero = isLight ? 'rgba(59, 130, 246, 0.35)' : 'rgba(79, 140, 255, 0.38)'

  offscreenDirty = true
}

let ctx = null
let canvasSize = 0
let dpr = 1
let animFrameId = null
let lastFrameTime = 0

// Offscreen canvases: static grid/boundaries below points, dynamic scale ticks above points
let offscreenCanvas = null
let offscreenCtx = null
let scaleOverlayCanvas = null
let scaleOverlayCtx = null
let hasScaleOverlay = false
let offscreenDirty = true  // true = needs redraw

// Track last zoom/offset to detect when background & scale overlay must be redrawn
let lastBgZoom = -1
let lastBgOffsetX = -1
let lastBgOffsetY = -1

// Dragging state
const isDragging = ref(false)
let activePointerId = null
let lastMouseX = 0
let lastMouseY = 0

function prefersReducedMotion() {
  return typeof window !== 'undefined' && window.matchMedia?.('(prefers-reduced-motion: reduce)').matches === true
}

function syncViewRefs() {
  const roundedZoom = Math.round(viewport.zoom * 1000) / 1000
  if (zoomLevel.value !== roundedZoom) zoomLevel.value = roundedZoom
  if (offsetX.value !== viewport.offsetX) offsetX.value = viewport.offsetX
  if (offsetY.value !== viewport.offsetY) offsetY.value = viewport.offsetY
  const modified =
    Math.abs(viewport.targetZoom - 1.0) > 1e-3 ||
    Math.abs(viewport.targetOffsetX) > 0.5 ||
    Math.abs(viewport.targetOffsetY) > 0.5
  if (isViewModified.value !== modified) isViewModified.value = modified
}

function cycleMode() {
  const modes = ['dots', 'line', 'both']
  const idx = modes.indexOf(renderMode.value)
  renderMode.value = modes[(idx + 1) % modes.length]
}

function handleWheel(e) {
  if (props.hideControls || !canvasRef.value || !canvasSize) return
  const rect = canvasRef.value.getBoundingClientRect()
  if (rect.width <= 0 || rect.height <= 0) return

  const cursorX = ((e.clientX - rect.left) / rect.width) * canvasSize
  const cursorY = ((e.clientY - rect.top) / rect.height) * canvasSize
  applyWheelZoom(viewport, {
    deltaY: e.deltaY,
    cursorX,
    cursorY,
    canvasSize,
    immediate: prefersReducedMotion()
  })
  syncViewRefs()
}

function handlePointerDown(e) {
  if (props.hideControls) return
  if (e.button === 0 || e.button === 1) {
    if (e.button === 1) e.preventDefault()
    isDragging.value = true
    activePointerId = e.pointerId
    lastMouseX = e.clientX
    lastMouseY = e.clientY
    e.currentTarget?.setPointerCapture?.(e.pointerId)
  }
}

function handlePointerMove(e) {
  if (!isDragging.value || e.pointerId !== activePointerId || !canvasRef.value) return
  const rect = canvasRef.value.getBoundingClientRect()
  const scaleX = rect.width > 0 ? canvasSize / rect.width : 1
  const scaleY = rect.height > 0 ? canvasSize / rect.height : 1
  const dx = (e.clientX - lastMouseX) * scaleX
  const dy = (e.clientY - lastMouseY) * scaleY
  lastMouseX = e.clientX
  lastMouseY = e.clientY
  applyPanDelta(viewport, dx, dy)
  syncViewRefs()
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
}

function handleDoubleClick() {
  if (props.hideControls) return
  resetZoom()
}

function resetZoom() {
  applyResetOrToggleZoom(viewport, { immediate: prefersReducedMotion() })
  syncViewRefs()
}

function clearTrail() {
  trailBuffer = new Array(props.maxPoints)
  trailHead = 0
  trailSize = 0
  pointCount.value = 0

  // Also reset circularity data
  circularityData.fill(0)
  avgError.value = 0
}

function initCanvas() {
  const canvas = canvasRef.value
  if (!canvas) return

  const rect = canvas.getBoundingClientRect()
  const nextSize = Math.floor(canvas.clientWidth || rect.width)
  if (nextSize <= 0) return

  dpr = window.devicePixelRatio || 1
  canvasSize = nextSize % 2 !== 0 ? nextSize - 1 : nextSize
  if (canvasSize <= 0) return

  canvas.width = canvasSize * dpr
  canvas.height = canvasSize * dpr
  ctx = canvas.getContext('2d', { alpha: true })
  ctx.scale(dpr, dpr)

  // Init offscreen background canvas at same logical size
  offscreenCanvas = document.createElement('canvas')
  offscreenCanvas.width = canvasSize * dpr
  offscreenCanvas.height = canvasSize * dpr
  offscreenCtx = offscreenCanvas.getContext('2d', { alpha: true })
  offscreenCtx.scale(dpr, dpr)

  // Init offscreen scale overlay canvas (drawn above points/trails)
  scaleOverlayCanvas = document.createElement('canvas')
  scaleOverlayCanvas.width = canvasSize * dpr
  scaleOverlayCanvas.height = canvasSize * dpr
  scaleOverlayCtx = scaleOverlayCanvas.getContext('2d', { alpha: true })
  scaleOverlayCtx.scale(dpr, dpr)

  offscreenDirty = true
  updateThemeColors()
}

// 将归一化的 [-1, 1] 逻辑坐标转换为 Canvas 像素坐标
// val: 摇杆输入值 (-1 到 1)
// zoom: 当前缩放倍数
function toCanvasX(val, zoom, ox = viewport.offsetX) {
  const half = canvasSize / 2
  // (half - STICK_PADDING_PX) 留出边距防止点贴边
  const scale = (half - STICK_PADDING_PX) * zoom
  // Canvas 坐标系：中心点 + (输入值 * 缩放比例) + 拖拽偏移量
  return half + val * scale + ox
}

function toCanvasY(val, zoom, oy = viewport.offsetY) {
  const half = canvasSize / 2
  const scale = (half - STICK_PADDING_PX) * zoom
  // 注意：Canvas Y 轴是向下的，而逻辑摇杆 Y 轴通常向上为正，因此在调用时可能需要对 val 取反
  return half + val * scale + oy
}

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

// 绘制静态背景（网格、十字准星、圆形边界等）到离屏 Canvas
// 这是一个性能优化：背景不需要每帧重新计算，只有在缩放或平移时才重绘
function drawStaticBackground(zoom, halfX, halfY, scaleLayout) {
  const size = canvasSize
  const oc = offscreenCtx
  const radiusPx = (size / 2 - STICK_PADDING_PX) * zoom

  if (themeColors.bg === 'transparent') {
    oc.clearRect(0, 0, size, size)
  } else {
    oc.fillStyle = themeColors.bg
    oc.fillRect(0, 0, size, size)
  }

  // 默认 1.0x 四分位参考网格，随动态网格淡入而淡出
  const defaultGridAlpha = 1 - scaleLayout.visibleAlpha
  if (defaultGridAlpha > 0.005) {
    oc.save()
    oc.globalAlpha = defaultGridAlpha
    oc.strokeStyle = themeColors.grid
    oc.lineWidth = 1
    const steps = [0.25, 0.5, 0.75, 1.0, -0.25, -0.5, -0.75, -1.0]
    steps.forEach(val => {
      const px = halfX + val * radiusPx
      const py = halfY + val * radiusPx
      if (px >= 0 && px <= size) {
        oc.beginPath(); oc.moveTo(px, 0); oc.lineTo(px, size); oc.stroke()
      }
      if (py >= 0 && py <= size) {
        oc.beginPath(); oc.moveTo(0, py); oc.lineTo(size, py); oc.stroke()
      }
    })
    oc.restore()
  }

  // 放大后的自适应次/主网格线（像素对齐防止发虚）
  if (scaleLayout.visibleAlpha > 0.005) {
    oc.save()
    oc.lineWidth = 1

    // 次网格线
    oc.globalAlpha = scaleLayout.visibleAlpha * 0.45
    oc.strokeStyle = themeColors.grid
    for (const line of scaleLayout.xGridLines) {
      if (line.isMajor) continue
      const p = Math.round(line.pos) + 0.5
      oc.beginPath(); oc.moveTo(p, 0); oc.lineTo(p, size); oc.stroke()
    }
    for (const line of scaleLayout.yGridLines) {
      if (line.isMajor) continue
      const p = Math.round(line.pos) + 0.5
      oc.beginPath(); oc.moveTo(0, p); oc.lineTo(size, p); oc.stroke()
    }

    // 主网格线
    oc.globalAlpha = scaleLayout.visibleAlpha
    oc.strokeStyle = themeColors.gridMajor
    for (const line of scaleLayout.xGridLines) {
      if (!line.isMajor) continue
      const p = Math.round(line.pos) + 0.5
      oc.beginPath(); oc.moveTo(p, 0); oc.lineTo(p, size); oc.stroke()
    }
    for (const line of scaleLayout.yGridLines) {
      if (!line.isMajor) continue
      const p = Math.round(line.pos) + 0.5
      oc.beginPath(); oc.moveTo(0, p); oc.lineTo(size, p); oc.stroke()
    }
    oc.restore()
  }

  // 中心十字准星 (虚线)
  oc.strokeStyle = themeColors.gridLine
  oc.lineWidth = 1.5
  if (halfX >= 0 && halfX <= size) {
    oc.beginPath(); oc.setLineDash([5, 5]); oc.moveTo(halfX, 0); oc.lineTo(halfX, size); oc.stroke(); oc.setLineDash([])
  }
  if (halfY >= 0 && halfY <= size) {
    oc.beginPath(); oc.setLineDash([5, 5]); oc.moveTo(0, halfY); oc.lineTo(size, halfY); oc.stroke(); oc.setLineDash([])
  }

  // 1.0 满幅度理论边界圆
  oc.strokeStyle = themeColors.circle
  oc.lineWidth = 1.5
  oc.beginPath()
  oc.arc(halfX, halfY, radiusPx, 0, Math.PI * 2)
  oc.stroke()

  // 正方形边界（用于观察“外切圆”偏差）
  oc.strokeStyle = themeColors.grid
  oc.lineWidth = 1
  oc.setLineDash([2, 2])
  oc.strokeRect(halfX - radiusPx, halfY - radiusPx, radiusPx * 2, radiusPx * 2)
  oc.setLineDash([])
}

function drawTickPill(sc, { isZero, label, rx, ry, pw, ph }) {
  drawRoundedRect(sc, rx, ry, pw, ph, 3.5)
  sc.fillStyle = themeColors.tickBg
  sc.fill()
  sc.lineWidth = 0.75
  sc.strokeStyle = isZero ? themeColors.tickBorderZero : themeColors.tickBorder
  sc.stroke()

  sc.fillStyle = isZero ? themeColors.accent : themeColors.tickText
  sc.fillText(label, rx + pw / 2, ry + ph / 2 + 0.5)
}

// 绘制动态边缘刻度尺与磨砂胶囊数值到独立离屏层（绘制于轨迹点之上）
function drawScaleOverlay(scaleLayout) {
  const sc = scaleOverlayCtx
  const size = canvasSize
  if (!sc || size <= 0) return

  sc.clearRect(0, 0, size, size)
  if (scaleLayout.visibleAlpha <= 0.005 || props.hideControls) return

  sc.save()

  // 边缘细微次刻度短线
  sc.globalAlpha = scaleLayout.visibleAlpha * 0.45
  sc.strokeStyle = themeColors.tickMark
  sc.lineWidth = 1
  for (const line of scaleLayout.xGridLines) {
    if (line.isMajor || line.pos < 4 || line.pos > size - 4) continue
    const p = Math.round(line.pos) + 0.5
    sc.beginPath(); sc.moveTo(p, size - 1); sc.lineTo(p, size - 3.5); sc.stroke()
  }
  for (const line of scaleLayout.yGridLines) {
    if (line.isMajor || line.pos < 4 || line.pos > size - 4) continue
    const p = Math.round(line.pos) + 0.5
    sc.beginPath(); sc.moveTo(1, p); sc.lineTo(3.5, p); sc.stroke()
  }

  const fontSize = size < 220 ? 9 : 10
  sc.font = `600 ${fontSize}px "JetBrains Mono", "Cascadia Code", Consolas, monospace`
  sc.textAlign = 'center'
  sc.textBaseline = 'middle'

  // X 轴底边刻度与数字胶囊（从左到右绘制）
  let lastRightEdge = -Infinity
  for (const tick of scaleLayout.xTicks) {
    sc.globalAlpha = tick.alpha
    const snapPos = Math.round(tick.pos) + 0.5
    sc.strokeStyle = tick.isZero ? themeColors.accent : themeColors.tickMark
    sc.lineWidth = tick.isZero ? 1.5 : 1
    sc.beginPath(); sc.moveTo(snapPos, size - 1); sc.lineTo(snapPos, size - 6); sc.stroke()

    const tw = sc.measureText(tick.label).width
    const pw = Math.ceil(tw + 8)
    const ph = fontSize + 5
    const rx = Math.round(Math.max(4, Math.min(size - pw - 4, tick.pos - pw / 2)))
    const ry = size - 7 - ph

    if (rx < lastRightEdge + 3) continue
    lastRightEdge = rx + pw

    drawTickPill(sc, { isZero: tick.isZero, label: tick.label, rx, ry, pw, ph })
  }

  // Y 轴左边刻度与数字胶囊（yTicks 按数值升序即屏幕由下到上存储，逆序遍历确保由上到下防重叠）
  let lastBottomEdge = -Infinity
  for (let i = scaleLayout.yTicks.length - 1; i >= 0; i--) {
    const tick = scaleLayout.yTicks[i]
    sc.globalAlpha = tick.alpha
    const snapPos = Math.round(tick.pos) + 0.5
    sc.strokeStyle = tick.isZero ? themeColors.accent : themeColors.tickMark
    sc.lineWidth = tick.isZero ? 1.5 : 1
    sc.beginPath(); sc.moveTo(1, snapPos); sc.lineTo(6, snapPos); sc.stroke()

    const tw = sc.measureText(tick.label).width
    const pw = Math.ceil(tw + 8)
    const ph = fontSize + 5
    const rx = 8
    const ry = Math.round(Math.max(4, Math.min(size - ph - 4, tick.pos - ph / 2)))

    if (ry < lastBottomEdge + 3) continue
    lastBottomEdge = ry + ph

    drawTickPill(sc, { isZero: tick.isZero, label: tick.label, rx, ry, pw, ph })
  }

  sc.restore()
}

function drawFrame(now = performance.now()) {
  if (!ctx || !canvasSize) {
    animFrameId = requestAnimationFrame(drawFrame)
    return
  }

  const dtMs = lastFrameTime > 0 ? now - lastFrameTime : 16
  lastFrameTime = now
  if (stepViewportAnimation(viewport, dtMs, canvasSize)) {
    syncViewRefs()
  }

  const zoom = viewport.zoom
  const curOffsetX = viewport.offsetX
  const curOffsetY = viewport.offsetY
  const size = canvasSize
  const halfX = size / 2 + curOffsetX
  const halfY = size / 2 + curOffsetY

  // Redraw offscreen background & scale overlay only when zoom/offset/theme changes
  if (offscreenDirty || zoom !== lastBgZoom || curOffsetX !== lastBgOffsetX || curOffsetY !== lastBgOffsetY) {
    const scaleLayout = computeStickAxisTicks({
      canvasSize: size,
      zoom,
      offsetX: curOffsetX,
      offsetY: curOffsetY
    })
    drawStaticBackground(zoom, halfX, halfY, scaleLayout)
    drawScaleOverlay(scaleLayout)
    hasScaleOverlay = scaleLayout.visibleAlpha > 0.005 && !props.hideControls
    lastBgZoom = zoom
    lastBgOffsetX = curOffsetX
    lastBgOffsetY = curOffsetY
    offscreenDirty = false
  }

  // Blit static background.
  // Source dimensions must use the offscreen canvas's physical pixel size
  // (canvasSize * dpr), not canvasSize alone — drawImage source coords are
  // always in native image pixels, unaffected by ctx.scale(dpr, dpr).
  // Using canvasSize as source at dpr≠1 reads only 1/dpr of the content
  // and stretches it, making the background circle larger than the drawn
  // points and causing the visible misalignment at non-100% DPI settings.
  if (themeColors.bg === 'transparent') {
    ctx.clearRect(0, 0, size, size)
  }
  ctx.drawImage(offscreenCanvas, 0, 0, offscreenCanvas.width, offscreenCanvas.height, 0, 0, size, size)

  const radiusPx = (canvasSize / 2 - STICK_PADDING_PX) * zoom

  // ─── 圆度测试模式渲染 (CIRCULARITY MODE) ───
  // 该模式下，我们将 360 度的每个角度切片，根据该角度下摇杆能达到的最大半径填充颜色
  if (isCircularityMode.value) {
    const stepRad = (Math.PI * 2) / 360

    for (let i = 0; i < 360; i++) {
      const val = circularityData[i]
      if (val <= 0.001) continue

      const theta = (i * Math.PI) / 180.0
      // Canvas 的 0 弧度为正右方，逆时针增加。为了对齐摇杆逻辑坐标，我们取负角度。
      const a0 = -theta - stepRad / 2
      const a1 = -theta + stepRad / 2

      if (val > 1.0) {
        // 绿色部分：圆心到 1.0 理论边界的填充
        ctx.fillStyle = themeColors.fillGreen
        ctx.beginPath()
        ctx.moveTo(halfX, halfY)
        ctx.arc(halfX, halfY, radiusPx, a0, a1)
        ctx.closePath()
        ctx.fill()

        // 橙色部分：超出 1.0 边界的部分（Overshoot），用于直观观察越界幅度
        ctx.fillStyle = themeColors.fillOrange
        ctx.beginPath()
        ctx.arc(halfX, halfY, val * radiusPx, a0, a1)
        ctx.arc(halfX, halfY, radiusPx, a1, a0, true)
        ctx.closePath()
        ctx.fill()
      } else {
        // 蓝色部分：未达到 1.0 边界的部分，表现为正常的物理反馈
        ctx.fillStyle = themeColors.fillBlue
        ctx.beginPath()
        ctx.moveTo(halfX, halfY)
        ctx.arc(halfX, halfY, val * radiusPx, a0, a1)
        ctx.closePath()
        ctx.fill()
      }
    }

    // 绘制当前摇杆位置的小白点
    ctx.fillStyle = themeColors.text
    ctx.beginPath()
    const curPx = Math.round(toCanvasX(currentX.value, zoom, curOffsetX))
    const curPy = Math.round(toCanvasY(-currentY.value, zoom, curOffsetY))
    ctx.arc(curPx, curPy, 5, 0, Math.PI * 2)
    ctx.fill()

  }
  else {
    // ─── 标准轨迹渲染 (STANDARD TRAIL) ───
    const len = trailSize
    const cap = trailBuffer.length
    // 环形缓冲区中最早的点索引
    const startIdx = cap > 0 ? (trailHead - len + cap) % cap : 0
    const getPoint = (i) => trailBuffer[(startIdx + i) % cap]
    const mode = renderMode.value

    if (len > 0) {
      // 模式：折线 (line)
      if (mode === 'line' || mode === 'both') {
        ctx.strokeStyle = themeColors.circle
        ctx.lineWidth = 1.5
        ctx.lineJoin = 'round'
        ctx.lineCap = 'round'
        ctx.beginPath()

        let first = true
        for (let i = 0; i < len; i++) {
          const p = getPoint(i)
          const px = toCanvasX(p.x, zoom, curOffsetX)
          const py = toCanvasY(-p.y, zoom, curOffsetY)

          // 如果点在可视范围外太远，断开路径以节省绘制性能
          if (px < -100 || px > size + 100 || py < -100 || py > size + 100) {
            first = true; continue
          }

          if (first) { ctx.moveTo(px, py); first = false }
          else { ctx.lineTo(px, py) }
        }
        ctx.stroke()
      }

      // 模式：散点 (dots)
      if (mode === 'dots' || mode === 'both') {
        ctx.fillStyle = themeColors.dot

        const oneOverLen = 1 / Math.max(len, 1)

        for (let i = 0; i < len; i++) {
          // 根据点的“新旧”程度计算透明度 (Alpha Fading)
          // 越新的点越明显，越旧的点越透明，从而产生“尾迹”视觉效果
          const age = (len - 1 - i) * oneOverLen
          const alpha = Math.max(0.08, 1.0 - age * 0.9)

          const p = getPoint(i)
          const px = toCanvasX(p.x, zoom, curOffsetX)
          const py = toCanvasY(-p.y, zoom, curOffsetY)

          if (px < 0 || px > size || py < 0 || py > size) continue

          ctx.globalAlpha = alpha
          // 使用小矩形而非圆形以提升绘制巨量散点时的 Canvas 效率
          ctx.fillRect(Math.floor(px), Math.floor(py), 1.5, 1.5)
        }
        ctx.globalAlpha = 1.0
      }

      // 绘制轨迹的最末端（即当前实时位置）的大点
      const last = getPoint(len - 1)
      const lx = Math.round(toCanvasX(last.x, zoom, curOffsetX))
      const ly = Math.round(toCanvasY(-last.y, zoom, curOffsetY))
      if (lx >= 0 && lx <= size && ly >= 0 && ly <= size) {
        ctx.save()
        // 重置变换矩阵为物理像素（1-to-1）
        ctx.setTransform(1, 0, 0, 1, 0, 0)

        // 将中心坐标与半径全部强制舍入为精确的物理像素整数
        const px = Math.round(lx * dpr)
        const py = Math.round(ly * dpr)
        const rOuter = Math.round(4 * dpr)
        const rInner = Math.round(2 * dpr)

        // 绘制外圈红色物理圆
        ctx.fillStyle = themeColors.dot
        ctx.beginPath(); ctx.arc(px, py, rOuter, 0, Math.PI * 2); ctx.fill()

        // 绘制内圈白色物理圆
        ctx.fillStyle = themeColors.text
        ctx.beginPath(); ctx.arc(px, py, rInner, 0, Math.PI * 2); ctx.fill()

        ctx.restore()
      }
    }
  }

  // 将刻度层叠加绘制在轨迹与采样点之上，保证放大读数清晰可辨
  if (hasScaleOverlay && scaleOverlayCanvas) {
    ctx.drawImage(scaleOverlayCanvas, 0, 0, scaleOverlayCanvas.width, scaleOverlayCanvas.height, 0, 0, size, size)
  }

  animFrameId = requestAnimationFrame(drawFrame)
}

watch(() => props.points, (newPoints) => {
  if (!newPoints || newPoints.length === 0) return

  if (locked.value) return;

  // 1. Handle Standard Trail Buffer
  if (!isCircularityMode.value) {
    const cap = props.maxPoints
    // Ensure buffer is allocated at correct capacity
    if (trailBuffer.length !== cap) {
      trailBuffer = new Array(cap)
      trailHead = 0
      trailSize = 0
    }
    for (let i = 0; i < newPoints.length; i++) {
      trailBuffer[trailHead] = newPoints[i]
      trailHead = (trailHead + 1) % cap
      if (trailSize < cap) trailSize++
    }
    pointCount.value = trailSize
  }

  // 2. 圆度测试逻辑 (Circularity Logic)
  // 始终更新当前的 XY 坐标用于文本数值显示
  const last = newPoints[newPoints.length - 1]
  currentX.value = last.x
  currentY.value = last.y

  if (isCircularityMode.value) {
    // 将新采样点分配到 360 个角度桶 (Bins) 中
    for (const p of newPoints) {
      const x = p.x
      const y = p.y // 逻辑 Y 轴坐标
      const len = Math.sqrt(x * x + y * y)

      // 计算极坐标角度 (Theta)。
      // Math.atan2(y, x) 返回弧度值 [-PI, PI]。
      let theta = Math.atan2(y, x)
      if (theta < 0) theta += 2 * Math.PI

      const degrees = (theta * 180.0) / Math.PI
      const idx = Math.floor(degrees) % 360

      // 更新该角度下的最大半径值 (Max Hold 策略)
      // 只有当新的推力超过该角度之前记录的值时才更新，从而记录“最外周”的物理轮廓
      if (len > circularityData[idx]) {
        circularityData[idx] = len
      }
    }

    // 更新统计数据：计算平均误差
    // 平均误差 = Σ|r - 1.0| / 已记录数据的桶数量
    let sumError = 0
    let count = 0
    for (let i = 0; i < 360; i++) {
      const r = circularityData[i]
      if (r > 0.05) { // 过滤掉中心死区附近的噪声点
        sumError += Math.abs(r - 1.0)
        count++
      }
    }
    avgError.value = count > 0 ? (sumError / count) : 0
  }

}, { deep: false })

// Pause/resume rAF loop based on visibility
watch(() => props.isActive, (active) => {
  if (active) {
    lastFrameTime = 0
    if (!animFrameId) {
      animFrameId = requestAnimationFrame(drawFrame)
    }
  } else {
    lastFrameTime = 0
    if (animFrameId) {
      cancelAnimationFrame(animFrameId)
      animFrameId = null
    }
  }
})

// Watch for maxPoints change to truncate immediately
watch(() => props.maxPoints, (newLimit) => {
  // Rebuild circular buffer at new capacity, preserving most recent points
  const cap = trailBuffer.length
  const startIdx = cap > 0 ? (trailHead - trailSize + cap) % cap : 0
  const keepCount = Math.min(trailSize, newLimit)
  const newBuf = new Array(newLimit)
  for (let i = 0; i < keepCount; i++) {
    newBuf[i] = trailBuffer[(startIdx + trailSize - keepCount + i) % cap]
  }
  trailBuffer = newBuf
  trailHead = keepCount % newLimit
  trailSize = keepCount
  pointCount.value = trailSize
})

// Expose reset method for parent
defineExpose({
  reset: clearTrail
})

// 外部重置信号，用于覆盖层模式在切换设备时清空轨迹
watch(() => props.resetSignal, () => {
  clearTrail()
})

let observer = null
let resizeObserver = null

onMounted(async () => {
  await nextTick()
  initCanvas()
  animFrameId = requestAnimationFrame(drawFrame)

  // ResizeObserver handles both window resize and panel-switch layout changes
  // where getBoundingClientRect() returns 0 on first mount inside hidden tabs
  resizeObserver = new ResizeObserver(() => {
    initCanvas()
  })
  if (canvasRef.value) {
    resizeObserver.observe(canvasRef.value)
  }

  // Listen for theme changes
  observer = new MutationObserver((mutations) => {
    mutations.forEach((mutation) => {
      if (mutation.type === 'attributes' &&
        (mutation.attributeName === 'data-theme' || mutation.attributeName === 'class')) {
        updateThemeColors()
      }
    })
  })
  observer.observe(document.documentElement, { attributes: true, attributeFilter: ['data-theme', 'class'] })
})

onUnmounted(() => {
  if (animFrameId) cancelAnimationFrame(animFrameId)
  if (resizeObserver) resizeObserver.disconnect()
  if (observer) observer.disconnect()
})
</script>
