<template>
  <!-- 直播用摇杆输出实时波形覆盖层：双轴独立配色，支持 URL 参数与 OBS Custom CSS 深度定制 -->
  <OverlayScaleStage :base-width="stageSize.width" :base-height="stageSize.height">
    <div
      ref="rootRef"
      class="cm-overlay cm-overlay--stick-wave stick-wave-root"
      :class="{ 'is-transparent': options.transparentBg }"
      :style="urlOverrideStyle"
      :data-stick="options.stick"
      :data-axes="options.axes"
    >
      <!-- 波形画布（左侧自然渐隐，紧贴容器边缘） -->
      <div class="cm-stick-wave-canvas-wrap stick-wave-canvas-wrap">
        <canvas ref="canvasRef" class="cm-stick-wave-canvas stick-wave-canvas" />
      </div>

      <!-- 顶部悬浮极简 HUD（可通过 ?hud=0 隐藏） -->
      <div v-if="options.showHud" class="cm-stick-wave-hud stick-wave-hud">
        <span class="cm-stick-wave-badge stick-wave-badge">
          {{ options.stick === 'right' ? 'RS' : 'LS' }}
        </span>

        <div class="cm-stick-wave-readouts stick-wave-readouts">
          <span v-if="showX" class="cm-stick-wave-readout stick-wave-readout is-x">
            <span class="stick-wave-dot" />
            <span class="stick-wave-axis-key">X</span>
            <span class="stick-wave-axis-val cs-mono">{{ formattedX }}</span>
          </span>
          <span v-if="showY" class="cm-stick-wave-readout stick-wave-readout is-y">
            <span class="stick-wave-dot" />
            <span class="stick-wave-axis-key">Y</span>
            <span class="stick-wave-axis-val cs-mono">{{ formattedY }}</span>
          </span>
        </div>
      </div>
    </div>
  </OverlayScaleStage>
</template>

<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import OverlayScaleStage from '../components/OverlayScaleStage.vue'
import type { StickPoint } from '../types/ipc'
import { resolveOverlayStageSize } from '../utils/overlayStage'
import {
  formatStickWaveAxisValue,
  mapStickValueToY,
  resolveStickWaveOverlayOptions,
} from '../utils/stickWaveOverlay'

const props = withDefaults(defineProps<{
  leftStickBatch?: StickPoint[]
  rightStickBatch?: StickPoint[]
  leftStickX?: number
  leftStickY?: number
  rightStickX?: number
  rightStickY?: number
  resetSignal?: number
}>(), {
  leftStickBatch: () => [],
  rightStickBatch: () => [],
  leftStickX: 0,
  leftStickY: 0,
  rightStickX: 0,
  rightStickY: 0,
  resetSignal: 0,
})

const options = resolveStickWaveOverlayOptions(window.location.href)
const stageSize = resolveOverlayStageSize('stick-wave')
const showX = options.axes === 'xy' || options.axes === 'x'
const showY = options.axes === 'xy' || options.axes === 'y'

const rootRef = ref<HTMLElement | null>(null)
const canvasRef = ref<HTMLCanvasElement | null>(null)

// URL 参数通过内部 --cm-url-* 变量注入，确保 OBS Custom CSS 的 --cm-stick-wave-* 始终优先（无需 !important）
const urlOverrideStyle = computed<Record<string, string>>(() => {
  const style: Record<string, string> = {}
  if (options.xColor) style['--cm-url-stick-wave-x-color'] = options.xColor
  if (options.yColor) style['--cm-url-stick-wave-y-color'] = options.yColor
  if (options.lineWidth !== null) style['--cm-url-stick-wave-line-width'] = String(options.lineWidth)
  if (options.range !== 1) style['--cm-url-stick-wave-range'] = String(options.range)
  return style
})

const currentX = computed(() => (options.stick === 'right' ? props.rightStickX : props.leftStickX))
const currentY = computed(() => (options.stick === 'right' ? props.rightStickY : props.leftStickY))
const formattedX = computed(() => formatStickWaveAxisValue(currentX.value))
const formattedY = computed(() => formatStickWaveAxisValue(currentY.value))

// ─── 非响应式环形缓冲区（零 GC，自适应降采样兼容 8K+ 高回报率手柄） ──────────
const BUF_CAPACITY = 2048
const bufX = new Float32Array(BUF_CAPACITY)
const bufY = new Float32Array(BUF_CAPACITY)
const bufT = new Float64Array(BUF_CAPACITY)
// 预分配绘制顶点数组，避免 60fps 循环内产生任何临时数组 GC
const drawPointsX = new Float32Array(BUF_CAPACITY + 2)
const drawPointsY = new Float32Array(BUF_CAPACITY + 2)
let head = 0
let count = 0
let lastBatchPerfMs = 0
let lastStoredPerfMs = -Infinity

// 640px 基准画布上每像素保留 ~1 个顶点（约 640 点/窗口），兼顾 8K 手柄细节与极低 OBS 渲染开销
const minSampleIntervalMs = Math.max(2, (options.timeWindowSec * 1000) / 640)

function clearBuffer() {
  head = 0
  count = 0
  lastBatchPerfMs = 0
  lastStoredPerfMs = -Infinity
}

function pushPoint(x: number, y: number, tMs: number) {
  bufX[head] = x
  bufY[head] = y
  bufT[head] = tMs
  head = (head + 1) % BUF_CAPACITY
  if (count < BUF_CAPACITY) count++
  lastStoredPerfMs = tMs
}

function pushBatch(batch: StickPoint[]) {
  if (!batch || batch.length === 0) return
  const now = performance.now()
  const len = batch.length
  const spanMs = lastBatchPerfMs > 0 ? Math.min(32, Math.max(1, now - lastBatchPerfMs)) : 8
  const startMs = now - spanMs

  for (let i = 0; i < len; i++) {
    const p = batch[i]
    const ratio = len === 1 ? 1 : (i + 1) / len
    const tMs = startMs + spanMs * ratio
    const isLast = i === len - 1
    // 批次末点若距离上次入队不足间隔，则覆盖最新槽位以保持零延迟实时响应
    if (tMs - lastStoredPerfMs >= minSampleIntervalMs) {
      pushPoint(p.x, p.y, tMs)
    } else if (isLast && count > 0) {
      const latestIdx = (head - 1 + BUF_CAPACITY) % BUF_CAPACITY
      bufX[latestIdx] = p.x
      bufY[latestIdx] = p.y
      bufT[latestIdx] = tMs
      lastStoredPerfMs = tMs
    }
  }
  lastBatchPerfMs = now
}

watch(
  () => (options.stick === 'right' ? props.rightStickBatch : props.leftStickBatch),
  (batch) => {
    if (batch && batch.length > 0) {
      pushBatch(batch)
    }
  },
  { deep: false },
)

watch(() => props.resetSignal, () => {
  clearBuffer()
})

// ─── CSS 变量样式缓存（支持 OBS Custom CSS 动态覆写） ─────────────────────────
interface WaveRenderStyle {
  xColor: string
  yColor: string
  gridColor: string
  zeroColor: string
  labelColor: string
  lineWidth: number
  fillOpacity: number
  glowBlur: number
  dotRadius: number
  axisLabelSize: number
  range: number
  insetX: number
  insetY: number
}

const renderStyle: WaveRenderStyle = {
  xColor: '#38bdf8',
  yColor: '#f472b6',
  gridColor: 'rgba(255, 255, 255, 0.08)',
  zeroColor: 'rgba(255, 255, 255, 0.22)',
  labelColor: 'rgba(255, 255, 255, 0.36)',
  lineWidth: 2.2,
  fillOpacity: 0.16,
  glowBlur: 8,
  dotRadius: 3.5,
  axisLabelSize: 11,
  range: options.range,
  insetX: 0,
  insetY: 10,
}

function parseCssNumber(raw: string, fallback: number, min: number, max: number): number {
  const parsed = parseFloat(raw)
  if (!Number.isFinite(parsed)) return fallback
  return Math.min(max, Math.max(min, parsed))
}

function syncCssStyle() {
  const el = rootRef.value
  if (!el) return
  const cs = getComputedStyle(el)

  const xColor = cs.getPropertyValue('--cm-stick-wave-x-color').trim()
    || cs.getPropertyValue('--cm-url-stick-wave-x-color').trim()
  const yColor = cs.getPropertyValue('--cm-stick-wave-y-color').trim()
    || cs.getPropertyValue('--cm-url-stick-wave-y-color').trim()
  const gridColor = cs.getPropertyValue('--cm-stick-wave-grid-color').trim()
  const zeroColor = cs.getPropertyValue('--cm-stick-wave-zero-color').trim()
  const labelColor = cs.getPropertyValue('--cm-stick-wave-axis-label-color').trim()

  if (xColor) renderStyle.xColor = xColor
  if (yColor) renderStyle.yColor = yColor
  if (gridColor) renderStyle.gridColor = gridColor
  if (zeroColor) renderStyle.zeroColor = zeroColor
  if (labelColor) renderStyle.labelColor = labelColor

  renderStyle.lineWidth = parseCssNumber(
    cs.getPropertyValue('--cm-stick-wave-line-width').trim()
      || cs.getPropertyValue('--cm-url-stick-wave-line-width').trim(),
    options.lineWidth ?? 2.2,
    0.5,
    10,
  )
  renderStyle.fillOpacity = parseCssNumber(
    cs.getPropertyValue('--cm-stick-wave-fill-opacity'),
    0.16,
    0,
    0.8,
  )
  renderStyle.glowBlur = parseCssNumber(
    cs.getPropertyValue('--cm-stick-wave-glow-blur'),
    8,
    0,
    24,
  )
  renderStyle.dotRadius = parseCssNumber(
    cs.getPropertyValue('--cm-stick-wave-dot-radius'),
    3.5,
    0,
    12,
  )
  renderStyle.axisLabelSize = parseCssNumber(
    cs.getPropertyValue('--cm-stick-wave-axis-label-size'),
    11,
    8,
    24,
  )
  renderStyle.range = parseCssNumber(
    cs.getPropertyValue('--cm-stick-wave-range').trim()
      || cs.getPropertyValue('--cm-url-stick-wave-range').trim(),
    options.range,
    0.05,
    2,
  )

  const commonInset = cs.getPropertyValue('--cm-stick-wave-inset').trim()
  const insetXRaw = cs.getPropertyValue('--cm-stick-wave-inset-x').trim() || commonInset
  const insetYRaw = cs.getPropertyValue('--cm-stick-wave-inset-y').trim() || commonInset
  renderStyle.insetX = parseCssNumber(insetXRaw, 0, 0, 120)
  renderStyle.insetY = parseCssNumber(insetYRaw, 10, 0, 90)
}

// ─── Canvas 实时示波器渲染（无 shadowBlur、无每帧回流，专为 OBS CEF 优化） ────
let rafId = 0
let lastStyleSyncMs = 0
let themeObserver: MutationObserver | null = null
let resizeObserver: ResizeObserver | null = null
let cachedCtx: CanvasRenderingContext2D | null = null
let cachedW = 0
let cachedH = 0
let cachedDpr = 1.5

function syncCanvasSize() {
  const canvas = canvasRef.value
  if (!canvas) return
  const layoutW = canvas.clientWidth
  const layoutH = canvas.clientHeight
  if (layoutW <= 0 || layoutH <= 0) return

  const rect = canvas.getBoundingClientRect()
  const visualScale = rect.width > 0 ? rect.width / layoutW : 1
  // OBS 直播场景下 2x DPR 已足够清晰，避免 4x DPR 带来的 4 倍像素填充开销
  const dpr = Math.min(2, Math.max(1, (window.devicePixelRatio || 1) * visualScale))
  const targetW = Math.max(1, Math.round(layoutW * dpr))
  const targetH = Math.max(1, Math.round(layoutH * dpr))

  cachedDpr = dpr
  if (canvas.width !== targetW || canvas.height !== targetH) {
    canvas.width = targetW
    canvas.height = targetH
    cachedW = targetW
    cachedH = targetH
    cachedCtx = canvas.getContext('2d', { alpha: true })
  } else if (!cachedCtx) {
    cachedW = targetW
    cachedH = targetH
    cachedCtx = canvas.getContext('2d', { alpha: true })
  }
}

function handleResize() {
  requestAnimationFrame(syncCanvasSize)
}

function drawAxisCurve(
  ctx: CanvasRenderingContext2D,
  buffer: Float32Array,
  color: string,
  latestValue: number,
  nowMs: number,
  windowMs: number,
  leftX: number,
  rightX: number,
  topY: number,
  plotH: number,
  dpr: number,
) {
  const plotW = rightX - leftX
  const centerY = topY + plotH * 0.5
  const range = renderStyle.range
  const minTime = nowMs - windowMs

  // 使用预分配 TypedArray 收集可见点，零 GC
  let len = 0

  if (count > 0) {
    const startIdx = (head - count + BUF_CAPACITY) % BUF_CAPACITY
    let lastBeforeWindowVal: number | null = null

    for (let i = 0; i < count; i++) {
      const idx = (startIdx + i) % BUF_CAPACITY
      const t = bufT[idx]
      const val = buffer[idx]
      if (t < minTime) {
        lastBeforeWindowVal = val
        continue
      }
      if (len === 0 && lastBeforeWindowVal !== null) {
        drawPointsX[len] = leftX
        drawPointsY[len] = mapStickValueToY(lastBeforeWindowVal, range, topY, plotH)
        len++
      }
      drawPointsX[len] = leftX + ((t - minTime) / windowMs) * plotW
      drawPointsY[len] = mapStickValueToY(val, range, topY, plotH)
      len++
    }

    if (len === 0) {
      const holdVal = lastBeforeWindowVal ?? latestValue
      const holdY = mapStickValueToY(holdVal, range, topY, plotH)
      drawPointsX[0] = leftX
      drawPointsY[0] = holdY
      drawPointsX[1] = rightX
      drawPointsY[1] = holdY
      len = 2
    } else if (drawPointsX[len - 1] < rightX - 0.5) {
      drawPointsX[len] = rightX
      drawPointsY[len] = mapStickValueToY(latestValue, range, topY, plotH)
      len++
    }
  } else {
    const holdY = mapStickValueToY(latestValue, range, topY, plotH)
    drawPointsX[0] = leftX
    drawPointsY[0] = holdY
    drawPointsX[1] = rightX
    drawPointsY[1] = holdY
    len = 2
  }

  if (len < 2) return

  // 1. 可选微弱面积填充
  if (options.showFill && renderStyle.fillOpacity > 0) {
    ctx.beginPath()
    ctx.moveTo(drawPointsX[0], centerY)
    for (let i = 0; i < len; i++) {
      ctx.lineTo(drawPointsX[i], drawPointsY[i])
    }
    ctx.lineTo(drawPointsX[len - 1], centerY)
    ctx.closePath()
    ctx.globalAlpha = renderStyle.fillOpacity
    ctx.fillStyle = color
    ctx.fill()
    ctx.globalAlpha = 1
  }

  // 构建主曲线路径（复用于辉光底线与实心主线，彻底避免 shadowBlur 高斯模糊）
  ctx.beginPath()
  ctx.moveTo(drawPointsX[0], drawPointsY[0])
  for (let i = 1; i < len; i++) {
    ctx.lineTo(drawPointsX[i], drawPointsY[i])
  }
  ctx.strokeStyle = color
  ctx.lineJoin = 'round'
  ctx.lineCap = 'round'

  // 2. 零开销双层描边模拟霓虹辉光
  if (options.showGlow && renderStyle.glowBlur > 0) {
    ctx.globalAlpha = 0.22
    ctx.lineWidth = (renderStyle.lineWidth + Math.min(6, renderStyle.glowBlur * 0.55)) * dpr
    ctx.stroke()
    ctx.globalAlpha = 1
  }

  // 3. 实心主波形线
  ctx.lineWidth = renderStyle.lineWidth * dpr
  ctx.stroke()

  // 4. 右端当前值指示点（同心半透明光晕，无 shadowBlur）
  if (renderStyle.dotRadius > 0) {
    const endX = drawPointsX[len - 1]
    const endY = drawPointsY[len - 1]
    const r = renderStyle.dotRadius * dpr

    if (options.showGlow) {
      ctx.globalAlpha = 0.28
      ctx.beginPath()
      ctx.arc(endX, endY, r * 2.1, 0, Math.PI * 2)
      ctx.fillStyle = color
      ctx.fill()
      ctx.globalAlpha = 1
    }

    ctx.beginPath()
    ctx.arc(endX, endY, r, 0, Math.PI * 2)
    ctx.fillStyle = color
    ctx.fill()

    ctx.beginPath()
    ctx.arc(endX, endY, r * 0.45, 0, Math.PI * 2)
    ctx.fillStyle = '#ffffff'
    ctx.fill()
  }
}

function drawFrame() {
  const nowMs = performance.now()
  // 每 1000ms 同步一次 CSS 变量，允许 OBS Custom CSS 热更新
  if (nowMs - lastStyleSyncMs > 1000) {
    syncCssStyle()
    lastStyleSyncMs = nowMs
  }

  if (!cachedCtx || cachedW <= 0 || cachedH <= 0) {
    syncCanvasSize()
    if (!cachedCtx || cachedW <= 0 || cachedH <= 0) {
      rafId = requestAnimationFrame(drawFrame)
      return
    }
  }

  const ctx = cachedCtx
  const targetW = cachedW
  const targetH = cachedH
  const dpr = cachedDpr

  ctx.clearRect(0, 0, targetW, targetH)

  const insetX = renderStyle.insetX * dpr
  const insetY = renderStyle.insetY * dpr
  const dotPadRight = (renderStyle.dotRadius > 0 ? renderStyle.dotRadius * 2.2 + 2 : 2) * dpr
  const leftX = insetX
  const rightX = Math.max(leftX + 10, targetW - insetX - dotPadRight)
  const topY = insetY
  const plotH = Math.max(10, targetH - insetY * 2)
  const centerY = topY + plotH * 0.5

  // ─── 1. 参考网格与中心零轴线 ────────────────────────────────────────────────
  if (options.showGrid) {
    ctx.strokeStyle = renderStyle.gridColor
    ctx.lineWidth = Math.max(1, dpr * 0.8)
    ctx.setLineDash([4 * dpr, 6 * dpr])
    const q1 = topY + plotH * 0.25
    const q3 = topY + plotH * 0.75
    ctx.beginPath()
    ctx.moveTo(leftX, q1)
    ctx.lineTo(rightX, q1)
    ctx.moveTo(leftX, q3)
    ctx.lineTo(rightX, q3)
    ctx.stroke()

    ctx.setLineDash([])
    ctx.strokeStyle = renderStyle.zeroColor
    ctx.lineWidth = Math.max(1, dpr)
    ctx.beginPath()
    ctx.moveTo(leftX, centerY)
    ctx.lineTo(rightX, centerY)
    ctx.stroke()

    ctx.fillStyle = renderStyle.labelColor
    ctx.font = `600 ${Math.round(renderStyle.axisLabelSize * dpr)}px ui-monospace, SFMono-Regular, Menlo, monospace`
    ctx.textBaseline = 'top'
    const rangeLabel = renderStyle.range === 1 ? '1.0' : renderStyle.range.toFixed(2)
    const topLabelX = options.showHud ? leftX + 74 * dpr : leftX + 6 * dpr
    ctx.fillText(`+${rangeLabel}`, topLabelX, topY + 2 * dpr)
    ctx.textBaseline = 'bottom'
    ctx.fillText(`-${rangeLabel}`, leftX + 6 * dpr, topY + plotH - 2 * dpr)
  }

  // ─── 2. 绘制 X / Y 实时输出曲线 ─────────────────────────────────────────────
  const windowMs = options.timeWindowSec * 1000
  if (showY) {
    drawAxisCurve(
      ctx,
      bufY,
      renderStyle.yColor,
      currentY.value,
      nowMs,
      windowMs,
      leftX,
      rightX,
      topY,
      plotH,
      dpr,
    )
  }
  if (showX) {
    drawAxisCurve(
      ctx,
      bufX,
      renderStyle.xColor,
      currentX.value,
      nowMs,
      windowMs,
      leftX,
      rightX,
      topY,
      plotH,
      dpr,
    )
  }

  rafId = requestAnimationFrame(drawFrame)
}

onMounted(() => {
  syncCssStyle()
  syncCanvasSize()
  window.addEventListener('resize', handleResize)

  if (canvasRef.value && typeof ResizeObserver !== 'undefined') {
    resizeObserver = new ResizeObserver(handleResize)
    resizeObserver.observe(canvasRef.value)
  }

  rafId = requestAnimationFrame(drawFrame)

  themeObserver = new MutationObserver(() => {
    syncCssStyle()
  })
  themeObserver.observe(document.documentElement, {
    attributes: true,
    attributeFilter: ['data-theme', 'class'],
  })
})

onBeforeUnmount(() => {
  if (rafId) cancelAnimationFrame(rafId)
  window.removeEventListener('resize', handleResize)
  if (resizeObserver) {
    resizeObserver.disconnect()
    resizeObserver = null
  }
  if (themeObserver) {
    themeObserver.disconnect()
    themeObserver = null
  }
})
</script>

<style>
.cm-overlay--stick-wave.stick-wave-root {
  position: relative;
  width: 100%;
  height: 100%;
  padding: var(--cm-stick-wave-padding, 0px);
  border-radius: var(--cm-stick-wave-radius, 16px);
  border: 1px solid var(--cm-stick-wave-border, color-mix(in srgb, var(--cs-border) 75%, transparent));
  background: var(--cm-stick-wave-bg, rgba(var(--cs-card-rgb), 0.84));
  overflow: hidden;
  user-select: none;
  font-size: var(--cm-stick-wave-font-size, 12px);
  --cm-stick-wave-grid-color: rgba(255, 255, 255, 0.08);
  --cm-stick-wave-zero-color: rgba(255, 255, 255, 0.22);
  --cm-stick-wave-axis-label-color: rgba(255, 255, 255, 0.36);
}

[data-theme="light"] .cm-overlay--stick-wave.stick-wave-root {
  --cm-stick-wave-hud-bg: rgba(var(--cs-card-rgb), 0.88);
  --cm-stick-wave-hud-border: rgba(148, 163, 184, 0.38);
  --cm-stick-wave-grid-color: rgba(15, 23, 42, 0.10);
  --cm-stick-wave-zero-color: rgba(15, 23, 42, 0.24);
  --cm-stick-wave-axis-label-color: rgba(15, 23, 42, 0.48);
}

:where(.cm-overlay--stick-wave.stick-wave-root.is-transparent) {
  background: var(--cm-stick-wave-bg, transparent);
  border-color: var(--cm-stick-wave-border, transparent);
}

.cm-overlay--stick-wave .stick-wave-canvas-wrap {
  width: 100%;
  height: 100%;
}

.cm-overlay--stick-wave .stick-wave-canvas {
  width: 100%;
  height: 100%;
  display: block;
}

.cm-overlay--stick-wave .stick-wave-hud {
  position: absolute;
  top: 10px;
  left: 12px;
  right: 12px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  pointer-events: none;
  z-index: 10;
}

.cm-overlay--stick-wave .stick-wave-badge {
  display: inline-flex;
  align-items: center;
  height: var(--cm-stick-wave-badge-height, 32px);
  padding: var(--cm-stick-wave-badge-padding, 0 12px);
  border-radius: 999px;
  background: var(--cm-stick-wave-hud-bg, rgba(var(--cs-card-rgb), 0.78));
  border: 1px solid var(--cm-stick-wave-hud-border, color-mix(in srgb, var(--cs-border) 75%, transparent));
  color: var(--cm-stick-wave-badge-color, var(--cs-text-primary));
  font-size: var(--cm-stick-wave-badge-size, 16px);
  font-weight: 800;
  letter-spacing: 0.08em;
  line-height: 1;
}

.cm-overlay--stick-wave .stick-wave-readouts {
  display: inline-flex;
  align-items: center;
  gap: 12px;
  height: var(--cm-stick-wave-hud-height, 32px);
  padding: 0 12px;
  border-radius: 999px;
  background: var(--cm-stick-wave-hud-bg, rgba(var(--cs-card-rgb), 0.78));
  border: 1px solid var(--cm-stick-wave-hud-border, color-mix(in srgb, var(--cs-border) 75%, transparent));
}

.cm-overlay--stick-wave .stick-wave-readout {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  font-size: var(--cm-stick-wave-readout-size, 15px);
  font-weight: 700;
  line-height: 1;
}

.cm-overlay--stick-wave .stick-wave-readout.is-x {
  color: var(--cm-stick-wave-x-color, var(--cm-url-stick-wave-x-color, #38bdf8));
}

.cm-overlay--stick-wave .stick-wave-readout.is-y {
  color: var(--cm-stick-wave-y-color, var(--cm-url-stick-wave-y-color, #f472b6));
}

.cm-overlay--stick-wave .stick-wave-dot {
  width: var(--cm-stick-wave-dot-size, 8px);
  height: var(--cm-stick-wave-dot-size, 8px);
  border-radius: 50%;
  background: currentColor;
}

.cm-overlay--stick-wave .stick-wave-axis-key {
  opacity: 0.8;
}

.cm-overlay--stick-wave .stick-wave-axis-val {
  min-width: 5.2em;
  text-align: right;
}
</style>
