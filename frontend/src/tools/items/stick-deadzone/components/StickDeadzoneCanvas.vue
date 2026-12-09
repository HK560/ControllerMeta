<template>
  <div
    ref="containerRef"
    class="relative w-full h-full select-none rounded-xl overflow-hidden border border-(--cs-border)"
    :class="
      previewDragEnabled && effectiveViewMode === 'guide'
        ? isSimDragging
          ? 'cursor-grabbing'
          : 'cursor-grab'
        : 'cursor-default'
    "
    style="background: var(--cs-bg-primary-canvas);"
    @pointerdown="handlePointerDown"
    @pointermove="handlePointerMove"
    @pointerup="handlePointerUp"
    @pointercancel="handlePointerUp"
    @mousemove="handleHoverMove"
    @mouseleave="handleHoverLeave"
    @wheel.prevent="handleWheel"
  >
    <canvas ref="canvasRef" class="block w-full h-full" />

    <!-- 左上角极简视野与缩放切换 -->
    <div class="absolute top-2.5 left-2.5 right-2.5 flex items-center justify-between gap-2 pointer-events-none">
      <div class="flex items-center gap-1.5">
        <span
          class="px-2 py-0.5 text-[10px] font-semibold cs-mono rounded bg-(--cs-bg-card)/85 text-(--cs-text-secondary) border border-(--cs-border)"
        >
          {{ viewZoomBadge }}
        </span>
        <span
          v-if="previewDragEnabled && effectiveViewMode === 'guide'"
          class="px-2 py-0.5 text-[10px] font-medium rounded bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) border border-(--cs-accent-orange)/30"
        >
          {{ $t('tools.items.stick_deadzone.preview_drag_hint') }}
        </span>
      </div>

      <!-- 单视图切换：1x 引导 / 死区特写 -->
      <div
        class="pointer-events-auto flex items-center gap-0.5 p-0.5 rounded-lg bg-(--cs-bg-card)/90 border border-(--cs-border)"
        @pointerdown.stop
      >
        <button
          type="button"
          @click="setViewMode('guide')"
          class="px-2 py-0.5 text-[10px] font-semibold rounded transition-colors cursor-pointer"
          :class="
            effectiveViewMode === 'guide'
              ? 'bg-(--cs-accent-blue) text-white'
              : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
          "
        >
          1x
        </button>
        <button
          type="button"
          :disabled="samples.length === 0"
          @click="setViewMode('zoom')"
          class="px-2 py-0.5 text-[10px] font-semibold rounded transition-colors cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
          :class="
            effectiveViewMode === 'zoom'
              ? 'bg-(--cs-accent-blue) text-white'
              : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
          "
        >
          {{ $t('tools.items.stick_deadzone.view_zoom_btn') }}
        </button>
      </div>
    </div>

    <!-- 落点悬停详情浮层（特写或任意包含落点的视野下可用） -->
    <div
      v-if="hoveredSample"
      class="pointer-events-none absolute z-20 min-w-[156px] rounded-lg border border-(--cs-border) bg-(--cs-bg-tooltip)/95 text-(--cs-text-tooltip) px-2.5 py-2 shadow-lg text-[11px]"
      :style="tooltipStyle"
    >
      <div class="flex items-center justify-between gap-2 mb-1 pb-1 border-b border-(--cs-border)/60">
        <span class="flex items-center gap-1.5 font-semibold truncate">
          <span
            class="inline-block w-2 h-2 rounded-full shrink-0"
            :style="{ backgroundColor: hoveredDirectionColor }"
          />
          {{ hoveredDirectionLabel }}
        </span>
        <span class="cs-mono text-[10px] opacity-75 shrink-0">
          #{{ hoveredSample.roundIndex + 1 }}
        </span>
      </div>
      <div class="grid grid-cols-2 gap-x-3 gap-y-0.5 cs-mono tabular-nums text-[10px]">
        <span class="opacity-75">X</span>
        <span class="text-right font-medium">{{ hoveredSample.x.toFixed(5) }}</span>
        <span class="opacity-75">Y</span>
        <span class="text-right font-medium">{{ hoveredSample.y.toFixed(5) }}</span>
        <span class="opacity-75">r</span>
        <span class="text-right font-semibold text-(--cs-accent-blue)">
          {{ hoveredSample.r.toFixed(5) }} ({{ (hoveredSample.r * 100).toFixed(2) }}%)
        </span>
      </div>
    </div>

    <!-- 底部极简读数与图例栏 -->
    <div
      class="pointer-events-none absolute bottom-2 left-2.5 right-2.5 flex items-center justify-between gap-2 text-[10px] cs-mono tabular-nums text-(--cs-text-secondary)"
    >
      <div class="flex items-center gap-2 px-2 py-0.5 rounded bg-(--cs-bg-card)/80 border border-(--cs-border)/70">
        <span>X <strong class="text-(--cs-text-primary)">{{ snapshot.lastPoint.x.toFixed(4) }}</strong></span>
        <span>Y <strong class="text-(--cs-text-primary)">{{ snapshot.lastPoint.y.toFixed(4) }}</strong></span>
        <span>r <strong class="text-(--cs-accent-blue)">{{ snapshot.lastRadius.toFixed(4) }}</strong></span>
      </div>

      <!-- 有采样数据时显示极简图例 -->
      <div
        v-if="samples.length > 0"
        class="flex items-center gap-2.5 px-2 py-0.5 rounded bg-(--cs-bg-card)/80 border border-(--cs-border)/70"
      >
        <span class="inline-flex items-center gap-1">
          <span class="w-2 h-0.5 rounded-full bg-(--cs-accent-blue)" />
          r_max
        </span>
        <span class="inline-flex items-center gap-1">
          <span class="w-2 h-0.5 border-t border-dashed border-(--cs-accent-green)" />
          r_rec
        </span>
        <span class="inline-flex items-center gap-1">
          <span class="w-1.5 h-1.5 rounded-xs bg-(--cs-accent-purple)/50 border border-(--cs-accent-purple)" />
          {{ $t('tools.items.stick_deadzone.legend_hull') }}
        </span>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import type {
  DeadzoneSample,
  DeadzoneSessionSnapshot,
  DeadzoneSummary,
  DirectionSpec,
  Point2D,
} from '../types.ts'
import { clamp, computeAutoViewRadius } from '../math.ts'

const props = defineProps<{
  directions: readonly DirectionSpec[]
  snapshot: DeadzoneSessionSnapshot
  samples: readonly DeadzoneSample[]
  summary: DeadzoneSummary
  outerThreshold: number
  showTrail: boolean
  showAxialBox: boolean
  highlightedDirectionIndex: number | null
  previewDragEnabled: boolean
}>()

const emit = defineEmits<{
  simPoint: [point: Point2D]
}>()

const { t } = useI18n()

type CanvasViewMode = 'guide' | 'zoom'

const containerRef = ref<HTMLElement | null>(null)
const canvasRef = ref<HTMLCanvasElement | null>(null)
const isSimDragging = ref(false)

const manualMode = ref<CanvasViewMode | null>(null)
const customViewRadius = ref<number | null>(null)
const hoveredSample = ref<DeadzoneSample | null>(null)
const hoverPointer = ref<Point2D>({ x: 0, y: 0 })

// 预分配环形缓冲，轨迹热路径零分配
const MAX_TRAIL_POINTS = 1000
const trailX = new Float32Array(MAX_TRAIL_POINTS)
const trailY = new Float32Array(MAX_TRAIL_POINTS)
let trailHead = 0
let trailCount = 0

let canvasCssWidth = 420
let canvasCssHeight = 420
let rafId = 0
let pulseStartMs = 0
let simSpringRaf = 0
let simCurrent: Point2D = { x: 0, y: 0 }
let resizeObserver: ResizeObserver | null = null
let themeObserver: MutationObserver | null = null

const effectiveViewMode = computed<CanvasViewMode>(() => {
  if (manualMode.value === 'zoom' && props.samples.length === 0) return 'guide'
  if (manualMode.value) return manualMode.value
  return props.snapshot.phase === 'completed' && props.samples.length > 0 ? 'zoom' : 'guide'
})

const targetViewRadius = computed(() => {
  if (effectiveViewMode.value === 'guide') return 1.0
  if (customViewRadius.value !== null) return clamp(customViewRadius.value, 0.02, 1.0)
  return computeAutoViewRadius(props.summary)
})

// 平滑过渡当前渲染半径（从 1.0x 自动缩放到中心死区特写）
let animatedViewRadius = 1.0

const viewZoomBadge = computed(() => {
  if (effectiveViewMode.value === 'guide') return '1.0x'
  const factor = 1 / targetViewRadius.value
  return `${factor.toFixed(1)}x`
})

const hoveredDirectionColor = computed(() => {
  if (!hoveredSample.value) return 'var(--cs-accent-blue)'
  return props.directions[hoveredSample.value.directionIndex]?.color ?? 'var(--cs-accent-blue)'
})

const hoveredDirectionLabel = computed(() => {
  if (!hoveredSample.value) return ''
  const dir = props.directions[hoveredSample.value.directionIndex]
  if (!dir) return `${hoveredSample.value.targetAngleDeg}°`
  return `${t(`tools.items.stick_deadzone.${dir.labelKey}`)} (${dir.clockLabel})`
})

const tooltipStyle = computed(() => {
  const px = hoverPointer.value.x
  const py = hoverPointer.value.y
  const placeLeft = px > canvasCssWidth * 0.58
  const placeAbove = py > canvasCssHeight * 0.65
  const left = placeLeft ? Math.max(8, px - 170) : Math.min(canvasCssWidth - 168, px + 14)
  const top = placeAbove ? Math.max(36, py - 96) : Math.min(canvasCssHeight - 106, py + 12)
  return { left: `${left}px`, top: `${top}px` }
})

interface Palette {
  grid: string
  gridStrong: string
  blue: string
  green: string
  orange: string
  purple: string
  red: string
  text: string
  muted: string
}

const palette: Palette = {
  grid: 'rgba(226, 232, 240, 0.08)',
  gridStrong: 'rgba(226, 232, 240, 0.20)',
  blue: '#4f8cff',
  green: '#34d399',
  orange: '#fb923c',
  purple: '#a78bfa',
  red: '#f43f5e',
  text: '#e4e6ef',
  muted: '#8b8fa3',
}

function readThemePalette() {
  const styles = getComputedStyle(document.documentElement)
  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  const pick = (name: string, fb: string) => styles.getPropertyValue(name).trim() || fb
  palette.grid = isLight ? 'rgba(30, 41, 59, 0.10)' : 'rgba(226, 232, 240, 0.08)'
  palette.gridStrong = isLight ? 'rgba(30, 41, 59, 0.24)' : 'rgba(226, 232, 240, 0.20)'
  palette.blue = pick('--cs-accent-blue', '#4f8cff')
  palette.green = pick('--cs-accent-green', '#34d399')
  palette.orange = pick('--cs-accent-orange', '#fb923c')
  palette.purple = pick('--cs-accent-purple', '#a78bfa')
  palette.red = pick('--cs-accent-red', '#f43f5e')
  palette.text = pick('--cs-text-primary', isLight ? '#1e293b' : '#e4e6ef')
  palette.muted = pick('--cs-text-secondary', isLight ? '#64748b' : '#8b8fa3')
}

function setViewMode(mode: CanvasViewMode) {
  manualMode.value = mode
  if (mode === 'guide') {
    customViewRadius.value = null
  } else {
    customViewRadius.value = null
  }
}

function pushTrailPoints(points: readonly Point2D[]) {
  for (let i = 0; i < points.length; i++) {
    const p = points[i]
    if (!Number.isFinite(p.x) || !Number.isFinite(p.y)) continue
    trailX[trailHead] = p.x
    trailY[trailHead] = p.y
    trailHead = (trailHead + 1) % MAX_TRAIL_POINTS
    if (trailCount < MAX_TRAIL_POINTS) trailCount++
  }
}

function clearTrail() {
  trailHead = 0
  trailCount = 0
}

function resetViewMode() {
  manualMode.value = null
  customViewRadius.value = null
}

defineExpose({
  pushTrailPoints,
  clearTrail,
  resetViewMode,
})

// 状态切换时自动回归合适视野：开始测试/撤销回 1x 引导，测试完成自动切特写
watch(
  () => props.snapshot.phase,
  (next, prev) => {
    if (next === 'pull_out' && (prev === 'idle' || prev === 'completed')) {
      manualMode.value = null
      customViewRadius.value = null
    } else if (next === 'completed' && prev !== 'completed') {
      manualMode.value = null
      customViewRadius.value = null
    } else if (next === 'idle') {
      manualMode.value = null
      customViewRadius.value = null
      hoveredSample.value = null
    }
  },
)

watch(
  () => props.snapshot.lastCapturedSampleId,
  (nextId, prevId) => {
    if (nextId !== null && nextId !== prevId) {
      pulseStartMs = performance.now()
    }
  },
)

function pickNiceRingStep(viewR: number): number {
  const candidates = [0.005, 0.01, 0.02, 0.025, 0.05, 0.1, 0.2, 0.25]
  const target = viewR / 4
  for (const c of candidates) {
    if (c >= target) return c
  }
  return 0.25
}

function getGeometry() {
  const width = canvasCssWidth
  const height = canvasCssHeight
  const cx = width / 2
  const cy = height / 2
  const radiusPx = Math.max(48, Math.min(width, height) / 2 - 44)
  const scale = radiusPx / animatedViewRadius
  return { width, height, cx, cy, radiusPx, scale }
}

function syncCanvasSize() {
  const container = containerRef.value
  const canvas = canvasRef.value
  if (!container || !canvas) return
  const rect = container.getBoundingClientRect()
  const width = Math.max(180, Math.floor(rect.width))
  const height = Math.max(180, Math.floor(rect.height))
  if (width <= 0 || height <= 0) return
  canvasCssWidth = width
  canvasCssHeight = height
  const dpr = Math.min(window.devicePixelRatio || 1, 2.5)
  const targetW = Math.round(width * dpr)
  const targetH = Math.round(height * dpr)
  if (canvas.width !== targetW || canvas.height !== targetH) {
    canvas.width = targetW
    canvas.height = targetH
  }
}

function drawFrame(nowMs: number) {
  const canvas = canvasRef.value
  if (!canvas) return
  const ctx = canvas.getContext('2d')
  if (!ctx) return

  // 平滑插值视野半径
  const desiredR = targetViewRadius.value
  if (Math.abs(animatedViewRadius - desiredR) > 0.0005) {
    animatedViewRadius += (desiredR - animatedViewRadius) * 0.18
  } else {
    animatedViewRadius = desiredR
  }

  const { width, height, cx, cy, radiusPx, scale } = getGeometry()
  const viewR = animatedViewRadius
  const isZoomed = viewR < 0.88
  const dprX = canvas.width / width
  const dprY = canvas.height / height
  ctx.setTransform(dprX, 0, 0, dprY, 0, 0)
  ctx.clearRect(0, 0, width, height)

  const toX = (vx: number) => cx + vx * scale
  const toY = (vy: number) => cy - vy * scale

  // 1. 同心参考圆（1x 模式画 0.25~1.0；缩放模式按动态步长加标尺）
  if (!isZoomed) {
    const rings = [0.25, 0.5, 0.75, 1.0]
    for (let i = 0; i < rings.length; i++) {
      ctx.beginPath()
      ctx.arc(cx, cy, rings[i] * radiusPx, 0, Math.PI * 2)
      ctx.strokeStyle = i === rings.length - 1 ? palette.gridStrong : palette.grid
      ctx.lineWidth = i === rings.length - 1 ? 1.5 : 1
      ctx.stroke()
    }
  } else {
    const ringStep = pickNiceRingStep(viewR)
    ctx.font = '10px "JetBrains Mono", monospace'
    ctx.textAlign = 'left'
    ctx.textBaseline = 'middle'
    for (let r = ringStep; r <= viewR + 1e-9; r += ringStep) {
      const pxR = r * scale
      ctx.beginPath()
      ctx.arc(cx, cy, pxR, 0, Math.PI * 2)
      ctx.strokeStyle = palette.grid
      ctx.lineWidth = 1
      ctx.stroke()

      ctx.fillStyle = palette.muted
      ctx.globalAlpha = 0.75
      const label = r < 0.1 ? r.toFixed(3).replace(/0$/, '') : r.toFixed(2)
      ctx.fillText(label, cx + pxR + 3, cy - 6)
      ctx.globalAlpha = 1
    }
    ctx.beginPath()
    ctx.arc(cx, cy, radiusPx, 0, Math.PI * 2)
    ctx.strokeStyle = palette.gridStrong
    ctx.lineWidth = 1.25
    ctx.stroke()
  }

  // 2. 原点十字轴线
  ctx.save()
  ctx.strokeStyle = palette.gridStrong
  ctx.lineWidth = 1
  ctx.setLineDash([4, 4])
  ctx.beginPath()
  ctx.moveTo(cx - radiusPx, cy)
  ctx.lineTo(cx + radiusPx, cy)
  ctx.moveTo(cx, cy - radiusPx)
  ctx.lineTo(cx, cy + radiusPx)
  ctx.stroke()
  ctx.restore()

  // 3. 1x 引导元素（外圈阈值、方向刻度、目标扇区、引导箭头、释放/稳定环）
  if (!isZoomed) {
    // 外圈触发阈值虚线圆
    ctx.save()
    ctx.strokeStyle = palette.blue
    ctx.globalAlpha = 0.25
    ctx.lineWidth = 1
    ctx.setLineDash([3, 4])
    ctx.beginPath()
    ctx.arc(cx, cy, props.outerThreshold * scale, 0, Math.PI * 2)
    ctx.stroke()
    ctx.restore()

    // 方向外圈刻度点
    const completedByDir = new Map<number, number>()
    for (const s of props.samples) {
      completedByDir.set(s.directionIndex, (completedByDir.get(s.directionIndex) ?? 0) + 1)
    }
    const activeStep = props.snapshot.currentStep
    for (const dir of props.directions) {
      const rad = (-dir.angleDeg * Math.PI) / 180
      const mx = cx + Math.cos(rad) * (radiusPx + 10)
      const my = cy + Math.sin(rad) * (radiusPx + 10)
      const isTarget = activeStep?.directionIndex === dir.index
      const hasSamples = (completedByDir.get(dir.index) ?? 0) > 0
      ctx.beginPath()
      ctx.arc(mx, my, isTarget ? 4.5 : 3, 0, Math.PI * 2)
      ctx.fillStyle = isTarget ? palette.blue : hasSamples ? dir.color : palette.gridStrong
      ctx.fill()
    }

    // 目标方向扇区
    if (
      activeStep &&
      (props.snapshot.phase === 'pull_out' ||
        props.snapshot.phase === 'hold_outer' ||
        props.snapshot.phase === 'wait_release')
    ) {
      const centerAngle = (-activeStep.targetAngleDeg * Math.PI) / 180
      const halfTol = (activeStep.toleranceDeg * Math.PI) / 180
      const a0 = centerAngle - halfTol
      const a1 = centerAngle + halfTol
      const outerR = props.outerThreshold * scale
      const sectorColor =
        props.snapshot.phase === 'hold_outer'
          ? palette.green
          : props.snapshot.phase === 'wait_release'
            ? palette.orange
            : palette.blue

      ctx.save()
      ctx.beginPath()
      ctx.moveTo(cx, cy)
      ctx.arc(cx, cy, radiusPx, a0, a1)
      ctx.closePath()
      ctx.fillStyle = sectorColor
      ctx.globalAlpha = props.snapshot.phase === 'wait_release' ? 0.08 : 0.13
      ctx.fill()

      ctx.beginPath()
      ctx.arc(cx, cy, radiusPx, a0, a1)
      ctx.arc(cx, cy, outerR, a1, a0, true)
      ctx.closePath()
      ctx.fillStyle = sectorColor
      ctx.globalAlpha = props.snapshot.phase === 'hold_outer' ? 0.42 : 0.28
      ctx.fill()

      ctx.beginPath()
      ctx.arc(cx, cy, radiusPx, a0, a1)
      ctx.strokeStyle = sectorColor
      ctx.globalAlpha = 0.95
      ctx.lineWidth = props.snapshot.phase === 'hold_outer' ? 3.5 : 2.5
      ctx.stroke()

      if (props.snapshot.phase === 'pull_out') {
        const pulse = 0.5 + 0.5 * Math.sin(nowMs * 0.006)
        const arrowLen = (0.36 + pulse * 0.34) * radiusPx
        const ax = cx + Math.cos(centerAngle) * arrowLen
        const ay = cy + Math.sin(centerAngle) * arrowLen
        ctx.beginPath()
        ctx.moveTo(cx, cy)
        ctx.lineTo(ax, ay)
        ctx.strokeStyle = palette.blue
        ctx.globalAlpha = 0.72
        ctx.lineWidth = 2
        ctx.stroke()

        const headSize = 7
        ctx.beginPath()
        ctx.moveTo(ax, ay)
        ctx.lineTo(
          ax - Math.cos(centerAngle - 0.5) * headSize,
          ay - Math.sin(centerAngle - 0.5) * headSize,
        )
        ctx.lineTo(
          ax - Math.cos(centerAngle + 0.5) * headSize,
          ay - Math.sin(centerAngle + 0.5) * headSize,
        )
        ctx.closePath()
        ctx.fillStyle = palette.blue
        ctx.globalAlpha = 0.85
        ctx.fill()
      }

      if (props.snapshot.phase === 'hold_outer' && props.snapshot.holdProgress > 0) {
        const span = a1 - a0
        ctx.beginPath()
        ctx.arc(cx, cy, outerR - 3, a0, a0 + span * props.snapshot.holdProgress)
        ctx.strokeStyle = palette.green
        ctx.globalAlpha = 1
        ctx.lineWidth = 3
        ctx.stroke()
      }
      ctx.restore()
    }

    // 松手与回中稳定中心视觉环
    if (props.snapshot.phase === 'wait_release') {
      const pulse = 0.5 + 0.5 * Math.sin(nowMs * 0.009)
      ctx.save()
      ctx.beginPath()
      ctx.arc(cx, cy, radiusPx * (0.15 + pulse * 0.08), 0, Math.PI * 2)
      ctx.strokeStyle = palette.orange
      ctx.globalAlpha = 0.35 + pulse * 0.5
      ctx.lineWidth = 2.5
      ctx.stroke()
      ctx.restore()
    } else if (props.snapshot.phase === 'settling') {
      const ringR = radiusPx * 0.2
      ctx.save()
      ctx.beginPath()
      ctx.arc(cx, cy, ringR, 0, Math.PI * 2)
      ctx.strokeStyle = palette.gridStrong
      ctx.lineWidth = 3
      ctx.stroke()

      const startA = -Math.PI / 2
      ctx.beginPath()
      ctx.arc(cx, cy, ringR, startA, startA + Math.PI * 2 * props.snapshot.settleProgress)
      ctx.strokeStyle = palette.green
      ctx.lineWidth = 3.5
      ctx.lineCap = 'round'
      ctx.stroke()
      ctx.restore()
    }

    // 淡色拉动轨迹点
    if (props.showTrail && trailCount > 0) {
      const startIdx = (trailHead - trailCount + MAX_TRAIL_POINTS) % MAX_TRAIL_POINTS
      ctx.save()
      ctx.fillStyle = palette.blue
      for (let i = 0; i < trailCount; i++) {
        const idx = (startIdx + i) % MAX_TRAIL_POINTS
        const px = toX(trailX[idx])
        const py = toY(trailY[idx])
        ctx.globalAlpha = 0.07 + (i / trailCount) * 0.32
        ctx.fillRect(px - 1, py - 1, 2, 2)
      }
      ctx.restore()
    }
  }

  // 4. 死区图形叠加层（无论 1x 还是特写视野均真实绘制）
  const summary = props.summary
  if (summary.sampleCount > 0) {
    // 轴向死区矩形框
    if (props.showAxialBox && (summary.axialX > 0 || summary.axialY > 0)) {
      ctx.save()
      ctx.beginPath()
      ctx.rect(
        toX(-summary.axialX),
        toY(summary.axialY),
        summary.axialX * 2 * scale,
        summary.axialY * 2 * scale,
      )
      ctx.fillStyle = palette.orange
      ctx.globalAlpha = 0.05
      ctx.fill()
      ctx.strokeStyle = palette.orange
      ctx.globalAlpha = 0.72
      ctx.lineWidth = 1.25
      ctx.setLineDash([5, 4])
      ctx.stroke()
      ctx.restore()
    }

    // 推荐死区圆 r_rec
    if (summary.rRecommended > 0) {
      ctx.save()
      ctx.beginPath()
      ctx.arc(cx, cy, summary.rRecommended * scale, 0, Math.PI * 2)
      ctx.strokeStyle = palette.green
      ctx.globalAlpha = 0.85
      ctx.lineWidth = 1.5
      ctx.setLineDash([6, 4])
      ctx.stroke()
      ctx.restore()
    }

    // 实测包络圆 r_max
    if (summary.rMax > 0) {
      ctx.save()
      ctx.beginPath()
      ctx.arc(cx, cy, summary.rMax * scale, 0, Math.PI * 2)
      ctx.fillStyle = palette.blue
      ctx.globalAlpha = 0.1
      ctx.fill()
      ctx.strokeStyle = palette.blue
      ctx.globalAlpha = 0.92
      ctx.lineWidth = 2
      ctx.stroke()
      ctx.restore()
    }

    // 落点凸包多边形
    const hull = summary.convexHull
    if (hull.length >= 3) {
      ctx.save()
      ctx.beginPath()
      ctx.moveTo(toX(hull[0].x), toY(hull[0].y))
      for (let i = 1; i < hull.length; i++) {
        ctx.lineTo(toX(hull[i].x), toY(hull[i].y))
      }
      ctx.closePath()
      ctx.fillStyle = palette.purple
      ctx.globalAlpha = 0.22
      ctx.fill()
      ctx.strokeStyle = palette.purple
      ctx.globalAlpha = 0.9
      ctx.lineWidth = 1.75
      ctx.stroke()
      ctx.restore()
    } else if (hull.length === 2) {
      ctx.save()
      ctx.beginPath()
      ctx.moveTo(toX(hull[0].x), toY(hull[0].y))
      ctx.lineTo(toX(hull[1].x), toY(hull[1].y))
      ctx.strokeStyle = palette.purple
      ctx.globalAlpha = 0.85
      ctx.lineWidth = 1.75
      ctx.stroke()
      ctx.restore()
    }

    // 质心十字（特写模式下显示更清晰）
    if (isZoomed) {
      const centX = toX(summary.centroid.x)
      const centY = toY(summary.centroid.y)
      ctx.save()
      ctx.beginPath()
      ctx.moveTo(cx, cy)
      ctx.lineTo(centX, centY)
      ctx.strokeStyle = palette.red
      ctx.globalAlpha = 0.55
      ctx.lineWidth = 1.25
      ctx.stroke()

      const arm = 5.5
      ctx.beginPath()
      ctx.moveTo(centX - arm, centY)
      ctx.lineTo(centX + arm, centY)
      ctx.moveTo(centX, centY - arm)
      ctx.lineTo(centX, centY + arm)
      ctx.strokeStyle = palette.red
      ctx.globalAlpha = 0.95
      ctx.lineWidth = 2
      ctx.stroke()
      ctx.restore()
    }

    // 回中落点散点
    const hlDir = props.highlightedDirectionIndex
    const hoveredId = hoveredSample.value?.id ?? null
    for (const s of props.samples) {
      const px = toX(s.x)
      const py = toY(s.y)
      const color = props.directions[s.directionIndex]?.color ?? palette.blue
      const isHovered = s.id === hoveredId
      const isHighlighted = hlDir === null || hlDir === s.directionIndex

      ctx.save()
      ctx.globalAlpha = isHovered ? 1 : isHighlighted ? 0.92 : 0.2
      ctx.beginPath()
      ctx.arc(px, py, isHovered ? 5.5 : isZoomed ? 4 : 2.8, 0, Math.PI * 2)
      ctx.fillStyle = color
      ctx.fill()

      if (isHovered || (hlDir !== null && hlDir === s.directionIndex)) {
        ctx.beginPath()
        ctx.arc(px, py, isHovered ? 8.5 : 6.5, 0, Math.PI * 2)
        ctx.strokeStyle = isHovered ? palette.text : color
        ctx.lineWidth = 1.5
        ctx.stroke()
      }
      ctx.restore()
    }
  }

  // 5. 单次记录成功视觉脉冲
  if (pulseStartMs > 0) {
    const elapsed = nowMs - pulseStartMs
    if (elapsed < 400) {
      const p = elapsed / 400
      ctx.save()
      ctx.beginPath()
      ctx.arc(cx, cy, radiusPx * (0.08 + p * 0.24), 0, Math.PI * 2)
      ctx.strokeStyle = palette.green
      ctx.globalAlpha = (1 - p) * 0.8
      ctx.lineWidth = 2.5
      ctx.stroke()
      ctx.restore()
    } else {
      pulseStartMs = 0
    }
  }

  // 6. 实时摇杆光标
  const liveDist = Math.hypot(props.snapshot.lastPoint.x, props.snapshot.lastPoint.y)
  if (!isZoomed || liveDist <= viewR * 1.08) {
    const curX = toX(props.snapshot.lastPoint.x)
    const curY = toY(props.snapshot.lastPoint.y)
    ctx.save()
    if (!isZoomed) {
      ctx.beginPath()
      ctx.moveTo(cx, cy)
      ctx.lineTo(curX, curY)
      ctx.strokeStyle = palette.text
      ctx.globalAlpha = 0.35
      ctx.lineWidth = 1.5
      ctx.stroke()
    }

    ctx.beginPath()
    ctx.arc(curX, curY, isZoomed ? 4 : 4.5, 0, Math.PI * 2)
    ctx.fillStyle = palette.text
    ctx.globalAlpha = isZoomed ? 0.85 : 1
    ctx.fill()
    ctx.lineWidth = 1.5
    ctx.strokeStyle = palette.blue
    ctx.stroke()
    ctx.restore()
  }
}

function startRenderLoop() {
  const loop = (nowMs: number) => {
    drawFrame(nowMs)
    rafId = requestAnimationFrame(loop)
  }
  rafId = requestAnimationFrame(loop)
}

// ─── 滚轮缩放与落点悬停拾取 ─────────────────────────────────────
function handleWheel(e: WheelEvent) {
  if (props.samples.length === 0) return
  const baseR = effectiveViewMode.value === 'guide' ? 1.0 : targetViewRadius.value
  const nextR = clamp(baseR * (e.deltaY > 0 ? 1.18 : 0.84), 0.02, 1.0)
  if (nextR >= 0.96) {
    manualMode.value = 'guide'
    customViewRadius.value = null
  } else {
    manualMode.value = 'zoom'
    customViewRadius.value = nextR
  }
}

function handleHoverMove(e: MouseEvent) {
  const container = containerRef.value
  if (!container || props.samples.length === 0 || isSimDragging.value) {
    hoveredSample.value = null
    return
  }
  const rect = container.getBoundingClientRect()
  const mx = e.clientX - rect.left
  const my = e.clientY - rect.top
  hoverPointer.value = { x: mx, y: my }

  const { cx, cy, scale } = getGeometry()
  const hitSq = 10 * 10
  let closest: DeadzoneSample | null = null
  let bestSq = hitSq

  for (let i = 0; i < props.samples.length; i++) {
    const s = props.samples[i]
    const dx = mx - (cx + s.x * scale)
    const dy = my - (cy - s.y * scale)
    const dSq = dx * dx + dy * dy
    if (dSq <= bestSq) {
      bestSq = dSq
      closest = s
    }
  }
  hoveredSample.value = closest
}

function handleHoverLeave() {
  hoveredSample.value = null
}

// ─── 预览态拖拽模拟（仅非 WebView2 无手柄且处于 1x 引导视野时启用） ─
function pointerToStick(e: PointerEvent): Point2D {
  const container = containerRef.value
  if (!container) return { x: 0, y: 0 }
  const rect = container.getBoundingClientRect()
  const cx = rect.left + rect.width / 2
  const cy = rect.top + rect.height / 2
  const radius = Math.max(48, Math.min(rect.width, rect.height) / 2 - 44)
  let x = (e.clientX - cx) / radius
  let y = -(e.clientY - cy) / radius
  const mag = Math.hypot(x, y)
  if (mag > 1.0) {
    x /= mag
    y /= mag
  }
  return { x, y }
}

function handlePointerDown(e: PointerEvent) {
  if (!props.previewDragEnabled || effectiveViewMode.value !== 'guide') return
  if (e.target !== canvasRef.value) return
  if (simSpringRaf) {
    cancelAnimationFrame(simSpringRaf)
    simSpringRaf = 0
  }
  isSimDragging.value = true
  hoveredSample.value = null
  ;(e.currentTarget as HTMLElement)?.setPointerCapture?.(e.pointerId)
  simCurrent = pointerToStick(e)
  emit('simPoint', { ...simCurrent })
}

function handlePointerMove(e: PointerEvent) {
  if (!props.previewDragEnabled || !isSimDragging.value) return
  simCurrent = pointerToStick(e)
  emit('simPoint', { ...simCurrent })
}

function handlePointerUp() {
  if (!props.previewDragEnabled || !isSimDragging.value) return
  isSimDragging.value = false

  const start = { ...simCurrent }
  const biasX = 0.014 + start.x * 0.022 + (Math.random() - 0.5) * 0.012
  const biasY = -0.008 + start.y * 0.022 + (Math.random() - 0.5) * 0.012
  const t0 = performance.now()
  const duration = 180

  const stepSpring = (now: number) => {
    const p = Math.min(1, (now - t0) / duration)
    const decay = Math.exp(-5.2 * p) * Math.cos(Math.PI * 1.4 * p)
    const x = biasX + (start.x - biasX) * decay
    const y = biasY + (start.y - biasY) * decay
    simCurrent = { x, y }
    emit('simPoint', { x, y })
    if (p < 1) {
      simSpringRaf = requestAnimationFrame(stepSpring)
    } else {
      simSpringRaf = 0
      simCurrent = { x: biasX, y: biasY }
      emit('simPoint', { x: biasX, y: biasY })
    }
  }
  simSpringRaf = requestAnimationFrame(stepSpring)
}

onMounted(() => {
  readThemePalette()
  syncCanvasSize()
  if (containerRef.value) {
    resizeObserver = new ResizeObserver(() => syncCanvasSize())
    resizeObserver.observe(containerRef.value)
  }
  themeObserver = new MutationObserver(() => readThemePalette())
  themeObserver.observe(document.documentElement, {
    attributes: true,
    attributeFilter: ['data-theme', 'data-glass'],
  })
  startRenderLoop()
})

onUnmounted(() => {
  if (rafId) cancelAnimationFrame(rafId)
  if (simSpringRaf) cancelAnimationFrame(simSpringRaf)
  resizeObserver?.disconnect()
  themeObserver?.disconnect()
})
</script>
