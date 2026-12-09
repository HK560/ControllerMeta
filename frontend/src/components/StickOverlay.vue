<template>
  <!-- 外部覆盖层专用：圆形摇杆轨迹 Canvas，半透明底板，渐变消退光点 -->
  <div class="cm-stick-wrap stick-overlay-wrap">
    <canvas ref="canvasRef" class="cm-stick-canvas"></canvas>
    <span v-if="label" class="cm-stick-label stick-label">{{ label }}</span>
  </div>
</template>

<script setup>
import { ref, watch, onMounted, onUnmounted, nextTick } from 'vue'

const props = defineProps({
  points:      { type: Array,   default: () => [] }, // [{x, y, t}] 每帧批量
  maxPoints:   { type: Number,  default: 2500 },
  label:       { type: String,  default: '' },
  resetSignal: { type: Number,  default: 0 },
  isActive:    { type: Boolean, default: true },
})

const canvasRef = ref(null)

// ─── 非响应式圆形缓冲区（与 StickPlot 同模式，避免响应式开销）──────────
let trailBuffer = []
let trailHead = 0
let trailSize = 0

// ─── Canvas 状态 ──────────────────────────────────────────────────────
let ctx = null
let canvasSize = 0
let dpr = 1
let animFrameId = null
let cx = 0, cy = 0       // 中心坐标（逻辑像素）
let plotRadius = 0        // 摇杆绘图半径（不含内边距）

// ─── 主题颜色与尺寸 ───────────────────────────────────────────────────
const DEFAULT_TRAIL_SIZE = 7  // 默认轨迹最大直径（px，--cm-stick-trail-size）
const DEFAULT_DOT_SIZE = 12   // 默认当前位置实心点直径（px，--cm-stick-dot-size）

const colors = {
  bgCard:  'rgba(26, 29, 39, 0.80)',   // --cm-stick-bg / --cs-bg-card + alpha
  accent:  '#4f8cff',                  // --cm-stick-trail / --cs-accent-blue
  border:  'rgba(79, 140, 255, 0.25)', // --cm-stick-ring / 边界圆
  cross:   'rgba(255, 255, 255, 0.10)',// --cm-stick-cross / 十字准星
  dot:     'white',                    // --cm-stick-dot / 中心白点
  dotGlow: 'rgba(150, 200, 255, 1)',   // --cm-stick-dot-glow / 内光晕
}

const sizes = {
  trailMax: DEFAULT_TRAIL_SIZE,
  trailMin: DEFAULT_TRAIL_SIZE * 0.32,
  dotRadius: DEFAULT_DOT_SIZE * 0.5,
}

function parseCssSize(raw, fallback, min = 1, max = 120) {
  if (!raw) return fallback
  const parsed = Number.parseFloat(raw)
  if (!Number.isFinite(parsed)) return fallback
  return Math.min(max, Math.max(min, parsed))
}

function updateColors() {
  const target = canvasRef.value || document.documentElement
  const style = getComputedStyle(target)
  // 优先级：OBS Custom CSS (--cm-stick-*) > URL 参数 (--cm-url-stick-*) > 主题/内置默认值
  const customBg = style.getPropertyValue('--cm-stick-bg').trim() || style.getPropertyValue('--cm-url-stick-bg').trim()
  if (customBg) {
    colors.bgCard = customBg
  } else {
    const cardRgb = style.getPropertyValue('--cs-card-rgb').trim()
    if (cardRgb) colors.bgCard = `rgba(${cardRgb}, 0.80)`
  }

  const customTrail = style.getPropertyValue('--cm-stick-trail').trim() || style.getPropertyValue('--cm-url-stick-trail').trim()
  const accent = customTrail || style.getPropertyValue('--cs-accent-blue').trim()
  if (accent) colors.accent = accent

  const customRing = style.getPropertyValue('--cm-stick-ring').trim()
  if (customRing) colors.border = customRing

  const customCross = style.getPropertyValue('--cm-stick-cross').trim()
  if (customCross) colors.cross = customCross

  const customDot = style.getPropertyValue('--cm-stick-dot').trim() || style.getPropertyValue('--cm-url-stick-dot').trim()
  if (customDot) colors.dot = customDot

  const customDotGlow = style.getPropertyValue('--cm-stick-dot-glow').trim() || style.getPropertyValue('--cm-url-stick-dot-glow').trim()
  if (customDotGlow) colors.dotGlow = customDotGlow

  const trailSizeRaw = style.getPropertyValue('--cm-stick-trail-size').trim() || style.getPropertyValue('--cm-url-stick-trail-size').trim()
  const trailSize = parseCssSize(
    trailSizeRaw,
    DEFAULT_TRAIL_SIZE,
    1,
    80,
  )
  sizes.trailMax = trailSize
  sizes.trailMin = Math.max(1, trailSize * 0.32)

  const dotSizeRaw = style.getPropertyValue('--cm-stick-dot-size').trim() || style.getPropertyValue('--cm-url-stick-dot-size').trim()
  const dotSize = parseCssSize(
    dotSizeRaw,
    DEFAULT_DOT_SIZE,
    2,
    120,
  )
  sizes.dotRadius = dotSize * 0.5
}

// ─── Canvas 初始化（DPR-aware，与 StickPlot 相同模式）────────────────
function initCanvas() {
  const canvas = canvasRef.value
  if (!canvas) return
  const layoutWidth = Math.floor(canvas.clientWidth)
  canvasSize = layoutWidth % 2 !== 0 ? layoutWidth - 1 : layoutWidth
  if (canvasSize <= 0) return

  const rect = canvas.getBoundingClientRect()
  const visualScale = rect.width > 0 ? rect.width / canvasSize : 1
  // 结合外层 CSS transform 的视觉缩放倍率计算渲染 DPR，保持绘制元素比例恒定且放大不糊。
  dpr = Math.min(4, Math.max(2, (window.devicePixelRatio || 1) * visualScale))

  canvas.width  = Math.round(canvasSize * dpr)
  canvas.height = Math.round(canvasSize * dpr)
  ctx = canvas.getContext('2d', { alpha: true })
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0)
  cx = cy = canvasSize / 2
  plotRadius = (canvasSize / 2) * 0.90  // 仅保留光点光晕不被裁切的极小余量
  updateColors()
}

function handleResize() {
  // 等待外层缩放舞台同步更新 transform 后再重新采样视觉缩放倍率。
  requestAnimationFrame(initCanvas)
}

// ─── 清空轨迹 ─────────────────────────────────────────────────────────
function clearTrail() {
  trailBuffer = new Array(props.maxPoints)
  trailHead = 0
  trailSize = 0
}

// ─── 每帧渲染 ─────────────────────────────────────────────────────────
function drawFrame() {
  if (!ctx || canvasSize <= 0) {
    animFrameId = requestAnimationFrame(drawFrame)
    return
  }

  const size = canvasSize
  ctx.clearRect(0, 0, size, size)

  // 1. 半透明暗色圆形底板
  ctx.beginPath()
  ctx.arc(cx, cy, size / 2, 0, Math.PI * 2)
  ctx.fillStyle = colors.bgCard
  ctx.fill()

  // 2. 边界圆（摇杆物理极限）
  ctx.beginPath()
  ctx.arc(cx, cy, plotRadius, 0, Math.PI * 2)
  ctx.strokeStyle = colors.border
  ctx.lineWidth = 1.5
  ctx.stroke()

  // 3. 十字准星（极淡虚线）
  ctx.strokeStyle = colors.cross
  ctx.lineWidth = 1
  ctx.setLineDash([4, 6])
  ctx.beginPath()
  ctx.moveTo(cx - plotRadius * 0.5, cy)
  ctx.lineTo(cx + plotRadius * 0.5, cy)
  ctx.stroke()
  ctx.beginPath()
  ctx.moveTo(cx, cy - plotRadius * 0.5)
  ctx.lineTo(cx, cy + plotRadius * 0.5)
  ctx.stroke()
  ctx.setLineDash([])

  // 4. 渐变消退光点轨迹（oldest → newest）
  if (trailSize > 0) {
    const cap = trailBuffer.length
    const startIdx = (trailHead - trailSize + cap) % cap
    const oneOverSize = 1 / Math.max(trailSize, 1)

    ctx.fillStyle = colors.accent

    for (let i = 0; i < trailSize; i++) {
      const ageRatio = i * oneOverSize          // 0=最旧, 接近1=最新
      const alpha = Math.pow(ageRatio, 1.5) * 0.88
      if (alpha < 0.03) continue               // 跳过几乎不可见的旧点

      const p = trailBuffer[(startIdx + i) % cap]
      const px = cx + p.x * plotRadius
      const py = cy - p.y * plotRadius          // Y 轴翻转

      const dotSize = sizes.trailMin + ageRatio * (sizes.trailMax - sizes.trailMin)

      ctx.globalAlpha = alpha
      ctx.fillRect(
        px - dotSize * 0.5,
        py - dotSize * 0.5,
        dotSize, dotSize
      )
    }
    ctx.globalAlpha = 1
  }

  // 5. 当前位置发光效果（最新点）
  if (trailSize > 0) {
    const cap = trailBuffer.length
    const latest = trailBuffer[(trailHead - 1 + cap) % cap]
    const lx = Math.round(cx + latest.x * plotRadius)
    const ly = Math.round(cy - latest.y * plotRadius)

    const dotR = sizes.dotRadius

    // 外光晕（蓝）
    ctx.globalAlpha = 0.22
    ctx.beginPath()
    ctx.arc(lx, ly, dotR * 2.8, 0, Math.PI * 2)
    ctx.fillStyle = colors.accent
    ctx.fill()

    // 中光晕（亮蓝）
    ctx.globalAlpha = 0.52
    ctx.beginPath()
    ctx.arc(lx, ly, dotR * 1.8, 0, Math.PI * 2)
    ctx.fillStyle = colors.dotGlow
    ctx.fill()

    // 实心白点
    ctx.globalAlpha = 1
    ctx.beginPath()
    ctx.arc(lx, ly, dotR, 0, Math.PI * 2)
    ctx.fillStyle = colors.dot
    ctx.fill()
  }

  animFrameId = requestAnimationFrame(drawFrame)
}

// ─── 响应数据批量写入缓冲区（与 StickPlot 相同模式）─────────────────
watch(() => props.points, (newPoints) => {
  if (!newPoints || newPoints.length === 0) return
  const cap = props.maxPoints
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
}, { deep: false })

// 外部重置信号（设备切换时清空轨迹）
watch(() => props.resetSignal, () => { clearTrail() })

// maxPoints 变化时重建缓冲区，保留最新点
watch(() => props.maxPoints, (newLimit) => {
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
})

// isActive 控制 rAF 暂停/继续
watch(() => props.isActive, (active) => {
  if (active) {
    if (!animFrameId) animFrameId = requestAnimationFrame(drawFrame)
  } else {
    if (animFrameId) { cancelAnimationFrame(animFrameId); animFrameId = null }
  }
})

let observer = null

onMounted(async () => {
  await nextTick()
  clearTrail()
  initCanvas()
  animFrameId = requestAnimationFrame(drawFrame)
  window.addEventListener('resize', handleResize)

  // 监听主题切换（data-theme 属性变化）
  observer = new MutationObserver((mutations) => {
    mutations.forEach((m) => {
      if (m.type === 'attributes' &&
          (m.attributeName === 'data-theme' || m.attributeName === 'class')) {
        updateColors()
      }
    })
  })
  observer.observe(document.documentElement, {
    attributes: true,
    attributeFilter: ['data-theme', 'class'],
  })
})

onUnmounted(() => {
  if (animFrameId) cancelAnimationFrame(animFrameId)
  window.removeEventListener('resize', handleResize)
  if (observer) observer.disconnect()
})
</script>

<style>
.stick-overlay-wrap {
  position: relative;
  width: 100%;
  aspect-ratio: 1 / 1;
  border-radius: var(--cm-stick-radius, 50%);
  overflow: hidden;
  background-color: var(--cm-stick-container-bg, transparent);
  background-image: var(--cm-stick-bg-image, none);
  background-size: cover;
  background-position: center;
}

.stick-overlay-wrap .cm-stick-canvas {
  width: 100%;
  height: 100%;
  display: block;
}

.stick-overlay-wrap .stick-label {
  position: absolute;
  bottom: 13%;
  left: 50%;
  transform: translateX(-50%);
  font-size: 20px;
  font-weight: 700;
  letter-spacing: 0.15em;
  color: var(--cm-stick-label-color, rgba(255, 255, 255, 0.28));
  pointer-events: none;
  user-select: none;
}
</style>
