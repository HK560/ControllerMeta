<template>
  <!-- 直播用摇杆步进值分布统计覆盖层：去面板化极简 HUD 进度条设计 -->
  <OverlayScaleStage :base-width="stageSize.width" :base-height="stageSize.height">
    <div
      class="cm-overlay cm-overlay--stick-step stick-step-root"
      :class="{
        'is-transparent': options.transparentBg,
        'is-holding': snapshot.isHolding,
      }"
      :data-stick="options.stick"
      :data-axis="options.axis"
      :data-top="options.topCount"
      :data-source="snapshot.activeSource"
    >
      <!-- 极简顶部栏（可通过 ?header=0 隐藏） -->
      <header v-if="options.showHeader" class="cm-stick-step-header stick-step-header">
        <div class="stick-step-header-left">
          <span class="cm-stick-step-badge stick-step-badge cs-mono">
            {{ stickAxisBadge }}
          </span>
          <span class="stick-step-title-sep">·</span>
          <span class="cm-stick-step-title stick-step-title">
            {{ t('overlay.stick_step_title') }}
          </span>
        </div>

        <div class="stick-step-header-right cs-mono">
          <span v-if="snapshot.isHolding" class="cm-stick-step-hold-tag stick-step-hold-tag">
            HOLD
          </span>
          <template v-if="options.showUnique && snapshot.totalCount > 0">
            <span class="cm-stick-step-unique stick-step-unique">
              {{ t('overlay.stick_step_types', { count: snapshot.uniqueStepCount }) }}
            </span>
            <span class="stick-step-header-sep">·</span>
          </template>
          <span class="cm-stick-step-chip stick-step-chip">{{ windowLabel }}</span>
        </div>
      </header>

      <!-- 可选 100% 堆叠占比带（默认隐藏，可通过 ?bar=1 开启） -->
      <div
        v-if="options.showRibbon"
        class="cm-stick-step-ribbon stick-step-ribbon"
        role="img"
        :aria-label="t('overlay.stick_step_title')"
      >
        <template v-if="snapshot.totalCount > 0">
          <div
            v-for="bucket in snapshot.topBuckets"
            :key="`seg-${snapshot.activeSource}-${bucket.step}`"
            class="cm-stick-step-ribbon-seg stick-step-ribbon-seg"
            :class="`is-rank-${bucket.rank}`"
            :style="{ width: `${Math.max(bucket.ratio * 100, 1.5)}%` }"
          />
          <div
            v-if="snapshot.otherCount > 0"
            class="cm-stick-step-ribbon-seg stick-step-ribbon-seg is-other"
            :style="{ width: `${Math.max(snapshot.otherRatio * 100, 1.5)}%` }"
          />
        </template>
      </div>

      <!-- 主体：无嵌套边框的极简水平占比条列表 -->
      <div class="cm-stick-step-list stick-step-list">
        <template v-if="snapshot.totalCount > 0">
          <div
            v-for="slot in displaySlots"
            :key="`slot-${slot.rank}`"
            class="cm-stick-step-row stick-step-row"
            :class="[
              slot.bucket ? `is-rank-${slot.rank} is-filled` : 'is-placeholder',
              slot.rank === 1 && slot.bucket ? 'is-primary' : '',
            ]"
            :data-rank="slot.rank"
          >
            <template v-if="slot.bucket">
              <div class="stick-step-row-top">
                <div class="stick-step-row-left">
                  <span class="cm-stick-step-value stick-step-value cs-mono">
                    {{ slot.bucket.stepLabel }}
                  </span>
                  <span
                    v-if="options.showBits && slot.bucket.bitDepth !== null"
                    class="cm-stick-step-bits stick-step-bits cs-mono"
                  >
                    {{ slot.bucket.bitDepthLabel }}
                  </span>
                </div>

                <div class="stick-step-row-right">
                  <span
                    v-if="options.showCount"
                    class="cm-stick-step-count stick-step-count cs-mono"
                  >
                    {{ slot.bucket.count }}
                  </span>
                  <span class="cm-stick-step-pct stick-step-pct cs-mono">
                    {{ slot.bucket.percentLabel }}
                  </span>
                </div>
              </div>

              <!-- 纤细水平进度条 -->
              <div class="cm-stick-step-track stick-step-track">
                <div
                  class="cm-stick-step-bar stick-step-bar"
                  :style="{ width: `${Math.max(slot.bucket.ratio * 100, 2)}%` }"
                />
              </div>
            </template>

            <template v-else>
              <div class="stick-step-row-top is-empty-slot">
                <span class="stick-step-empty-dash cs-mono">--</span>
              </div>
              <div class="cm-stick-step-track stick-step-track" />
            </template>
          </div>
        </template>

        <!-- 无数据等待状态 -->
        <div v-else class="cm-stick-step-empty stick-step-empty">
          <span class="stick-step-empty-text">
            {{ t('overlay.stick_step_waiting') }}
          </span>
        </div>
      </div>

      <!-- 可选底部摘要栏（默认隐藏，通过 ?footer=1 开启） -->
      <footer v-if="options.showFooter" class="cm-stick-step-footer stick-step-footer">
        <div class="stick-step-footer-left">
          <template v-if="snapshot.totalCount === 0">
            <span class="stick-step-footer-muted">
              {{ t('overlay.stick_step_window_label', { sec: windowLabel }) }}
            </span>
          </template>
          <template v-else-if="snapshot.otherCount > 0">
            <span class="stick-step-other-dot" />
            <span class="stick-step-footer-label">
              {{ t('overlay.stick_step_other') }}
            </span>
            <span class="stick-step-footer-value cs-mono">{{ otherPercentLabel }}</span>
          </template>
          <template v-else>
            <span class="stick-step-clean-dot" />
            <span class="stick-step-footer-muted">
              {{ t('overlay.stick_step_unique_total', { count: snapshot.uniqueStepCount }) }}
            </span>
          </template>
        </div>

        <div class="stick-step-footer-right cs-mono">
          <template v-if="snapshot.totalCount > 0">
            <span class="stick-step-footer-muted">MIN</span>
            <span class="stick-step-footer-value">{{ minStepLabel }}</span>
            <template v-if="options.showBits && snapshot.effectiveBitDepth !== null">
              <span class="stick-step-footer-sep">·</span>
              <span class="stick-step-footer-muted">EFF</span>
              <span class="stick-step-footer-value">{{ effectiveBitDepthLabel }}</span>
            </template>
          </template>
          <template v-else>
            <span class="stick-step-footer-muted stick-step-footer-sans">{{ t('overlay.stick_step_idle') }}</span>
          </template>
        </div>
      </footer>
    </div>
  </OverlayScaleStage>
</template>

<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, shallowRef, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import OverlayScaleStage from '../components/OverlayScaleStage.vue'
import { state } from '../composables/useAppState'
import type { StickPoint } from '../types/ipc'
import { resolveOverlayStageSize } from '../utils/overlayStage'
import {
  findDebugAxisForResolutionAxis,
  getRawValueCountForDebugAxis,
  type ResolutionAxisId,
} from '../utils/resolutionAxisRaw'
import {
  StickStepWindowTracker,
  createEmptyStickStepSnapshot,
  formatStickStepBadge,
  formatStickStepBitDepth,
  formatStickStepPercent,
  formatStickStepValue,
  formatStickStepWindowLabel,
  resolveStickStepOverlayOptions,
  type StickStepWindowSnapshot,
} from '../utils/stickStepOverlay'

const props = withDefaults(defineProps<{
  leftStickBatch?: StickPoint[]
  rightStickBatch?: StickPoint[]
  resetSignal?: number
}>(), {
  leftStickBatch: () => [],
  rightStickBatch: () => [],
  resetSignal: 0,
})

const { t } = useI18n()

const options = resolveStickStepOverlayOptions(window.location.href)
const stageSize = resolveOverlayStageSize('stick-step')

const stickAxisBadge = formatStickStepBadge(options.stick, options.axis)
const windowLabel = formatStickStepWindowLabel(options.timeWindowSec)

const tracker = new StickStepWindowTracker(options)
const snapshot = shallowRef<StickStepWindowSnapshot>(
  createEmptyStickStepSnapshot(options.source === 'norm' ? 'norm' : 'raw'),
)

const xResolutionAxisId: ResolutionAxisId = options.stick === 'right' ? 'rx' : 'lx'
const yResolutionAxisId: ResolutionAxisId = options.stick === 'right' ? 'ry' : 'ly'
const primaryResolutionAxisId: ResolutionAxisId = options.axis === 'y'
  ? yResolutionAxisId
  : xResolutionAxisId

const currentAxisRawValueCount = computed(() => {
  const debugAxis = findDebugAxisForResolutionAxis(primaryResolutionAxisId, state.debugAxes)
  return getRawValueCountForDebugAxis(debugAxis)
})

const stickAxisBounds = computed(() => {
  const xAxis = findDebugAxisForResolutionAxis(xResolutionAxisId, state.debugAxes)
  const yAxis = findDebugAxisForResolutionAxis(yResolutionAxisId, state.debugAxes)
  return {
    x: xAxis ? { min: xAxis.min, max: xAxis.max } : null,
    y: yAxis ? { min: yAxis.min, max: yAxis.max } : null,
  }
})

const otherPercentLabel = computed(() => (
  formatStickStepPercent(snapshot.value.otherRatio, options.percentDecimals)
))

const minStepLabel = computed(() => (
  formatStickStepValue(snapshot.value.minStep, snapshot.value.activeSource === 'raw')
))

const effectiveBitDepthLabel = computed(() => (
  formatStickStepBitDepth(snapshot.value.effectiveBitDepth)
))

const displaySlots = computed(() => (
  Array.from({ length: options.topCount }, (_, idx) => ({
    rank: idx + 1,
    bucket: snapshot.value.topBuckets[idx] ?? null,
  }))
))

let refreshTimerId = 0
let lastProcessedBatch: StickPoint[] | null = null

function syncSnapshot() {
  snapshot.value = tracker.getSnapshot(performance.now(), currentAxisRawValueCount.value)
}

watch(
  () => (options.stick === 'right' ? props.rightStickBatch : props.leftStickBatch),
  (batch) => {
    if (batch && batch.length > 0 && batch !== lastProcessedBatch) {
      lastProcessedBatch = batch
      tracker.pushBatch(batch, performance.now(), stickAxisBounds.value)
    }
  },
  { deep: false, flush: 'sync' },
)

watch(() => props.resetSignal, () => {
  lastProcessedBatch = null
  tracker.reset()
  snapshot.value = createEmptyStickStepSnapshot(options.source === 'norm' ? 'norm' : 'raw')
})

onMounted(() => {
  syncSnapshot()
  refreshTimerId = window.setInterval(syncSnapshot, 100)
})

onBeforeUnmount(() => {
  if (refreshTimerId) {
    window.clearInterval(refreshTimerId)
    refreshTimerId = 0
  }
})
</script>

<style>
.cm-overlay--stick-step.stick-step-root {
  position: relative;
  width: 100%;
  height: 100%;
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  gap: var(--cm-stick-step-gap, 11px);
  padding: var(--cm-stick-step-padding, 14px 16px 15px);
  border-radius: var(--cm-stick-step-radius, 14px);
  border: 1px solid var(--cm-stick-step-border, color-mix(in srgb, var(--cs-border) 82%, transparent));
  background: var(--cm-stick-step-bg, rgba(var(--cs-card-rgb), 0.84));
  box-shadow: var(--cm-stick-step-shadow, 0 10px 26px rgba(0, 0, 0, 0.24));
  backdrop-filter: blur(var(--cm-stick-step-blur, 10px));
  -webkit-backdrop-filter: blur(var(--cm-stick-step-blur, 10px));
  color: var(--cm-stick-step-text-color, var(--cs-text-primary));
  overflow: hidden;
  user-select: none;

  /* 语义色板 */
  --cm-stick-step-rank-1: #4f8cff;
  --cm-stick-step-rank-2: #38bdf8;
  --cm-stick-step-rank-3: #34d399;
  --cm-stick-step-rank-4: #fb923c;
  --cm-stick-step-rank-5: #eab308;
  --cm-stick-step-other-color: rgba(148, 163, 184, 0.36);

  --cm-stick-step-muted-color: var(--cs-text-secondary);
  --cm-stick-step-track-bg: rgba(255, 255, 255, 0.08);
  --cm-stick-step-divider: rgba(255, 255, 255, 0.08);
}

[data-theme="light"] .cm-overlay--stick-step.stick-step-root {
  --cm-stick-step-bg: rgba(var(--cs-card-rgb), 0.90);
  --cm-stick-step-border: rgba(148, 163, 184, 0.34);
  --cm-stick-step-shadow: 0 10px 24px rgba(15, 23, 42, 0.10);
  --cm-stick-step-rank-1: #2563eb;
  --cm-stick-step-rank-2: #0284c7;
  --cm-stick-step-rank-3: #059669;
  --cm-stick-step-rank-4: #ea580c;
  --cm-stick-step-rank-5: #ca8a04;
  --cm-stick-step-other-color: rgba(100, 116, 139, 0.32);
  --cm-stick-step-track-bg: rgba(15, 23, 42, 0.08);
  --cm-stick-step-divider: rgba(15, 23, 42, 0.08);
}

/* 透明悬浮模式（?bg=0）：完全无卡片底板，仅保留清晰的文字阴影与进度条 */
.cm-overlay--stick-step.stick-step-root.is-transparent {
  background: transparent;
  border-color: transparent;
  box-shadow: none;
  backdrop-filter: none;
  -webkit-backdrop-filter: none;
  padding: var(--cm-stick-step-padding, 6px 8px);
  --cm-stick-step-track-bg: rgba(255, 255, 255, 0.14);
  --cm-stick-step-divider: rgba(255, 255, 255, 0.16);
}

.cm-overlay--stick-step.stick-step-root.is-transparent .stick-step-header,
.cm-overlay--stick-step.stick-step-root.is-transparent .stick-step-row-top,
.cm-overlay--stick-step.stick-step-root.is-transparent .stick-step-footer {
  text-shadow: 0 1px 4px rgba(0, 0, 0, 0.85), 0 0 10px rgba(0, 0, 0, 0.45);
}

/* ─── 极简顶部栏 ──────────────────────────────────────────────────────────── */
.cm-overlay--stick-step .stick-step-header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  line-height: 1;
  flex-shrink: 0;
}

.cm-overlay--stick-step .stick-step-header-left {
  display: flex;
  align-items: center;
  gap: 7px;
  min-width: 0;
}

.cm-overlay--stick-step .stick-step-badge {
  font-size: var(--cm-stick-step-badge-size, 11px);
  font-weight: 700;
  letter-spacing: 0.06em;
  color: var(--cm-stick-step-text-color, var(--cs-text-primary));
  white-space: nowrap;
}

.cm-overlay--stick-step .stick-step-title-sep {
  font-size: 11px;
  color: var(--cm-stick-step-muted-color);
  opacity: 0.5;
}

.cm-overlay--stick-step .stick-step-title {
  font-size: var(--cm-stick-step-title-size, 11px);
  font-weight: 600;
  color: var(--cm-stick-step-muted-color);
  letter-spacing: 0.02em;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.cm-overlay--stick-step .stick-step-header-right {
  display: flex;
  align-items: center;
  gap: 6px;
  flex-shrink: 0;
}

.cm-overlay--stick-step .stick-step-chip {
  font-size: 11px;
  font-weight: 600;
  color: var(--cm-stick-step-muted-color);
  letter-spacing: 0.03em;
}

.cm-overlay--stick-step .stick-step-unique {
  font-size: 11px;
  font-weight: 700;
  color: var(--cm-stick-step-text-color, var(--cs-text-primary));
  opacity: 0.88;
  white-space: nowrap;
}

.cm-overlay--stick-step .stick-step-header-sep {
  font-size: 11px;
  color: var(--cm-stick-step-muted-color);
  opacity: 0.45;
}

/* ─── 可选 100% 堆叠分布带 ─────────────────────────────────────────────────── */
.cm-overlay--stick-step .stick-step-ribbon {
  height: var(--cm-stick-step-ribbon-height, 4px);
  width: 100%;
  display: flex;
  align-items: stretch;
  gap: 2px;
  border-radius: 999px;
  background: var(--cm-stick-step-track-bg);
  overflow: hidden;
  flex-shrink: 0;
}

.cm-overlay--stick-step .stick-step-ribbon-seg {
  height: 100%;
  border-radius: 999px;
  transition: width 220ms cubic-bezier(0.22, 1, 0.36, 1);
  will-change: width;
}

.cm-overlay--stick-step .stick-step-ribbon-seg.is-rank-1 { background: var(--cm-stick-step-rank-1); }
.cm-overlay--stick-step .stick-step-ribbon-seg.is-rank-2 { background: var(--cm-stick-step-rank-2); }
.cm-overlay--stick-step .stick-step-ribbon-seg.is-rank-3 { background: var(--cm-stick-step-rank-3); }
.cm-overlay--stick-step .stick-step-ribbon-seg.is-rank-4 { background: var(--cm-stick-step-rank-4); }
.cm-overlay--stick-step .stick-step-ribbon-seg.is-rank-5 { background: var(--cm-stick-step-rank-5); }
.cm-overlay--stick-step .stick-step-ribbon-seg.is-other  { background: var(--cm-stick-step-other-color); }

/* ─── 极简水平占比条列表 ──────────────────────────────────────────────────── */
.cm-overlay--stick-step .stick-step-list {
  flex: 1;
  min-height: 0;
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  gap: var(--cm-stick-step-row-gap, 10px);
}

.cm-overlay--stick-step[data-top="4"] .stick-step-list {
  gap: var(--cm-stick-step-row-gap, 6px);
}

.cm-overlay--stick-step[data-top="5"] .stick-step-list {
  gap: var(--cm-stick-step-row-gap, 4px);
}

.cm-overlay--stick-step .stick-step-row {
  display: flex;
  flex-direction: column;
  justify-content: center;
  gap: 5px;
  --rank-color: var(--cm-stick-step-rank-1);
}

.cm-overlay--stick-step[data-top="4"] .stick-step-row,
.cm-overlay--stick-step[data-top="5"] .stick-step-row {
  gap: 3px;
}

.cm-overlay--stick-step .stick-step-row.is-rank-1 { --rank-color: var(--cm-stick-step-rank-1); }
.cm-overlay--stick-step .stick-step-row.is-rank-2 { --rank-color: var(--cm-stick-step-rank-2); }
.cm-overlay--stick-step .stick-step-row.is-rank-3 { --rank-color: var(--cm-stick-step-rank-3); }
.cm-overlay--stick-step .stick-step-row.is-rank-4 { --rank-color: var(--cm-stick-step-rank-4); }
.cm-overlay--stick-step .stick-step-row.is-rank-5 { --rank-color: var(--cm-stick-step-rank-5); }

.cm-overlay--stick-step .stick-step-row.is-placeholder {
  opacity: 0.25;
}

.cm-overlay--stick-step .stick-step-row-top {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 10px;
  line-height: 1;
}

.cm-overlay--stick-step .stick-step-row-left {
  display: flex;
  align-items: baseline;
  gap: 7px;
  min-width: 0;
}

.cm-overlay--stick-step .stick-step-value {
  font-size: var(--cm-stick-step-value-size, 17px);
  font-weight: 700;
  color: var(--cm-stick-step-text-color, var(--cs-text-primary));
  letter-spacing: -0.01em;
}

.cm-overlay--stick-step .stick-step-row.is-primary .stick-step-value {
  font-size: var(--cm-stick-step-primary-value-size, 19px);
}

.cm-overlay--stick-step[data-top="4"] .stick-step-value,
.cm-overlay--stick-step[data-top="4"] .stick-step-row.is-primary .stick-step-value {
  font-size: 14px;
}

.cm-overlay--stick-step[data-top="5"] .stick-step-value,
.cm-overlay--stick-step[data-top="5"] .stick-step-row.is-primary .stick-step-value {
  font-size: 13px;
}

.cm-overlay--stick-step .stick-step-bits {
  font-size: var(--cm-stick-step-bits-size, 11px);
  font-weight: 600;
  color: var(--cm-stick-step-muted-color);
  opacity: 0.8;
  white-space: nowrap;
}

.cm-overlay--stick-step .stick-step-row-right {
  display: flex;
  align-items: baseline;
  gap: 8px;
  flex-shrink: 0;
}

.cm-overlay--stick-step .stick-step-count {
  font-size: var(--cm-stick-step-count-size, 11px);
  font-weight: 600;
  color: var(--cm-stick-step-muted-color);
  opacity: 0.78;
}

.cm-overlay--stick-step .stick-step-pct {
  font-size: var(--cm-stick-step-pct-size, 15px);
  font-weight: 700;
  text-align: right;
  color: var(--cm-stick-step-text-color, var(--cs-text-primary));
}

.cm-overlay--stick-step .stick-step-row.is-primary .stick-step-pct {
  font-size: var(--cm-stick-step-primary-pct-size, 17px);
  color: var(--cm-stick-step-rank-1);
}

.cm-overlay--stick-step[data-top="4"] .stick-step-pct,
.cm-overlay--stick-step[data-top="4"] .stick-step-row.is-primary .stick-step-pct {
  font-size: 13px;
}

.cm-overlay--stick-step[data-top="5"] .stick-step-pct,
.cm-overlay--stick-step[data-top="5"] .stick-step-row.is-primary .stick-step-pct {
  font-size: 12px;
}

.cm-overlay--stick-step .stick-step-track {
  width: 100%;
  height: var(--cm-stick-step-bar-height, 4px);
  border-radius: 999px;
  background: var(--cm-stick-step-track-bg);
  overflow: hidden;
}

.cm-overlay--stick-step[data-top="5"] .stick-step-track {
  height: 3px;
}

.cm-overlay--stick-step .stick-step-bar {
  height: 100%;
  border-radius: 999px;
  background: var(--rank-color);
  transition: width 220ms cubic-bezier(0.22, 1, 0.36, 1);
}

.cm-overlay--stick-step .stick-step-empty-dash {
  font-size: 12px;
  color: var(--cm-stick-step-muted-color);
  opacity: 0.55;
}

/* ─── 无数据等待态 ────────────────────────────────────────────────────────── */
.cm-overlay--stick-step .stick-step-empty {
  flex: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  color: var(--cm-stick-step-muted-color);
  opacity: 0.72;
}

.cm-overlay--stick-step .stick-step-empty-text {
  font-size: 12px;
  font-weight: 500;
  letter-spacing: 0.02em;
}

/* ─── 可选底部摘要栏 ──────────────────────────────────────────────────────── */
.cm-overlay--stick-step .stick-step-footer {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding-top: 6px;
  border-top: 1px solid var(--cm-stick-step-divider);
  font-size: var(--cm-stick-step-footer-size, 11px);
  line-height: 1;
  flex-shrink: 0;
}

.cm-overlay--stick-step .stick-step-footer-left,
.cm-overlay--stick-step .stick-step-footer-right {
  display: flex;
  align-items: center;
  gap: 6px;
  min-width: 0;
  white-space: nowrap;
}

.cm-overlay--stick-step .stick-step-other-dot,
.cm-overlay--stick-step .stick-step-clean-dot {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  flex-shrink: 0;
}

.cm-overlay--stick-step .stick-step-other-dot {
  background: var(--cm-stick-step-other-color);
}

.cm-overlay--stick-step .stick-step-clean-dot {
  background: var(--cm-stick-step-rank-3);
}

.cm-overlay--stick-step .stick-step-footer-label,
.cm-overlay--stick-step .stick-step-footer-muted {
  color: var(--cm-stick-step-muted-color);
  font-weight: 600;
}

.cm-overlay--stick-step .stick-step-footer-sans {
  font-family: var(--font-sans);
}

.cm-overlay--stick-step .stick-step-footer-value {
  color: var(--cm-stick-step-text-color, var(--cs-text-primary));
  font-weight: 700;
}

.cm-overlay--stick-step .stick-step-footer-sep {
  color: var(--cm-stick-step-muted-color);
  opacity: 0.5;
}

.cm-overlay--stick-step .stick-step-hold-tag {
  padding: 2px 5px;
  border-radius: 4px;
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.05em;
  color: var(--cm-stick-step-rank-4);
  background: color-mix(in srgb, var(--cm-stick-step-rank-4) 16%, transparent);
}

.cm-overlay--stick-step.is-holding .stick-step-list {
  opacity: 0.86;
}
</style>
