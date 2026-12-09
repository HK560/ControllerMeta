<template>
  <div
    data-trigger-inspection-panel
    class="flex h-full min-h-0 flex-col gap-3 select-none"
  >
    <!-- Top Control Bar -->
    <div class="flex shrink-0 flex-wrap items-center justify-between gap-3 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/65 px-3.5 py-2.5">
      <!-- Recording Status -->
      <div data-trigger-inspection-status class="flex items-center gap-2">
        <span class="relative flex h-2 w-2">
          <span
            v-if="triggerInspectionActive"
            class="animate-ping absolute inline-flex h-full w-full rounded-full bg-(--cs-accent-red) opacity-75"
          />
          <span
            class="relative inline-flex h-2 w-2 rounded-full"
            :class="triggerInspectionActive ? 'bg-(--cs-accent-red)' : 'bg-(--cs-text-secondary)'"
          />
        </span>
        <span
          class="text-xs font-bold uppercase tracking-tighter"
          :class="triggerInspectionActive ? 'text-(--cs-accent-red)' : 'text-(--cs-text-secondary)'"
        >
          {{ triggerInspectionActive ? $t('trigger_inspection.status_recording') : $t('trigger_inspection.status_paused') }}
        </span>
        <!-- 采样率对照：让欠采样（推送间隔 8ms vs 设备 1000Hz）肉眼可见，而不是显示成“扳机缺档” -->
        <span
          data-trigger-inspection-sampling
          class="cs-mono text-[10px] text-(--cs-text-secondary)"
        >
          {{ isSteamInputSource
            ? $t('trigger_inspection.sampling_summary_steam', { sample: triggerInspectionSampleRate })
            : $t('trigger_inspection.sampling_summary', { sample: triggerInspectionSampleRate, device: deviceReportRate }) }}
        </span>
      </div>

      <!-- Actions: Start/Stop & Reset -->
      <div class="flex items-center gap-2">
        <button
          data-gp-focusable
          data-trigger-inspection-toggle
          type="button"
          class="inline-flex h-8 items-center gap-1.5 rounded-lg px-3.5 text-xs font-bold uppercase tracking-wider text-white transition-all cursor-pointer"
          :class="triggerInspectionActive
            ? 'bg-(--cs-accent-orange) hover:opacity-90 shadow-sm'
            : 'bg-(--cs-accent-blue) hover:opacity-90 shadow-sm'"
          @click="toggleInspection"
        >
          <Pause v-if="triggerInspectionActive" class="size-3.5 fill-current" />
          <Play v-else class="size-3.5 fill-current" />
          <span>
            {{ triggerInspectionActive ? $t('trigger_inspection.stop') : $t('trigger_inspection.start') }}
          </span>
        </button>

        <button
          data-gp-focusable
          data-trigger-inspection-reset
          type="button"
          class="inline-flex h-8 items-center gap-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) px-3 text-xs font-bold uppercase tracking-wider text-(--cs-text-primary) transition-colors hover:border-(--cs-accent-blue)/50 hover:bg-(--cs-bg-card-hover) cursor-pointer"
          @click="handleReset"
        >
          <RotateCcw class="size-3.5" />
          <span>{{ $t('common.reset') }}</span>
        </button>
      </div>
    </div>

    <!-- Sampling Honesty & Digital-Trigger Notices -->
    <div
      v-if="isDigitalTrigger || isSteamInputSource || triggerAssisted || isCombinedAxisHid || undersampled || droppedSamples > 0"
      class="shrink-0 space-y-1 px-1"
    >
      <p
        v-if="isDigitalTrigger"
        data-trigger-inspection-digital-notice
        class="text-[11px] leading-relaxed text-(--cs-text-secondary)"
      >
        {{ $t('trigger_inspection.digital_trigger_notice') }}
      </p>
      <p
        v-if="isSteamInputSource"
        data-trigger-inspection-steam-notice
        class="text-[11px] leading-relaxed text-(--cs-accent-orange)"
      >
        {{ $t('trigger_inspection.steam_snapshot_notice') }}
      </p>
      <p
        v-if="triggerAssisted"
        data-trigger-inspection-assisted-notice
        class="text-[11px] leading-relaxed text-(--cs-text-secondary)"
      >
        {{ $t('trigger_inspection.assisted_notice') }}
      </p>
      <p
        v-if="isCombinedAxisHid"
        data-trigger-inspection-combined-notice
        class="text-[11px] leading-relaxed text-(--cs-accent-orange)"
      >
        {{ $t('trigger_inspection.combined_axis_notice') }}
      </p>
      <p
        v-if="undersampled"
        data-trigger-inspection-undersample-notice
        class="text-[11px] leading-relaxed text-(--cs-accent-orange)"
      >
        {{ $t('trigger_inspection.undersampled_notice') }}
      </p>
      <p
        v-if="droppedSamples > 0"
        data-trigger-inspection-dropped-notice
        class="text-[11px] leading-relaxed text-(--cs-accent-orange)"
      >
        {{ $t('trigger_inspection.dropped_notice', { count: droppedSamples }) }}
      </p>
    </div>

    <!-- Dual 256-Slot Circular Gauges -->
    <div class="grid min-h-0 flex-1 grid-cols-1 gap-3 md:grid-cols-2">
      <div
        v-for="gauge in gauges"
        :key="gauge.side"
        :data-trigger-gauge="gauge.side"
        class="relative flex min-h-0 flex-col justify-between rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/65 p-3.5 overflow-hidden"
      >
        <!-- Gauge Header: 手柄按键标签 + 侧别，Nintendo 布局显示 ZL / ZR -->
        <div class="flex items-center gap-2 shrink-0">
          <span
            class="cs-mono rounded bg-(--cs-bg-card) px-1.5 py-0.5 text-[10px] font-bold tracking-wider text-(--cs-text-secondary)"
          >
            {{ gauge.shortLabel }}
          </span>
          <span class="text-xs font-bold uppercase tracking-wider text-(--cs-text-primary)">
            {{ gauge.title }}
          </span>
        </div>

        <!-- Circular 256-Segment Ring SVG -->
        <div class="relative flex flex-1 min-h-[250px] items-center justify-center">
          <svg
            :ref="(el) => setSvgRef(gauge.side, el as SVGSVGElement | null)"
            viewBox="-195 -195 390 390"
            class="h-full max-h-[400px] w-full max-w-[400px] overflow-visible select-none"
            @mousemove="onSvgMouseMove(gauge.side, $event)"
            @mouseleave="onSvgMouseLeave(gauge.side)"
          >
            <defs>
              <mask
                :id="gauge.maskId"
                maskUnits="userSpaceOnUse"
                x="-195"
                y="-195"
                width="390"
                height="390"
              >
                <circle
                  cx="0"
                  cy="0"
                  :r="ARC_RADIUS"
                  fill="none"
                  stroke="#ffffff"
                  :stroke-width="ARC_WIDTH + 2"
                  :stroke-dasharray="gauge.arcDash"
                  transform="rotate(-90)"
                />
              </mask>
            </defs>

            <!-- Outer & Inner Structural Reference Rings -->
            <circle
              cx="0"
              cy="0"
              :r="OUTER_FRAME_R"
              fill="none"
              stroke="var(--cs-viz-stroke)"
              stroke-width="1"
              opacity="0.7"
            />
            <circle
              cx="0"
              cy="0"
              :r="INNER_FRAME_R"
              fill="none"
              stroke="var(--cs-viz-stroke)"
              stroke-width="1"
              opacity="0.7"
            />

            <!-- Outer Progress Arc: 0 -> current value, hue follows the 0-255 ramp -->
            <g :mask="gauge.maskUrl" class="pointer-events-none">
              <path
                v-for="segment in arcBand"
                :key="segment.index"
                :d="segment.path"
                fill="none"
                :stroke="segment.color"
                :stroke-width="ARC_WIDTH"
                stroke-linecap="butt"
              />
            </g>

            <!-- Scale Labels (0, 32, 64, 96, 128, 160, 192, 224) -->
            <g class="pointer-events-none">
              <text
                v-for="tick in scaleLabels"
                :key="tick.value"
                :x="tick.x"
                :y="tick.y"
                text-anchor="middle"
                dominant-baseline="central"
                class="cs-mono text-[11px] font-semibold fill-(--cs-viz-text-muted)"
              >
                {{ tick.value }}
              </text>
            </g>

            <!-- 256 Radial Slots -->
            <g>
              <line
                v-for="slot in slotGeometries"
                :key="slot.index"
                :x1="slot.index === gauge.currentValue || slot.index === gauge.hoveredSlot ? slot.x1Active : slot.x1"
                :y1="slot.index === gauge.currentValue || slot.index === gauge.hoveredSlot ? slot.y1Active : slot.y1"
                :x2="slot.index === gauge.currentValue || slot.index === gauge.hoveredSlot ? slot.x2Active : slot.x2"
                :y2="slot.index === gauge.currentValue || slot.index === gauge.hoveredSlot ? slot.y2Active : slot.y2"
                :stroke="resolveSlotStroke(gauge, slot.index)"
                :stroke-width="resolveSlotStrokeWidth(gauge, slot.index)"
                stroke-linecap="butt"
              />
            </g>

            <!-- Arc Tip Marker: 当前值的刻度线向外延伸，直接连到外圈圆弧的端点圆点 -->
            <line
              :x1="gauge.spokeX1"
              :y1="gauge.spokeY1"
              :x2="gauge.spokeX2"
              :y2="gauge.spokeY2"
              :stroke="gauge.liveColor"
              stroke-width="3.2"
              stroke-linecap="butt"
              class="pointer-events-none"
            />
            <circle
              :cx="gauge.arcTipX"
              :cy="gauge.arcTipY"
              r="3.4"
              :fill="gauge.liveColor"
              class="pointer-events-none"
            />

            <!-- Center Readout Area -->
            <g class="pointer-events-none">
              <text
                x="0"
                y="-52"
                text-anchor="middle"
                class="text-[12px] font-semibold tracking-widest fill-(--cs-text-secondary)"
              >
                {{ $t('trigger_inspection.current_input_label') }}
              </text>

              <text
                x="0"
                y="6"
                text-anchor="middle"
                dominant-baseline="central"
                class="cs-mono text-[64px] font-bold tracking-tight fill-(--cs-text-primary)"
              >
                {{ gauge.currentValue }}
              </text>

              <!-- Range Percentage -->
              <text
                x="0"
                y="54"
                text-anchor="middle"
                class="cs-mono text-[14px] font-bold"
                :fill="gauge.liveColor"
              >
                ● {{ gauge.rangePercent }}%
              </text>
            </g>
          </svg>

          <!-- Floating Hover Tooltip Card (Styled per reference image & ControllerMeta tokens) -->
          <div
            v-if="gauge.hoveredSlot !== null && gauge.hoverTooltip"
            data-trigger-slot-tooltip
            class="pointer-events-none absolute z-20 min-w-[148px] rounded-lg border px-3 py-2 shadow-xl backdrop-blur-md transition-opacity duration-75"
            :style="gauge.hoverTooltip.style"
          >
            <div class="flex items-baseline justify-between gap-4">
              <span class="text-[11px] font-medium text-(--cs-text-secondary)">
                {{ $t('trigger_inspection.slot_index') }}
              </span>
              <span class="cs-mono text-base font-bold text-(--cs-text-primary)">
                {{ gauge.hoveredSlot }}
              </span>
            </div>
            <div
              class="mt-1 flex items-center gap-1.5 text-[11px] font-semibold"
              :style="{ color: gauge.hoverTooltip.statusColor }"
            >
              <span
                class="inline-block h-1.5 w-1.5 rounded-full"
                :style="{ backgroundColor: gauge.hoverTooltip.statusColor }"
              />
              <span>{{ gauge.hoverTooltip.statusText }}</span>
            </div>
            <div
              v-if="gauge.hoverTooltip.hitCount > 0"
              class="mt-1 border-t border-(--cs-border)/60 pt-1 flex items-center justify-between text-[10px] cs-mono text-(--cs-text-secondary)"
            >
              <span>{{ $t('trigger_inspection.hit_count') }}</span>
              <span class="font-bold text-(--cs-text-primary)">{{ gauge.hoverTooltip.hitCount }}</span>
            </div>
          </div>
        </div>

        <!-- Bottom Summary: input share (captured slots) + captured input count -->
        <div
          class="mt-2 grid shrink-0 grid-cols-2 divide-x divide-(--cs-border)/60 border-t border-(--cs-border)/60 pt-2.5"
        >
          <div class="pr-3">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ $t('trigger_inspection.unique_values') }}
            </div>
            <div class="mt-1 cs-mono text-lg font-black leading-none text-(--cs-accent-green)">
              {{ gauge.uniqueCount }}/{{ TRIGGER_SLOT_COUNT }}
            </div>
          </div>

          <div class="pl-3">
            <div class="text-[10px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ $t('trigger_inspection.captured_inputs') }}
            </div>
            <div class="mt-1 text-lg font-black leading-none cs-mono text-(--cs-accent-blue)">
              {{ gauge.totalSamples.toLocaleString() }}
            </div>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref, type CSSProperties } from 'vue'
import { useI18n } from 'vue-i18n'
import { Pause, Play, RotateCcw } from 'lucide-vue-next'
import {
  resetTriggerInspectionStats,
  setTriggerInspectionActive,
  triggerInspectionActive,
  triggerInspectionDroppedSamples,
  triggerInspectionLeftHitCounts,
  triggerInspectionLeftSummary,
  triggerInspectionRightHitCounts,
  triggerInspectionRightSummary,
  triggerInspectionSampleRate,
  triggerInspectionTick,
} from '../composables/useTriggerInspection'
import { state } from '../composables/useAppState'
import { getTriggerToken, resolveControllerLayout } from '../utils/buttonPresentation'
import {
  TRIGGER_SCALE_TICKS,
  TRIGGER_SLOT_COUNT,
  buildTriggerArcBand,
  clampTriggerSlotIndex,
  getTriggerArcSweepRatio,
  getTriggerRangePercentage,
  getTriggerSlotAngleDeg,
  getTriggerSlotColor,
  polarFromTopClockwise,
  resolveTriggerSlotFromOffset,
} from '../utils/triggerInspection'

const { t } = useI18n()

// ─── Ring Geometry Constants ─────────────────────────────────────────────────
const INNER_FRAME_R = 123
const INNER_TICK_R = 127
const OUTER_TICK_R = 148
const INNER_ACTIVE_R = 125
const OUTER_ACTIVE_R = 152
const OUTER_FRAME_R = 152
/** 外圈累计进度条半径与宽度（紧贴刻度环外沿，保证与当前刻度同轴对齐） */
const ARC_RADIUS = 157
const ARC_WIDTH = 5
const ARC_SEGMENT_COUNT = 64
const ARC_CIRCUMFERENCE = 2 * Math.PI * ARC_RADIUS
const SCALE_LABEL_R = 170

interface SlotGeometry {
  index: number
  x1: number
  y1: number
  x2: number
  y2: number
  x1Active: number
  y1Active: number
  x2Active: number
  y2Active: number
}

const slotGeometries: readonly SlotGeometry[] = Array.from({ length: TRIGGER_SLOT_COUNT }, (_, index) => {
  const angleDeg = getTriggerSlotAngleDeg(index)
  const p1 = polarFromTopClockwise(0, 0, INNER_TICK_R, angleDeg)
  const p2 = polarFromTopClockwise(0, 0, OUTER_TICK_R, angleDeg)
  const p1Active = polarFromTopClockwise(0, 0, INNER_ACTIVE_R, angleDeg)
  const p2Active = polarFromTopClockwise(0, 0, OUTER_ACTIVE_R, angleDeg)

  return {
    index,
    x1: p1.x,
    y1: p1.y,
    x2: p2.x,
    y2: p2.y,
    x1Active: p1Active.x,
    y1Active: p1Active.y,
    x2Active: p2Active.x,
    y2Active: p2Active.y,
  }
})

// 外圈进度条的渐变分段只随主题变化，不随实时数值重建，避免每帧重算 64 段路径
const arcBand = computed(() => (
  buildTriggerArcBand(ARC_RADIUS, ARC_SEGMENT_COUNT).map(segment => ({
    ...segment,
    color: getTriggerSlotColor(segment.slot, 'current', isLightTheme.value),
  }))
))

const scaleLabels = TRIGGER_SCALE_TICKS.map((value) => {
  const angleDeg = getTriggerSlotAngleDeg(value)
  const pos = polarFromTopClockwise(0, 0, SCALE_LABEL_R, angleDeg)
  return {
    value,
    x: pos.x,
    y: pos.y,
  }
})

// ─── Component State ─────────────────────────────────────────────────────────
const hoveredSlotLeft = ref<number | null>(null)
const hoveredSlotRight = ref<number | null>(null)
const isLightTheme = ref(false)

const svgRefs: Record<'left' | 'right', SVGSVGElement | null> = {
  left: null,
  right: null,
}

function setSvgRef(side: 'left' | 'right', el: SVGSVGElement | null) {
  svgRefs[side] = el
}

function syncThemeMode() {
  if (typeof document === 'undefined') return
  isLightTheme.value = document.documentElement.getAttribute('data-theme') === 'light'
}

let themeObserver: MutationObserver | null = null

onMounted(() => {
  syncThemeMode()
  if (typeof document !== 'undefined') {
    themeObserver = new MutationObserver(syncThemeMode)
    themeObserver.observe(document.documentElement, {
      attributes: true,
      attributeFilter: ['data-theme', 'class'],
    })
  }
  // 记录本身是全局的（仪表盘"唯一值"与本面板共用同一份命中表），打开窗口不清零、
  // 也不改变记录状态；需要从零开始时用面板上的"重置"按钮。
})

onUnmounted(() => {
  themeObserver?.disconnect()
  // 关闭窗口只停本视图的悬停状态，不停记录：否则仪表盘与本面板的统计窗口会分叉。
  hoveredSlotLeft.value = null
  hoveredSlotRight.value = null
})

function toggleInspection() {
  setTriggerInspectionActive(!triggerInspectionActive.value)
}

function handleReset() {
  resetTriggerInspectionStats()
}

function onSvgMouseMove(side: 'left' | 'right', event: MouseEvent) {
  const svg = svgRefs[side]
  if (!svg) return
  const rect = svg.getBoundingClientRect()
  if (rect.width <= 0 || rect.height <= 0) return

  const cx = rect.left + rect.width / 2
  const cy = rect.top + rect.height / 2
  const dx = event.clientX - cx
  const dy = event.clientY - cy

  // Normalize distance to viewBox radius (390x390 -> 195 half-size)
  const scale = 390 / Math.min(rect.width, rect.height)
  const distViewBox = Math.hypot(dx, dy) * scale

  // Only activate slot hover when pointer is near the ring band (radius 95..185)
  if (distViewBox < 92 || distViewBox > 186) {
    if (side === 'left') hoveredSlotLeft.value = null
    else hoveredSlotRight.value = null
    return
  }

  const slot = resolveTriggerSlotFromOffset(dx, dy)
  if (side === 'left') hoveredSlotLeft.value = slot
  else hoveredSlotRight.value = slot
}

function onSvgMouseLeave(side: 'left' | 'right') {
  if (side === 'left') hoveredSlotLeft.value = null
  else hoveredSlotRight.value = null
}

interface GaugeRenderModel {
  side: 'left' | 'right'
  shortLabel: string
  title: string
  currentValue: number
  rangePercent: string
  liveColor: string
  hitCounts: Uint32Array
  uniqueCount: number
  totalSamples: number
  /** 外圈进度条遮罩的 id 与引用 */
  maskId: string
  maskUrl: string
  /** 外圈进度条已填充的 dasharray（0 -> 当前值） */
  arcDash: string
  arcTipX: number
  arcTipY: number
  /** 当前值刻度线向外的连接段，把刻度与外圈端点圆点连起来 */
  spokeX1: number
  spokeY1: number
  spokeX2: number
  spokeY2: number
  hoveredSlot: number | null
  hoverTooltip: {
    hitCount: number
    statusText: string
    statusColor: string
    style: CSSProperties
  } | null
}

function buildArcGeometry(side: 'left' | 'right', currentValue: number) {
  const sweepAngle = getTriggerArcSweepRatio(currentValue) * 360
  const litLength = (sweepAngle / 360) * ARC_CIRCUMFERENCE
  const tip = polarFromTopClockwise(0, 0, ARC_RADIUS, sweepAngle)
  // 连接段起点取外框圆，终点取圆点圆心，保证刻度线与圆点视觉上连成一条
  const spokeStart = polarFromTopClockwise(0, 0, OUTER_FRAME_R, sweepAngle)
  return {
    maskId: `trigger-arc-mask-${side}`,
    maskUrl: `url(#trigger-arc-mask-${side})`,
    arcDash: `${litLength.toFixed(2)} ${ARC_CIRCUMFERENCE.toFixed(2)}`,
    arcTipX: Number(tip.x.toFixed(2)),
    arcTipY: Number(tip.y.toFixed(2)),
    spokeX1: Number(spokeStart.x.toFixed(2)),
    spokeY1: Number(spokeStart.y.toFixed(2)),
    spokeX2: Number(tip.x.toFixed(2)),
    spokeY2: Number(tip.y.toFixed(2)),
  }
}

function buildHoverTooltip(
  hoveredSlot: number | null,
  currentValue: number,
  hitCounts: Uint32Array,
): GaugeRenderModel['hoverTooltip'] {
  if (hoveredSlot === null) return null
  const hitCount = hitCounts[hoveredSlot] ?? 0
  const isCurrent = hoveredSlot === currentValue
  const hasInput = hitCount > 0 || isCurrent
  const slotColor = getTriggerSlotColor(hoveredSlot, 'current', isLightTheme.value)

  let statusText: string
  if (isCurrent && hasInput) {
    statusText = `${t('trigger_inspection.tooltip_has_input')} · ${t('trigger_inspection.tooltip_current_value')}`
  } else if (hasInput) {
    statusText = `${t('trigger_inspection.tooltip_has_input')} · ${t('trigger_inspection.tooltip_triggered')}`
  } else {
    statusText = `${t('trigger_inspection.tooltip_no_input')} · ${t('trigger_inspection.tooltip_untriggered')}`
  }

  const statusColor = hasInput ? slotColor : 'var(--cs-text-secondary)'

  // Position tooltip cleanly in the corner nearest to the hovered slot
  const angle = getTriggerSlotAngleDeg(hoveredSlot)
  const isRightHalf = angle <= 180
  const isBottomHalf = angle >= 90 && angle <= 270

  const style: CSSProperties = {
    backgroundColor: 'var(--cs-bg-tooltip)',
    borderColor: hasInput
      ? `color-mix(in srgb, ${slotColor} 50%, var(--cs-border))`
      : 'var(--cs-border)',
    ...(isRightHalf ? { right: '10px' } : { left: '10px' }),
    ...(isBottomHalf ? { bottom: '10px' } : { top: '10px' }),
  }

  return {
    hitCount,
    statusText,
    statusColor,
    style,
  }
}

// Nintendo 原生手柄的 ZL / ZR 是数字开关，不存在线性行程；这里只做界面提示。
// 精确判据应来自后端能力位，当前用统一的布局解析结果作为唯一可用信号。
const controllerLayout = computed(() => resolveControllerLayout(
  state.layoutType,
  state.profileName,
  state.deviceName,
))
const isDigitalTrigger = computed(() => controllerLayout.value === 'nintendo')
const deviceReportRate = computed(() => Math.round(state.reportRate || 0))
const droppedSamples = computed(() => triggerInspectionDroppedSamples.value)
// Steam Input 只有动作快照，没有逐报文数据：采样率上限由 Steam 决定，与推送频率无关，
// 且它的 reportRate 统计的是"任意状态变化"（含摇杆噪声），不能拿来和触发采样率比较。
const isSteamInputSource = computed(() => state.dataSource === 'steaminput')
// 补强路径：Auto 模式下 Xbox 设备的扳机直接使用 XInput / GameInput 数据
const triggerAssisted = computed(() => state.triggerAssisted === true)
// 单独 HID 数据源下的合轴提示：未走补强，且设备物理存在合轴（LT/RT 互相抵消）
const isCombinedAxisHid = computed(() => (
  !triggerAssisted.value &&
  state.triggerCombinedAxis === true
))
// 采样率明显低于设备回报率时说明推送包之间丢了中间值，提示用户改用更快的推送间隔。
// 补强路径（XInput 快照）与 Steam 快照的采样率本来就等于推送频率，给出该提示是误导。
const undersampled = computed(() => (
  !isSteamInputSource.value &&
  !triggerAssisted.value &&
  deviceReportRate.value > 0 &&
  triggerInspectionSampleRate.value > 0 &&
  deviceReportRate.value > triggerInspectionSampleRate.value * 1.5
))

const gauges = computed<readonly GaugeRenderModel[]>(() => {
  // Touch reactive tick so Uint32Array mutations trigger recomputation
  void triggerInspectionTick.value
  const leftSummary = triggerInspectionLeftSummary.value
  const rightSummary = triggerInspectionRightSummary.value

  const leftShort = getTriggerToken('left', controllerLayout.value).label
  const rightShort = getTriggerToken('right', controllerLayout.value).label

  const curL = clampTriggerSlotIndex(state.triggerL)
  const curR = clampTriggerSlotIndex(state.triggerR)

  const liveColorL = getTriggerSlotColor(curL, 'current', isLightTheme.value)
  const liveColorR = getTriggerSlotColor(curR, 'current', isLightTheme.value)

  return [
    {
      side: 'left',
      shortLabel: leftShort,
      title: t('trigger_inspection.left_trigger_title'),
      currentValue: curL,
      rangePercent: getTriggerRangePercentage(curL).toFixed(1),
      liveColor: liveColorL,
      hitCounts: triggerInspectionLeftHitCounts,
      uniqueCount: leftSummary.unique,
      totalSamples: leftSummary.total,
      ...buildArcGeometry('left', curL),
      hoveredSlot: hoveredSlotLeft.value,
      hoverTooltip: buildHoverTooltip(hoveredSlotLeft.value, curL, triggerInspectionLeftHitCounts),
    },
    {
      side: 'right',
      shortLabel: rightShort,
      title: t('trigger_inspection.right_trigger_title'),
      currentValue: curR,
      rangePercent: getTriggerRangePercentage(curR).toFixed(1),
      liveColor: liveColorR,
      hitCounts: triggerInspectionRightHitCounts,
      uniqueCount: rightSummary.unique,
      totalSamples: rightSummary.total,
      ...buildArcGeometry('right', curR),
      hoveredSlot: hoveredSlotRight.value,
      hoverTooltip: buildHoverTooltip(hoveredSlotRight.value, curR, triggerInspectionRightHitCounts),
    },
  ]
})

function resolveSlotStroke(gauge: GaugeRenderModel, slotIndex: number): string {
  const isCurrent = slotIndex === gauge.currentValue
  const isHovered = slotIndex === gauge.hoveredSlot
  const isHit = (gauge.hitCounts[slotIndex] ?? 0) > 0

  if (isCurrent || isHovered) {
    return getTriggerSlotColor(slotIndex, 'current', isLightTheme.value)
  }
  // 累积显示：只要该分度值被触发过就保持点亮
  if (isHit) {
    return getTriggerSlotColor(slotIndex, 'hit', isLightTheme.value)
  }
  return getTriggerSlotColor(slotIndex, 'idle', isLightTheme.value)
}

function resolveSlotStrokeWidth(gauge: GaugeRenderModel, slotIndex: number): number {
  const isCurrent = slotIndex === gauge.currentValue
  const isHovered = slotIndex === gauge.hoveredSlot
  if (isCurrent || isHovered) return 3.2
  const isHit = (gauge.hitCounts[slotIndex] ?? 0) > 0
  if (isHit) return 2.1
  return 1.65
}
</script>
