<template>
  <div
    ref="containerRef"
    class="relative w-full h-full overflow-hidden rounded-lg select-none"
    :class="minimal ? 'cursor-default' : (isDragging ? 'cursor-grabbing' : 'cursor-crosshair')"
    :style="minimal ? undefined : { background: 'var(--cs-bg-primary-canvas)' }"
    @wheel.prevent="handleWheel"
    @pointerdown="handlePointerDown"
    @pointermove="handlePointerMove"
    @pointerup="handlePointerUp"
    @pointercancel="handlePointerUp"
    @pointerleave="handlePointerLeave"
    @dblclick="resetView"
    @contextmenu.prevent
  >
    <canvas ref="canvasRef" class="block w-full h-full"></canvas>

    <!-- Hover Tooltip -->
    <Transition name="latency-tooltip">
      <div
        v-if="!minimal && hoverPoint"
        class="absolute pointer-events-none z-30 px-2.5 py-1.5 bg-(--cs-bg-tooltip)/95 border border-(--cs-border) rounded-md shadow-xl cs-mono flex flex-col gap-0.5 backdrop-blur-md whitespace-nowrap"
        :style="tooltipStyle"
      >
        <div class="flex items-center justify-between gap-4">
          <span class="text-[9px] text-(--cs-text-secondary) uppercase">Latency</span>
          <span class="text-[10px] font-bold text-(--cs-accent-green)">{{ hoverPoint.v.toFixed(3) }} ms</span>
        </div>
        <div class="flex items-center justify-between gap-4">
          <span class="text-[9px] text-(--cs-text-secondary) uppercase">Rate</span>
          <span class="text-[10px] font-bold text-(--cs-accent-blue)">{{ (1000 / hoverPoint.v).toFixed(1) }} Hz</span>
        </div>
        <div class="flex items-center justify-between gap-4">
          <span class="text-[9px] text-(--cs-text-secondary) uppercase">Time</span>
          <span class="text-[10px] text-(--cs-text-primary)">{{ formatLatencyRelativeOffset(hoverPoint.relMs) }}</span>
        </div>
      </div>
    </Transition>

    <!-- Zoom / Window Controls (Top Right) -->
    <div v-if="!minimal" class="absolute top-2 right-2 flex items-center gap-1.5 pointer-events-none z-20">
      <Transition name="latency-hud">
        <button
          v-if="isViewModified"
          @click.stop="resetView"
          @pointerdown.stop
          @dblclick.stop
          class="pointer-events-auto px-2 py-1 rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) text-[10px] border border-(--cs-accent-blue)/30 hover:bg-(--cs-accent-blue)/30 backdrop-blur-sm transition-all shadow-lg active:scale-95 uppercase flex items-center h-6 cs-mono font-medium"
        >
          {{ $t('common.reset') }}
        </button>
      </Transition>
      <div
        class="px-2 py-1 rounded text-[10px] border backdrop-blur-sm shadow-lg flex items-center h-6 cs-mono font-medium transition-colors"
        :class="isViewModified
          ? 'bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) border-(--cs-accent-blue)/30'
          : 'bg-(--cs-bg-card)/80 text-(--cs-text-secondary) border-(--cs-border)'"
      >
        <span>{{ windowDurationLabel }}</span>
        <span class="mx-1 opacity-35">|</span>
        <span>{{ zoomXLabel }}</span>
        <template v-if="!isAutoHzView">
          <span class="mx-1 opacity-35">|</span>
          <span>Y: {{ hzSpanLabel }}</span>
        </template>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, computed, onMounted, onUnmounted, watch } from 'vue'
import {
  AUTO_SCALE_MAX_SAMPLES,
  LATENCY_DEFAULT_MAX_HZ,
  LATENCY_DEFAULT_MIN_HZ,
  applyLatencyDotSizeWheel,
  applyLatencyPan,
  applyLatencyResetView,
  applyLatencyWheelX,
  applyLatencyWheelY,
  computeLatencyAxisTicks,
  computeWindowAutoHzRange,
  computeWindowAverageHz,
  createLatencyViewportState,
  createStabilizedAutoHzState,
  createStabilizedAvgHzState,
  formatLatencyAvgHz,
  formatLatencyHzSpan,
  formatLatencyRelativeOffset,
  formatLatencyWindowDuration,
  requestImmediateAutoHzSample,
  requestImmediateAvgHzSample,
  resetStabilizedAutoHzState,
  resetStabilizedAvgHzState,
  stepLatencyViewport,
  stepStabilizedAutoHzRange,
  stepStabilizedAvgHz,
  transitionStabilizedAutoHzFrom
} from '../utils/latencyPlotScale'

const props = defineProps({
  buf: Object, // { t: Float64Array, v: Float64Array, head: number, count: number, capacity: number }
  tick: Number,
  timeWindow: { type: Number, default: 5000 },
  maxMs: { type: Number, default: 8 },
  isActive: { type: Boolean, default: true },
  isRecording: { type: Boolean, default: true },
  minimal: { type: Boolean, default: false },
  colors: Object
})

const containerRef = ref(null)
const canvasRef = ref(null)

// 视口与自适应频率范围状态
const initialWindow = props.minimal ? 2000 : props.timeWindow
const initialMaxHz = props.minimal ? 1000 : LATENCY_DEFAULT_MAX_HZ
const viewport = createLatencyViewportState(initialWindow, LATENCY_DEFAULT_MIN_HZ, initialMaxHz)

// 供 UI 徽章绑定的轻量响应式状态，仅在数值变化时同步
const viewWindowMs = ref(viewport.windowMs)
const viewMinHz = ref(viewport.minHz)
const viewMaxHz = ref(viewport.maxHz)
const isAutoHzView = ref(viewport.isAutoHz)
const isViewModified = ref(false)

const isDragging = ref(false)
let activePointerId = null
let lastMouseX = 0
let lastMouseY = 0

// 画布逻辑尺寸与 DPR 缓存，避免在 rAF 中触发布局回流
let cssWidth = 0
let cssHeight = 0
let currentDpr = 1

// Hover state
const hoverPoint = ref(null)
const hoverX = ref(0)
const hoverY = ref(0)
let hoverAnimAlpha = 0

// 可复用的自动缩放采样缓冲、像素去重缓冲与稳定状态，避免热路径内重复分配
const autoScaleScratch = new Float64Array(AUTO_SCALE_MAX_SAMPLES)
let pixelCache = new Int32Array(0)
const autoHzState = createStabilizedAutoHzState()
const avgHzState = createStabilizedAvgHzState()
let lastBufCount = 0
let lastNewestTs = -Infinity
let lastFrameTime = 0
let sessionOriginMs = null

const windowDurationLabel = computed(() => formatLatencyWindowDuration(viewWindowMs.value))
const zoomXLabel = computed(() => {
  const baseWin = Math.max(10, props.timeWindow || 5000)
  return `${(baseWin / Math.max(1, viewWindowMs.value)).toFixed(1)}x`
})
const hzSpanLabel = computed(() => formatLatencyHzSpan(Math.max(1, viewMaxHz.value - viewMinHz.value)))

const tooltipStyle = computed(() => {
  const w = cssWidth || 600
  const x = Math.max(76, Math.min(w - 76, hoverX.value))
  const showBelow = hoverY.value < 86
  return {
    left: `${x}px`,
    top: `${showBelow ? hoverY.value + 16 : hoverY.value - 16}px`,
    transform: showBelow ? 'translate(-50%, 0%)' : 'translate(-50%, -100%)'
  }
})

function prefersReducedMotion() {
  return typeof window !== 'undefined' && window.matchMedia?.('(prefers-reduced-motion: reduce)').matches === true
}

function syncViewRefs() {
  if (Math.abs(viewWindowMs.value - viewport.windowMs) > 0.05) {
    viewWindowMs.value = viewport.windowMs
  }
  if (Math.abs(viewMinHz.value - viewport.minHz) > 0.05) {
    viewMinHz.value = viewport.minHz
  }
  if (Math.abs(viewMaxHz.value - viewport.maxHz) > 0.05) {
    viewMaxHz.value = viewport.maxHz
  }
  if (isAutoHzView.value !== viewport.isAutoHz) {
    isAutoHzView.value = viewport.isAutoHz
  }
  const baseWin = props.minimal ? 2000 : props.timeWindow
  const modified =
    !viewport.isAutoHz ||
    Math.abs(viewport.targetWindowMs - baseWin) > 1 ||
    Math.abs(viewport.targetOffsetXMs) > 0.5
  if (isViewModified.value !== modified) {
    isViewModified.value = modified
  }
}

watch(() => props.timeWindow, (val) => {
  if (!isViewModified.value && !isDragging.value && !props.minimal) {
    viewport.windowMs = val
    viewport.targetWindowMs = val
    if (viewport.isAutoHz) requestImmediateAutoHzSample(autoHzState)
    requestImmediateAvgHzSample(avgHzState)
    syncViewRefs()
  }
})

function resetView() {
  if (props.minimal) return
  const wasManualHz = !viewport.isAutoHz
  const prevMinHz = viewport.minHz
  const prevMaxHz = viewport.maxHz
  const immediate = prefersReducedMotion()

  applyLatencyResetView(viewport, {
    defaultWindowMs: props.timeWindow,
    immediate
  })

  if (wasManualHz && !immediate) {
    // 从手动 Hz 视窗平滑过渡回自动高度范围
    transitionStabilizedAutoHzFrom(autoHzState, prevMinHz, prevMaxHz)
  } else {
    resetStabilizedAutoHzState(autoHzState)
  }
  requestImmediateAvgHzSample(avgHzState)
  syncViewRefs()
}

// 处理滚轮缩放逻辑（时间 / 频率 / 散点尺寸）
function handleWheel(e) {
  if (props.minimal || !canvasRef.value || cssWidth <= 0 || cssHeight <= 0) return
  const rect = canvasRef.value.getBoundingClientRect()
  if (rect.width <= 0 || rect.height <= 0) return

  const mx = ((e.clientX - rect.left) / rect.width) * cssWidth
  const my = ((e.clientY - rect.top) / rect.height) * cssHeight
  const immediate = prefersReducedMotion()

  if (e.shiftKey) {
    applyLatencyWheelY(viewport, {
      deltaY: e.deltaY,
      cursorY: my,
      cssHeight,
      immediate
    })
  } else if (e.ctrlKey) {
    applyLatencyDotSizeWheel(viewport, {
      deltaY: e.deltaY,
      immediate
    })
  } else {
    applyLatencyWheelX(viewport, {
      deltaY: e.deltaY,
      cursorX: mx,
      cssWidth,
      defaultWindowMs: props.timeWindow,
      immediate
    })
    if (viewport.isAutoHz) requestImmediateAutoHzSample(autoHzState)
    requestImmediateAvgHzSample(avgHzState)
  }

  syncViewRefs()
}

function handlePointerDown(e) {
  if (props.minimal) return
  if (e.button === 1 || e.button === 0) {
    if (e.button === 1) e.preventDefault()
    isDragging.value = true
    activePointerId = e.pointerId
    lastMouseX = e.clientX
    lastMouseY = e.clientY
    hoverPoint.value = null
    e.currentTarget?.setPointerCapture?.(e.pointerId)
  }
}

function handlePointerMove(e) {
  const canvas = canvasRef.value
  if (!canvas || cssWidth <= 0 || cssHeight <= 0) return
  const rect = canvas.getBoundingClientRect()
  if (rect.width <= 0 || rect.height <= 0) return

  const scaleX = cssWidth / rect.width
  const scaleY = cssHeight / rect.height

  if (isDragging.value) {
    if (e.pointerId !== activePointerId) return
    const dxCss = (e.clientX - lastMouseX) * scaleX
    const dyCss = (e.clientY - lastMouseY) * scaleY
    lastMouseX = e.clientX
    lastMouseY = e.clientY

    applyLatencyPan(viewport, {
      dxCss,
      dyCss,
      cssWidth,
      cssHeight
    })
    requestImmediateAvgHzSample(avgHzState)
    hoverPoint.value = null
    syncViewRefs()
    return
  }

  if (props.minimal || !props.buf || props.buf.count < 1) {
    hoverPoint.value = null
    return
  }

  const mx = (e.clientX - rect.left) * scaleX
  const my = (e.clientY - rect.top) * scaleY

  const b = props.buf
  const count = b.count
  const lastIdx = (b.head + count - 1) % b.capacity
  const baseNow = props.isRecording ? performance.now() : b.t[lastIdx]
  const now = baseNow - viewport.offsetXMs
  const windowMs = viewport.windowMs
  const rangeHz = Math.max(1, viewport.maxHz - viewport.minHz)

  let bestPoint = null
  let minDist = 20

  // 反向遍历当前可视窗口内的数据点，结合单调时间截断加速检索
  for (let i = 0; i < count; i++) {
    const idx = (b.head + count - 1 - i + b.capacity) % b.capacity
    const t = b.t[idx]
    const diff = now - t
    if (diff < 0) continue
    if (diff > windowMs) break

    const px = cssWidth - (diff / windowMs) * cssWidth
    if (px > mx + minDist) continue
    if (px < mx - minDist) break

    const val = b.v[idx]
    if (val <= 0) continue
    const hz = 1000 / val
    if (hz < viewport.minHz || hz > viewport.maxHz) continue

    const perc = (hz - viewport.minHz) / rangeHz
    const py = (1 - perc) * cssHeight

    const dist = Math.hypot(mx - px, my - py)
    if (dist < minDist) {
      minDist = dist
      const relMs = sessionOriginMs !== null ? (t - sessionOriginMs) : (t - baseNow)
      bestPoint = { t, v: val, relMs, px, py }
    }
  }

  if (bestPoint) {
    hoverPoint.value = bestPoint
    hoverX.value = bestPoint.px
    hoverY.value = bestPoint.py
  } else {
    hoverPoint.value = null
  }
}

function handlePointerUp(e) {
  if (e && activePointerId !== null && e.pointerId !== undefined && e.pointerId !== activePointerId) return
  if (activePointerId !== null) {
    try {
      e?.currentTarget?.releasePointerCapture?.(activePointerId)
    } catch {
      // 指针捕获可能已被浏览器提前释放
    }
  }
  isDragging.value = false
  activePointerId = null
}

function handlePointerLeave() {
  if (!isDragging.value) {
    hoverPoint.value = null
  }
}

const cachedColors = {
  bg: '#1a1d27',
  gridMinor: 'rgba(255, 255, 255, 0.06)',
  gridMajor: 'rgba(255, 255, 255, 0.09)',
  refLine: 'rgba(79, 140, 255, 0.24)',
  zeroLine: 'rgba(255, 255, 255, 0.16)',
  accent: '#4f8cff',
  dot: '#4f8cff',
  textPrimary: '#e4e6ef',
  tickText: '#8b8fa3',
  tickMark: 'rgba(148, 163, 184, 0.42)',
  tickBg: 'rgba(15, 17, 23, 0.82)',
  tickBorder: 'rgba(255, 255, 255, 0.11)',
  tickBorderHighlight: 'rgba(79, 140, 255, 0.38)',
  crosshair: 'rgba(255, 255, 255, 0.25)',
  avgLine: '#fb923c',
  avgLineGlow: 'rgba(15, 17, 23, 0.72)',
  avgBorder: 'rgba(251, 146, 60, 0.48)'
}

function updateCachedColors() {
  const style = getComputedStyle(document.documentElement)
  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  const hasBg = document.documentElement.classList.contains('has-bg')
  const cardRgb = style.getPropertyValue('--cs-card-rgb').trim() || (isLight ? '255, 255, 255' : '26, 29, 39')

  cachedColors.bg = style.getPropertyValue('--cs-bg-card').trim() || (isLight ? '#ffffff' : '#1a1d27')
  cachedColors.gridMinor = style.getPropertyValue('--cs-grid-color').trim() || (isLight ? 'rgba(0, 0, 0, 0.04)' : 'rgba(255, 255, 255, 0.06)')
  cachedColors.gridMajor = isLight ? 'rgba(15, 23, 42, 0.085)' : 'rgba(255, 255, 255, 0.09)'
  cachedColors.refLine = isLight ? 'rgba(59, 130, 246, 0.24)' : 'rgba(79, 140, 255, 0.24)'
  cachedColors.zeroLine = style.getPropertyValue('--cs-grid-line').trim() || (isLight ? 'rgba(15, 23, 42, 0.16)' : 'rgba(255, 255, 255, 0.16)')
  cachedColors.accent = style.getPropertyValue('--cs-accent-blue').trim() || (isLight ? '#3b82f6' : '#4f8cff')
  cachedColors.dot = cachedColors.accent
  cachedColors.textPrimary = style.getPropertyValue('--cs-text-primary').trim() || (isLight ? '#1e293b' : '#e4e6ef')
  cachedColors.tickText = style.getPropertyValue('--cs-viz-text').trim() || (isLight ? '#64748b' : '#8b8fa3')
  cachedColors.tickMark = isLight ? 'rgba(100, 116, 139, 0.48)' : 'rgba(148, 163, 184, 0.42)'
  cachedColors.tickBg = hasBg
    ? `rgba(${cardRgb}, 0.76)`
    : (isLight ? 'rgba(248, 250, 252, 0.88)' : 'rgba(15, 17, 23, 0.82)')
  cachedColors.tickBorder = isLight ? 'rgba(148, 163, 184, 0.28)' : 'rgba(255, 255, 255, 0.11)'
  cachedColors.tickBorderHighlight = isLight ? 'rgba(59, 130, 246, 0.35)' : 'rgba(79, 140, 255, 0.38)'
  cachedColors.crosshair = isLight ? 'rgba(15, 23, 42, 0.24)' : 'rgba(255, 255, 255, 0.25)'
  cachedColors.avgLine = style.getPropertyValue('--cs-accent-orange').trim() || (isLight ? '#f59e0b' : '#fb923c')
  cachedColors.avgLineGlow = isLight ? 'rgba(255, 255, 255, 0.72)' : 'rgba(15, 17, 23, 0.72)'
  cachedColors.avgBorder = isLight ? 'rgba(245, 158, 11, 0.5)' : 'rgba(251, 146, 60, 0.48)'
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

function drawTickPill(c, { isHighlight, label, rx, ry, pw, ph }) {
  drawRoundedRect(c, rx, ry, pw, ph, 3.5)
  c.fillStyle = cachedColors.tickBg
  c.fill()
  c.lineWidth = 0.75
  c.strokeStyle = isHighlight ? cachedColors.tickBorderHighlight : cachedColors.tickBorder
  c.stroke()

  c.fillStyle = isHighlight ? cachedColors.accent : cachedColors.tickText
  c.fillText(label, rx + pw / 2, ry + ph / 2 + 0.5)
}

function draw(frameNowMs = performance.now()) {
  const canvas = canvasRef.value
  if (!canvas || !props.isActive || cssWidth <= 0 || cssHeight <= 0) return

  const ctx = canvas.getContext('2d')
  if (!ctx) return

  const dpr = currentDpr || 1
  const w = canvas.width
  const h = canvas.height
  if (w <= 0 || h <= 0) return

  const dtMs = lastFrameTime > 0 ? frameNowMs - lastFrameTime : 16
  lastFrameTime = frameNowMs

  // 驱动视口缩放/平移平滑缓动动画
  if (stepLatencyViewport(viewport, { dtMs })) {
    syncViewRefs()
  }

  // 驱动悬停十字准星淡入淡出动画
  const hoverTarget = (!props.minimal && hoverPoint.value) ? 1 : 0
  if (prefersReducedMotion()) {
    hoverAnimAlpha = hoverTarget
  } else {
    const hoverAlphaStep = 1 - Math.exp(-Math.max(0, Math.min(50, dtMs)) / 90)
    hoverAnimAlpha += (hoverTarget - hoverAnimAlpha) * hoverAlphaStep
    if (Math.abs(hoverTarget - hoverAnimAlpha) < 0.01) hoverAnimAlpha = hoverTarget
  }

  ctx.clearRect(0, 0, w, h)

  const b = props.buf
  const count = b ? b.count : 0
  let newestTs = -Infinity
  let lastIdx = 0

  const prevCount = lastBufCount
  if (count >= 1) {
    lastIdx = (b.head + count - 1) % b.capacity
    newestTs = b.t[lastIdx]
    // 缓冲区被清空或重新开始采样时重置自动高度状态、均值状态与时间原点
    if (count < prevCount || newestTs < lastNewestTs) {
      resetStabilizedAutoHzState(autoHzState)
      resetStabilizedAvgHzState(avgHzState)
      sessionOriginMs = b.t[b.head % b.capacity]
    } else if (sessionOriginMs === null) {
      sessionOriginMs = b.t[b.head % b.capacity]
    }
    lastBufCount = count
    lastNewestTs = newestTs
  } else {
    lastBufCount = 0
    lastNewestTs = -Infinity
    resetStabilizedAutoHzState(autoHzState)
    resetStabilizedAvgHzState(avgHzState)
    if (props.isRecording) {
      if (prevCount > 0 || sessionOriginMs === null) {
        sessionOriginMs = frameNowMs
      }
    } else {
      sessionOriginMs = null
    }
  }

  const baseNow = count >= 1 ? (props.isRecording ? frameNowMs : newestTs) : frameNowMs
  const now = baseNow - viewport.offsetXMs
  const windowMs = viewport.windowMs
  const endTimeMs = sessionOriginMs !== null ? (now - sessionOriginMs) : -viewport.offsetXMs

  // 使用 P1 ~ P99 分位数结合采样节流、死区迟滞与指数平滑缩放 Y 轴
  if (count >= 1 && viewport.isAutoHz) {
    const autoRange = stepStabilizedAutoHzRange(
      autoHzState,
      frameNowMs,
      () => computeWindowAutoHzRange(b, now, windowMs, autoScaleScratch)
    )
    if (autoRange) {
      viewport.minHz = autoRange.minHz
      viewport.maxHz = autoRange.maxHz
      viewport.targetMinHz = autoRange.minHz
      viewport.targetMaxHz = autoRange.maxHz
      syncViewRefs()
    }
  }

  const minHz = viewport.minHz
  const maxHz = viewport.maxHz
  const rangeHz = Math.max(1, maxHz - minHz)

  // 计算当前可视窗口物理平均回报率，节流并平滑更新平均值轴线
  const currentAvgHz = count >= 1
    ? stepStabilizedAvgHz(
      avgHzState,
      frameNowMs,
      () => computeWindowAverageHz(b, now, windowMs),
      prefersReducedMotion()
    )
    : null

  let scaleLayout = null
  if (!props.minimal) {
    scaleLayout = computeLatencyAxisTicks({
      cssWidth,
      cssHeight,
      windowMs,
      offsetXMs: viewport.offsetXMs,
      minHz,
      maxHz,
      endTimeMs
    })

    // ─── 1. 自适应背景网格与标准回报率参考线（CSS 逻辑像素，半像素对齐） ───
    ctx.save()
    ctx.scale(dpr, dpr)
    ctx.lineWidth = 1

    // 次网格线
    ctx.globalAlpha = 0.45
    ctx.strokeStyle = cachedColors.gridMinor
    for (const line of scaleLayout.xGridLines) {
      if (line.isMajor) continue
      const p = Math.round(line.pos) + 0.5
      ctx.beginPath(); ctx.moveTo(p, 0); ctx.lineTo(p, cssHeight); ctx.stroke()
    }
    for (const line of scaleLayout.yGridLines) {
      if (line.isMajor) continue
      const p = Math.round(line.pos) + 0.5
      ctx.beginPath(); ctx.moveTo(0, p); ctx.lineTo(cssWidth, p); ctx.stroke()
    }

    // 主网格线
    ctx.globalAlpha = 1
    ctx.strokeStyle = cachedColors.gridMajor
    for (const line of scaleLayout.xGridLines) {
      if (!line.isMajor || line.isReference) continue
      const p = Math.round(line.pos) + 0.5
      ctx.beginPath(); ctx.moveTo(p, 0); ctx.lineTo(p, cssHeight); ctx.stroke()
    }
    for (const line of scaleLayout.yGridLines) {
      if (!line.isMajor || line.isReference) continue
      const p = Math.round(line.pos) + 0.5
      ctx.beginPath(); ctx.moveTo(0, p); ctx.lineTo(cssWidth, p); ctx.stroke()
    }

    // 标准回报率水平参考虚线（125/250/500/1000/2000/4000/8000/16000Hz）
    ctx.strokeStyle = cachedColors.refLine
    ctx.setLineDash([4, 4])
    for (const refLine of scaleLayout.referenceLines) {
      const p = Math.round(refLine.pos) + 0.5
      ctx.beginPath(); ctx.moveTo(0, p); ctx.lineTo(cssWidth, p); ctx.stroke()
    }

    // 0s 实时基准参考虚线
    if (scaleLayout.zeroTimeX >= -2 && scaleLayout.zeroTimeX <= cssWidth + 2) {
      const p = Math.round(scaleLayout.zeroTimeX) + 0.5
      ctx.strokeStyle = cachedColors.zeroLine
      ctx.lineWidth = 1.25
      ctx.setLineDash([5, 5])
      ctx.beginPath(); ctx.moveTo(p, 0); ctx.lineTo(p, cssHeight); ctx.stroke()
    }
    ctx.setLineDash([])
    ctx.restore()
  }

  // ─── 2. 散点数据与实时动态指示层（物理像素绘制，保持高频性能） ───
  if (!props.minimal && props.isRecording && Math.abs(viewport.offsetXMs) < 1 && !isDragging.value) {
    ctx.fillStyle = cachedColors.accent + '33'
    ctx.fillRect(w - 2 * dpr, 0, 2 * dpr, h)
  }

  const timeZoom = 5000 / windowMs
  const hzZoom = 1000 / rangeHz
  const zoomScale = Math.max(1, timeZoom, rangeHz / 500)
  const dotSize = (props.minimal ? 1.2 : (viewport.dotSize + Math.log2(zoomScale) * 0.3)) * dpr

  if (count >= 1) {
    const densityFactor = Math.sqrt(timeZoom * hzZoom)
    const alpha = props.minimal ? 0.8 : Math.max(0.35, Math.min(0.88, 0.62 * densityFactor))

    ctx.save()
    ctx.fillStyle = cachedColors.dot
    ctx.globalAlpha = alpha

    // 复用组件局部像素去重缓存，避免在 8KHz 高刷下向 GPU 发送重叠像素的 fillRect
    const maxPy = Math.ceil(h) + 10
    if (pixelCache.length < maxPy) {
      pixelCache = new Int32Array(maxPy * 2)
    }
    pixelCache.fill(-1, 0, maxPy)

    const halfDot = dotSize / 2
    for (let i = 0; i < count; i++) {
      const idx = (b.head + count - 1 - i + b.capacity) % b.capacity
      const t = b.t[idx]
      const diff = now - t
      if (diff < 0) continue
      if (diff > windowMs) break

      const val = b.v[idx]
      if (val <= 0) continue
      const hz = 1000 / val
      if (hz < minHz || hz > maxHz) continue

      const x = w - (diff / windowMs) * w
      const perc = (hz - minHz) / rangeHz
      const y = (1 - perc) * h

      const px = Math.floor(x)
      const py = Math.floor(y)
      if (py >= 0 && py < maxPy) {
        if (pixelCache[py] === px) continue
        pixelCache[py] = px
      }

      ctx.fillRect(x - halfDot, y - halfDot, dotSize, dotSize)
    }
    ctx.restore()
  }

  // 悬停点高亮与柔和十字准星
  if (!props.minimal && hoverPoint.value && hoverAnimAlpha > 0.01) {
    const hx = hoverPoint.value.px * dpr
    const hy = hoverPoint.value.py * dpr
    ctx.save()
    ctx.globalAlpha = hoverAnimAlpha

    ctx.strokeStyle = cachedColors.crosshair
    ctx.lineWidth = 1 * dpr
    ctx.setLineDash([3 * dpr, 3 * dpr])
    ctx.beginPath()
    ctx.moveTo(hx, 0); ctx.lineTo(hx, h)
    ctx.moveTo(0, hy); ctx.lineTo(w, hy)
    ctx.stroke()
    ctx.setLineDash([])

    ctx.fillStyle = cachedColors.accent
    ctx.strokeStyle = '#ffffff'
    ctx.lineWidth = 1.5 * dpr
    ctx.beginPath()
    ctx.arc(hx, hy, Math.max(4 * dpr, dotSize + 2 * dpr), 0, Math.PI * 2)
    ctx.fill()
    ctx.stroke()
    ctx.restore()
  }

  // 最新采样点焦点指示器（附带克制的实时呼吸脉冲动画）
  if (!props.minimal && count >= 1 && Math.abs(viewport.offsetXMs) < 1 && !isDragging.value) {
    const lastDiff = now - b.t[lastIdx]
    if (lastDiff <= windowMs && lastDiff >= 0) {
      const val = b.v[lastIdx]
      if (val > 0) {
        const hz = 1000 / val
        if (hz >= minHz && hz <= maxHz) {
          const lastX = w - (lastDiff / windowMs) * w
          const perc = (hz - minHz) / rangeHz
          const lastY = (1 - perc) * h

          ctx.save()
          if (props.isRecording && !prefersReducedMotion()) {
            const pulsePhase = (frameNowMs % 1600) / 1600
            const pulseRadius = (4 + pulsePhase * 9) * dpr
            const pulseAlpha = (1 - pulsePhase) * (1 - pulsePhase) * 0.55
            ctx.strokeStyle = cachedColors.accent
            ctx.lineWidth = 1.5 * dpr
            ctx.globalAlpha = pulseAlpha
            ctx.beginPath()
            ctx.arc(lastX, lastY, pulseRadius, 0, Math.PI * 2)
            ctx.stroke()
          }

          ctx.globalAlpha = 1
          ctx.fillStyle = cachedColors.accent
          ctx.beginPath()
          ctx.arc(lastX, lastY, 4 * dpr, 0, Math.PI * 2)
          ctx.fill()

          ctx.fillStyle = cachedColors.textPrimary
          ctx.beginPath()
          ctx.arc(lastX, lastY, 1.8 * dpr, 0, Math.PI * 2)
          ctx.fill()
          ctx.restore()
        }
      }
    }
  }

  // ─── 3. 自适应边缘刻度标尺与磨砂圆角数值胶囊（叠置于数据层之上） ───
  if (!props.minimal && scaleLayout) {
    ctx.save()
    ctx.scale(dpr, dpr)

    // 边缘细微次刻度短线
    ctx.globalAlpha = 0.45
    ctx.strokeStyle = cachedColors.tickMark
    ctx.lineWidth = 1
    for (const line of scaleLayout.xGridLines) {
      if (line.isMajor || line.pos < 4 || line.pos > cssWidth - 4) continue
      const p = Math.round(line.pos) + 0.5
      ctx.beginPath(); ctx.moveTo(p, cssHeight - 1); ctx.lineTo(p, cssHeight - 3.5); ctx.stroke()
    }
    for (const line of scaleLayout.yGridLines) {
      if (line.isMajor || line.pos < 4 || line.pos > cssHeight - 4) continue
      const p = Math.round(line.pos) + 0.5
      ctx.beginPath(); ctx.moveTo(1, p); ctx.lineTo(3.5, p); ctx.stroke()
    }

    const fontSize = cssWidth < 360 || cssHeight < 220 ? 9 : 10
    ctx.font = `600 ${fontSize}px "JetBrains Mono", "Cascadia Code", Consolas, monospace`
    ctx.textAlign = 'center'
    ctx.textBaseline = 'middle'

    // X 轴底边时间刻度胶囊（左到右防重叠）
    let lastRightEdge = -Infinity
    for (const tick of scaleLayout.xTicks) {
      ctx.globalAlpha = tick.alpha
      const snapPos = Math.round(tick.pos) + 0.5
      ctx.strokeStyle = tick.isReference ? cachedColors.accent : cachedColors.tickMark
      ctx.lineWidth = tick.isReference ? 1.5 : 1
      ctx.beginPath(); ctx.moveTo(snapPos, cssHeight - 1); ctx.lineTo(snapPos, cssHeight - 6); ctx.stroke()

      const tw = ctx.measureText(tick.label).width
      const pw = Math.ceil(tw + 8)
      const ph = fontSize + 5
      const rx = Math.round(Math.max(4, Math.min(cssWidth - pw - 4, tick.pos - pw / 2)))
      const ry = cssHeight - 7 - ph

      if (rx < lastRightEdge + 4) continue
      lastRightEdge = rx + pw

      drawTickPill(ctx, {
        isHighlight: tick.isReference,
        label: tick.label,
        rx,
        ry,
        pw,
        ph
      })
    }

    // Y 轴左边频率刻度胶囊（上到下防重叠）
    let lastBottomEdge = -Infinity
    for (const tick of scaleLayout.yTicks) {
      ctx.globalAlpha = tick.alpha
      const snapPos = Math.round(tick.pos) + 0.5
      ctx.strokeStyle = tick.isReference ? cachedColors.accent : cachedColors.tickMark
      ctx.lineWidth = tick.isReference ? 1.5 : 1
      ctx.beginPath(); ctx.moveTo(1, snapPos); ctx.lineTo(6, snapPos); ctx.stroke()

      const tw = ctx.measureText(tick.label).width
      const pw = Math.ceil(tw + 8)
      const ph = fontSize + 5
      const rx = 8
      const ry = Math.round(Math.max(4, Math.min(cssHeight - ph - 4, tick.pos - ph / 2)))

      if (ry < lastBottomEdge + 4) continue
      lastBottomEdge = ry + ph

      drawTickPill(ctx, {
        isHighlight: tick.isReference,
        label: tick.label,
        rx,
        ry,
        pw,
        ph
      })
    }

    // 平均值（AVG）横轴线与右边缘磨砂数值胶囊（置于散点之上以确保穿透高密区域仍清晰可读）
    if (currentAvgHz !== null && currentAvgHz >= minHz && currentAvgHz <= maxHz) {
      const avgY = (1 - (currentAvgHz - minHz) / rangeHz) * cssHeight
      if (avgY >= -2 && avgY <= cssHeight + 2) {
        const snapY = Math.round(avgY) + 0.5

        // 先绘制半透明底色衬边，使虚线穿过密集蓝点带时保持锐利反差
        ctx.globalAlpha = 1
        ctx.strokeStyle = cachedColors.avgLineGlow
        ctx.lineWidth = 3
        ctx.setLineDash([])
        ctx.beginPath(); ctx.moveTo(0, snapY); ctx.lineTo(cssWidth, snapY); ctx.stroke()

        // 橙色平均值主虚线
        ctx.strokeStyle = cachedColors.avgLine
        ctx.lineWidth = 1.25
        ctx.setLineDash([6, 4])
        ctx.beginPath(); ctx.moveTo(0, snapY); ctx.lineTo(cssWidth, snapY); ctx.stroke()
        ctx.setLineDash([])

        // 右边缘短指针刻度
        ctx.beginPath(); ctx.moveTo(cssWidth - 6, snapY); ctx.lineTo(cssWidth - 1, snapY); ctx.stroke()

        // 右侧磨砂数值胶囊（安全避让顶部 HUD 与底部时间胶囊）
        const avgLabel = formatLatencyAvgHz(currentAvgHz)
        const tw = ctx.measureText(avgLabel).width
        const pw = Math.ceil(tw + 10)
        const ph = fontSize + 5
        const rx = Math.round(cssWidth - pw - 8)
        const minTop = scaleLayout.zones.yPadTop
        const maxTop = Math.max(minTop, cssHeight - scaleLayout.zones.yPadBottom - ph)
        const ry = Math.round(Math.max(minTop, Math.min(maxTop, avgY - ph / 2)))

        drawRoundedRect(ctx, rx, ry, pw, ph, 3.5)
        ctx.fillStyle = cachedColors.tickBg
        ctx.fill()
        ctx.lineWidth = 0.85
        ctx.strokeStyle = cachedColors.avgBorder
        ctx.stroke()

        ctx.fillStyle = cachedColors.avgLine
        ctx.fillText(avgLabel, rx + pw / 2, ry + ph / 2 + 0.5)
      }
    }

    ctx.restore()
  }
}

function handleResize() {
  const canvas = canvasRef.value
  if (!canvas) return
  const rect = canvas.getBoundingClientRect()
  const nextWidth = Math.floor(canvas.clientWidth || rect.width)
  const nextHeight = Math.floor(canvas.clientHeight || rect.height)
  if (nextWidth <= 0 || nextHeight <= 0) return

  currentDpr = window.devicePixelRatio || 1
  cssWidth = nextWidth
  cssHeight = nextHeight
  canvas.width = Math.round(cssWidth * currentDpr)
  canvas.height = Math.round(cssHeight * currentDpr)
}

let animFrame = null
let resizeObserver = null
let themeObserver = null

function loop(now) {
  if (props.isActive) {
    draw(now)
    animFrame = requestAnimationFrame(loop)
  } else {
    animFrame = null
  }
}

watch(() => props.isActive, (active) => {
  if (active) {
    handleResize()
    lastFrameTime = 0
    if (!animFrame) {
      animFrame = requestAnimationFrame(loop)
    }
  } else {
    lastFrameTime = 0
    if (animFrame) {
      cancelAnimationFrame(animFrame)
      animFrame = null
    }
  }
})

onMounted(() => {
  updateCachedColors()
  handleResize()

  if (containerRef.value) {
    resizeObserver = new ResizeObserver(() => handleResize())
    resizeObserver.observe(containerRef.value)
  }

  themeObserver = new MutationObserver(updateCachedColors)
  themeObserver.observe(document.documentElement, {
    attributes: true,
    attributeFilter: ['class', 'data-theme']
  })

  window.addEventListener('resize', handleResize)
  if (props.isActive) {
    animFrame = requestAnimationFrame(loop)
  }
})

onUnmounted(() => {
  if (animFrame) {
    cancelAnimationFrame(animFrame)
    animFrame = null
  }
  if (resizeObserver) resizeObserver.disconnect()
  if (themeObserver) themeObserver.disconnect()
  window.removeEventListener('resize', handleResize)
})

defineExpose({ draw, resetView })
</script>

<style scoped>
.latency-hud-enter-active,
.latency-hud-leave-active,
.latency-tooltip-enter-active,
.latency-tooltip-leave-active {
  transition: opacity 0.16s ease, transform 0.16s ease;
}

.latency-hud-enter-from,
.latency-hud-leave-to {
  opacity: 0;
  transform: translateY(-4px) scale(0.96);
}

.latency-tooltip-enter-from,
.latency-tooltip-leave-to {
  opacity: 0;
  transform: translate(-50%, -95%) scale(0.96);
}
</style>
