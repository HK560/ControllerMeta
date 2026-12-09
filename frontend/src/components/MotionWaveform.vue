<template>
  <div class="relative w-full h-full overflow-hidden cursor-crosshair select-none group" ref="containerRef"
    @wheel.prevent="handleWheel" @mousedown="handleMouseDown" @mousemove="handleMouseMove" @mouseup="handleMouseUp"
    @mouseleave="handleMouseLeave" @dblclick="resetView" @contextmenu.prevent>
    <canvas ref="canvasRef" class="w-full h-full block" />
    

    <!-- Interaction Hint (Bottom Left) -->
    <div class="absolute bottom-1 left-2 z-10 opacity-0 group-hover:opacity-60 transition-opacity text-[10px] text-(--cs-text-secondary) pointer-events-none whitespace-nowrap">
      Scroll: Zoom | Drag: Pan | Shift+Scroll: Y-Axis
    </div>

    <!-- Hover Tooltip -->
    <div v-if="hoverPoint"
      class="absolute pointer-events-none z-30 px-2 py-1.5 bg-(--cs-bg-tooltip)/95 border border-(--cs-border) rounded shadow-xl cs-mono flex flex-col gap-1 backdrop-blur-sm"
      :style="{ left: hoverX + 'px', top: (hoverY - 25) + 'px', transform: 'translate(-50%, -100%)' }">
      <div class="flex flex-col gap-0.5" v-for="info in hoverPoint.info" :key="info.axis">
        <div class="flex items-center justify-between gap-4">
          <span class="text-[9px] uppercase font-bold" :style="{ color: info.color }">{{ info.axisName }}</span>
          <span class="text-[10px] font-bold" :style="{ color: info.color }">{{ info.val.toFixed(5) }}</span>
        </div>
      </div>
    </div>

    <!-- Zoom/Pan Controls (Top Right) -->
    <div v-if="offsetXUs !== 0 || offsetY !== 0 || isZoomed"
      class="absolute top-4 right-4 flex flex-col items-end gap-1 pointer-events-none z-20">
      <button @click.stop="resetView"
        class="pointer-events-auto px-2 py-1 rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) text-[9px] border border-(--cs-accent-blue)/30 hover:bg-(--cs-accent-blue)/10 transition-all shadow-lg active:scale-95 uppercase flex items-center h-5">
        Reset
      </button>
      <div class="px-2 py-1 rounded bg-(--cs-accent-blue)/20 text-(--cs-accent-blue) text-[9px] border border-(--cs-accent-blue)/30 backdrop-blur-sm shadow-lg flex items-center h-5">
        Zoom: {{ ((props.timeWindow * 1e6) / viewWindowUs).toFixed(1) }}x
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, onMounted, onUnmounted, watch } from 'vue'

const props = defineProps({
  label: { type: String, default: '' },
  unit: { type: String, default: '' },
  range: { type: Number, default: 2000 },
  autoScale: { type: Boolean, default: true },
  timeWindow: { type: Number, default: 3 },
  paused: { type: Boolean, default: false },
})

const canvasRef = ref(null)

// 非响应式循环缓冲区
const BUF_SIZE = 10000
const bufX = new Float32Array(BUF_SIZE)
const bufY = new Float32Array(BUF_SIZE)
const bufZ = new Float32Array(BUF_SIZE)
const bufT = new Float64Array(BUF_SIZE) // 微秒时间戳
let head = 0
let count = 0
let totalPushed = 0
let peakX = 0, peakY = 0, peakZ = 0
let minX = 0, maxX = 0, minY = 0, maxY = 0, minZ = 0, maxZ = 0
let minMaxInitialized = false

// View State
const viewWindowUs = ref(props.timeWindow * 1000000)
const viewRange = ref(props.range)
const offsetXUs = ref(0)
const offsetY = ref(0)
const isAutoRange = ref(props.autoScale)

const isDragging = ref(false)
const isZoomed = ref(false)
let lastMouseX = 0
let lastMouseY = 0

// Hover state
const hoverPoint = ref(null)
const hoverX = ref(0)
const hoverY = ref(0)
const baseDotSize = ref(2.0)

watch(() => props.timeWindow, (val) => { if (!isZoomed.value && !isDragging.value) viewWindowUs.value = val * 1000000 })
watch(() => props.range, (val) => { if (!isZoomed.value && !isDragging.value && val > 0) viewRange.value = val })
watch(() => props.autoScale, (val) => { if (!isZoomed.value && !isDragging.value) isAutoRange.value = val })

function resetView() {
  viewWindowUs.value = props.timeWindow * 1000000
  viewRange.value = props.range
  offsetXUs.value = 0
  offsetY.value = 0
  isZoomed.value = false
  isAutoRange.value = props.autoScale
}

function handleWheel(e) {
  isZoomed.value = true
  const canvas = canvasRef.value
  if (!canvas) return
  const rect = canvas.getBoundingClientRect()
  
  const paddingL = 60
  const paddingT = 20
  const paddingR = 20
  const paddingB = 30
  
  const chartW = rect.width - paddingL - paddingR
  
  const mx = (e.clientX - rect.left - paddingL) / chartW
  
  const zoomFactor = e.deltaY > 0 ? 1.2 : 0.8
  
  if (e.shiftKey) {
    // Zoom Y axis (amplitude)
    isAutoRange.value = false
    const oldRange = viewRange.value
    viewRange.value = Math.max(0.001, oldRange * zoomFactor)
  } else if (e.ctrlKey) {
    baseDotSize.value = Math.max(1, Math.min(10, baseDotSize.value * (e.deltaY > 0 ? 0.9 : 1.1)))
  } else {
    // Zoom X axis (time)
    const oldWin = viewWindowUs.value
    const newWin = Math.max(1000, Math.min(60000000, oldWin * zoomFactor))
    // Offset correction to zoom around mouse
    offsetXUs.value += (oldWin - newWin) * (1 - mx)
    viewWindowUs.value = newWin
  }
}

function handleMouseDown(e) {
  if (e.button === 1 || e.button === 0) {
    isDragging.value = true
    lastMouseX = e.clientX
    lastMouseY = e.clientY
  }
}

function handleMouseMove(e) {
  const canvas = canvasRef.value
  if (!canvas) return
  const rect = canvas.getBoundingClientRect()

  if (isDragging.value) {
    const dx = e.clientX - lastMouseX
    const dy = e.clientY - lastMouseY

    const usPerPixelX = viewWindowUs.value / (rect.width - 80)
    offsetXUs.value += dx * usPerPixelX

    const rangePerPixelY = (viewRange.value * 2) / (rect.height - 50)
    offsetY.value += dy * rangePerPixelY
    
    isAutoRange.value = false
    lastMouseX = e.clientX
    lastMouseY = e.clientY
    isZoomed.value = true
  } else {
    // Hover logic
    const dpr = window.devicePixelRatio || 1
    const paddingL = 60 * dpr
    const paddingR = 20 * dpr
    const paddingT = 20 * dpr
    const paddingB = 30 * dpr
    const chartW = canvas.width - paddingL - paddingR
    const chartH = canvas.height - paddingT - paddingB

    const mx = (e.clientX - rect.left) * dpr
    const my = (e.clientY - rect.top) * dpr

    if (mx >= paddingL && mx <= paddingL + chartW && my >= paddingT && my <= paddingT + chartH) {
      if (count < 2) return
      
      const lastIdx = (head + count - 1) % BUF_SIZE
      const baseNow = bufT[lastIdx]
      const now = baseNow - offsetXUs.value
      const windowUs = viewWindowUs.value

      let bestIdx = -1
      let minDistX = Infinity

      for (let i = 0; i < count; i++) {
        const idx = (head + count - 1 - i + BUF_SIZE) % BUF_SIZE
        const t = bufT[idx]
        const diff = now - t
        if (diff < 0) continue
        if (diff > windowUs + 10000) break
        
        const px = paddingL + chartW - (diff / windowUs) * chartW
        const dist = Math.abs(mx - px)
        if (dist < minDistX && dist < 30 * dpr) {
          minDistX = dist
          bestIdx = idx
        }
      }

      if (bestIdx !== -1) {
        const t = bufT[bestIdx]
        const diff = now - t
        const px = paddingL + chartW - (diff / windowUs) * chartW
        
        // Find best Y to position tooltip
        let avgY = 0
        const bufs = [bufX, bufY, bufZ]
        for (let axis = 0; axis < 3; axis++) {
            const val = bufs[axis][bestIdx]
            const y = paddingT + chartH/2 - ((val - offsetY.value) / viewRange.value) * (chartH / 2)
            avgY += y
        }
        avgY /= 3
        
        hoverPoint.value = {
          t,
          px: px / dpr,
          py: avgY / dpr,
          info: [
            { axis: 0, axisName: 'X', val: bufX[bestIdx], color: '#ef4444' },
            { axis: 1, axisName: 'Y', val: bufY[bestIdx], color: '#22c55e' },
            { axis: 2, axisName: 'Z', val: bufZ[bestIdx], color: '#3b82f6' }
          ]
        }
        hoverX.value = px / dpr
        hoverY.value = my / dpr
      } else {
        hoverPoint.value = null
      }
    } else {
      hoverPoint.value = null
    }
  }
}

function handleMouseUp() { isDragging.value = false }
function handleMouseLeave() { isDragging.value = false; hoverPoint.value = null }

/** 外部调用 */
function pushSamples(samples) {
  if (props.paused || !samples?.length) return
  
  for (const s of samples) {
    const idx = (head + count) % BUF_SIZE
    const vx = s.gx ?? s.ax ?? 0
    const vy = s.gy ?? s.ay ?? 0
    const vz = s.gz ?? s.az ?? 0
    const ts = s.t ?? s.timestamp ?? 0
    
    bufX[idx] = vx
    bufY[idx] = vy
    bufZ[idx] = vz
    bufT[idx] = ts
    
    if (count < BUF_SIZE) {
      count++
    } else {
      head = (head + 1) % BUF_SIZE
    }
    totalPushed++

    // Update Peak (Absolute)
    const ax = Math.abs(vx), ay = Math.abs(vy), az = Math.abs(vz)
    if (ax > peakX) peakX = ax
    if (ay > peakY) peakY = ay
    if (az > peakZ) peakZ = az
    
    // Update Min/Max
    if (!minMaxInitialized) {
      minX = maxX = vx
      minY = maxY = vy
      minZ = maxZ = vz
      minMaxInitialized = true
    } else {
      if (vx < minX) minX = vx; if (vx > maxX) maxX = vx
      if (vy < minY) minY = vy; if (vy > maxY) maxY = vy
      if (vz < minZ) minZ = vz; if (vz > maxZ) maxZ = vz
    }
  }
}

function clear() {
  head = 0; count = 0; totalPushed = 0
  peakX = 0; peakY = 0; peakZ = 0
  minX = 0; maxX = 0; minY = 0; maxY = 0; minZ = 0; maxZ = 0
  minMaxInitialized = false
  offsetXUs.value = 0
  offsetY.value = 0
}

function getLatest() {
  if (count === 0) return null
  const idx = (head + count - 1) % BUF_SIZE
  return { x: bufX[idx], y: bufY[idx], z: bufZ[idx] }
}

function getPeaks() { return { x: peakX, y: peakY, z: peakZ } }

function getMinMax() {
  return {
    min: { x: minX, y: minY, z: minZ },
    max: { x: maxX, y: maxY, z: maxZ }
  }
}

function getSampleRate() {
  if (count < 2) return 0
  const newest = bufT[(head + count - 1) % BUF_SIZE]
  const windowSize = Math.min(count, 100)
  const oldest = bufT[(head + count - windowSize + BUF_SIZE) % BUF_SIZE]
  let span = newest - oldest
  if (span <= 0) return 0
  
  // Detect unit: performance.now() is ms, backend GetTimestampUs is us.
  // Microsecond timestamps from C++ backend (GetTimestampUs) are >= 1,000,000.
  // Microsecond span for 100 samples at high rates (e.g. 10kHz) is >= 5,000us.
  let spanSec = span / 1000000 
  if (newest < 1000000 && span < 5000) {
    spanSec = span / 1000
  }
  return (windowSize - 1) / spanSec
}

function getCount() { return count }
function getTotalPushed() { return totalPushed }

defineExpose({ pushSamples, clear, getLatest, getPeaks, getMinMax, getSampleRate, getCount, getTotalPushed })

let rafId = 0
let ctx = null

let cachedColors = {
  bg: '#161b22',
  grid: 'rgba(128,128,128,0.2)',
  text: '#888',
  axes: ['#ef4444', '#22c55e', '#3b82f6'] // r, g, b
}

function updateCachedColors() {
  const target = canvasRef.value || document.body
  const style = getComputedStyle(target)
  const getVar = (name, fallback) => style.getPropertyValue(name).trim() || fallback
  cachedColors.grid = getVar('--cm-gyro-grid', getVar('--cs-border', 'rgba(128,128,128,0.2)'))
  cachedColors.text = getVar('--cm-gyro-grid-text', getVar('--cs-text-secondary', '#888'))
  cachedColors.axes = [
    getVar('--cm-gyro-axis-x', '#ef4444'),
    getVar('--cm-gyro-axis-y', '#22c55e'),
    getVar('--cm-gyro-axis-z', '#3b82f6'),
  ]
}

function draw() {
  rafId = requestAnimationFrame(draw)
  if (!ctx || !canvasRef.value) return

  const canvas = canvasRef.value
  const layoutW = canvas.clientWidth
  const layoutH = canvas.clientHeight
  if (layoutW <= 0 || layoutH <= 0) return

  const rect = canvas.getBoundingClientRect()
  if (rect.width === 0 || rect.height === 0) return

  const visualScale = rect.width / layoutW
  // 结合外层 CSS transform 缩放倍率计算有效 DPR，保持坐标轴边距与字号比例恒定且放大不糊。
  const dpr = Math.min(4, Math.max(1, (window.devicePixelRatio || 1) * visualScale))
  const targetW = Math.max(1, Math.round(layoutW * dpr))
  const targetH = Math.max(1, Math.round(layoutH * dpr))

  if (canvas.width !== targetW || canvas.height !== targetH) {
    canvas.width = targetW
    canvas.height = targetH
    updateCachedColors()
  }

  const w = canvas.width
  const h = canvas.height
  ctx.clearRect(0, 0, w, h)

  if (count < 2) return

  const paddingL = 60 * dpr
  const paddingR = 20 * dpr
  const paddingT = 20 * dpr
  const paddingB = 30 * dpr
  const chartW = w - paddingL - paddingR
  const chartH = h - paddingT - paddingB
  if (chartW <= 0 || chartH <= 0) return

  const lastIdx = (head + count - 1) % BUF_SIZE
  const baseNow = bufT[lastIdx]
  const windowUs = viewWindowUs.value
  const now = baseNow - offsetXUs.value

  // --- Auto Scale (Y-Axis) Optimization ---
  if (isAutoRange.value && count > 10) {
    let maxValInWindow = 0
    // Analyze samples in the current visible window (cap at 1000 for performance)
    const analyzeCnt = Math.min(count, 1000)
    for (let i = 0; i < analyzeCnt; i++) {
      const idx = (head + count - 1 - i + BUF_SIZE) % BUF_SIZE
      const t = bufT[idx]
      const diff = now - t
      if (diff < 0) continue
      if (diff > windowUs) break
      
      const val = Math.max(Math.abs(bufX[idx]), Math.abs(bufY[idx]), Math.abs(bufZ[idx]))
      if (val > maxValInWindow) maxValInWindow = val
    }

    // Use a minimum floor (10% of default range) to prevent zooming in on tiny noise
    const minScale = props.range * 0.1
    const targetRange = Math.max(minScale, maxValInWindow * 1.15)
    
    // Asymmetrical smoothing: fast expansion to catch peaks, slow shrinkage for stability
    const lerpFactor = targetRange > viewRange.value ? 0.15 : 0.02
    if (Math.abs(viewRange.value - targetRange) > 0.001) {
      viewRange.value += (targetRange - viewRange.value) * lerpFactor
    }
  }

  const vr = viewRange.value

  // --- Draw Grids and Labels ---
  ctx.strokeStyle = cachedColors.grid
  ctx.lineWidth = 1 * dpr
  ctx.setLineDash([5 * dpr, 5 * dpr])
  ctx.font = `${10 * dpr}px monospace`
  ctx.textAlign = 'right'
  ctx.fillStyle = cachedColors.text

  // Data Y-bounds
  const viewMaxY = offsetY.value + vr
  
  // Smart Y axis labels (3-5 steps horizontally)
  const ySteps = 4
  const stepRange = (vr * 2) / ySteps
  for (let i = 0; i <= ySteps; i++) {
    const val = viewMaxY - i * stepRange
    const y = paddingT + (i / ySteps) * chartH
    if (y >= paddingT && y <= paddingT + chartH) {
      ctx.beginPath()
      ctx.moveTo(paddingL, y)
      ctx.lineTo(w - paddingR, y)
      ctx.stroke()
      ctx.fillText(val.toFixed(2), paddingL - 8 * dpr, y + 4 * dpr)
    }
  }

  // Smart X axis labels (Time)
  const gridStep = windowUs / 4
  ctx.textAlign = 'center'
  const gridStart = Math.floor(now / gridStep) * gridStep
  for (let gt = gridStart; gt > now - windowUs; gt -= gridStep) {
    const gx = paddingL + chartW - ((now - gt) / windowUs) * chartW
    if (gx >= paddingL && gx <= paddingL + chartW) {
      ctx.beginPath()
      ctx.moveTo(gx, paddingT)
      ctx.lineTo(gx, h - paddingB)
      ctx.stroke()
      const timeInPast = (baseNow - gt) / 1000000 // In seconds
      ctx.fillText(`-${timeInPast.toFixed(2)}s`, gx, h - paddingB + 16 * dpr)
    }
  }

  ctx.setLineDash([])
  ctx.strokeStyle = cachedColors.grid
  ctx.strokeRect(paddingL, paddingT, chartW, chartH)

  // --- Draw Data ---
  const bufs = [bufX, bufY, bufZ]
  const timeZoom = (props.timeWindow * 1e6) / windowUs
  const dotSize = (baseDotSize.value + Math.log2(Math.max(1, timeZoom)) * 0.3) * dpr

  ctx.save()
  ctx.beginPath()
  ctx.rect(paddingL, paddingT, chartW, chartH)
  ctx.clip()

  for (let axis = 0; axis < 3; axis++) {
    const buf = bufs[axis]
    ctx.strokeStyle = cachedColors.axes[axis]
    ctx.fillStyle = cachedColors.axes[axis]
    ctx.lineWidth = 1.5 * dpr
    ctx.beginPath()
    
    let started = false

    for (let i = 0; i < count; i++) {
      const idx = (head + count - 1 - i + BUF_SIZE) % BUF_SIZE
      const t = bufT[idx]
      const diff = now - t
      if (diff < -windowUs * 0.1) continue
      if (diff > windowUs * 1.1) break // buffer margin for lines

      const val = buf[idx]
      const px = paddingL + chartW - (diff / windowUs) * chartW
      const py = paddingT + chartH/2 - ((val - offsetY.value) / vr) * (chartH / 2)

      if (!started) {
        ctx.moveTo(px, py)
        started = true
      } else {
        ctx.lineTo(px, py)
      }
      
      // Opt: draw dots
      if (diff >= 0 && diff <= windowUs) {
         ctx.fillRect(px - dotSize/2, py - dotSize/2, dotSize, dotSize)
      }
    }
    ctx.stroke()
  }
  ctx.restore()

  if (hoverPoint.value) {
    const hx = hoverPoint.value.px * dpr
    ctx.beginPath()
    ctx.strokeStyle = cachedColors.text
    ctx.lineWidth = 1 * dpr
    ctx.setLineDash([4 * dpr, 4 * dpr])
    ctx.moveTo(hx, paddingT)
    ctx.lineTo(hx, paddingT + chartH)
    ctx.stroke()
    ctx.setLineDash([])
    
    for (let i = 0; i < 3; i++) {
      const val = hoverPoint.value.info[i].val
      const hy = paddingT + chartH/2 - ((val - offsetY.value) / vr) * (chartH / 2)
      ctx.fillStyle = cachedColors.axes[i]
      ctx.beginPath()
      ctx.arc(hx, hy, 4 * dpr, 0, Math.PI * 2)
      ctx.fill()
      ctx.strokeStyle = '#fff'
      ctx.lineWidth = 1.5 * dpr
      ctx.stroke()
    }
  }
}

onMounted(() => {
  if (canvasRef.value) ctx = canvasRef.value.getContext('2d')
  updateCachedColors()
  rafId = requestAnimationFrame(draw)
})

onUnmounted(() => {
  if (rafId) cancelAnimationFrame(rafId)
})
</script>

<style scoped>
.cs-mono {
  font-family: 'JetBrains Mono', 'Fira Code', monospace;
}
</style>
