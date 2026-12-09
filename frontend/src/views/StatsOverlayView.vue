<template>
  <OverlayScaleStage
    :base-width="stageSize.width"
    :base-height="stageSize.height"
    class="cm-overlay cm-overlay--stats stats-overlay-root"
  >
    <div
      class="stats-overlay-stage-inner"
      :class="{ 'is-transparent': options.transparentBg }"
      :style="urlOverrideStyle"
    >
      <div class="cm-stats-container stats-overlay-container">
      <!-- 手柄名称展示面板（支持本地自定义名称及超出自动滚动） -->
      <header v-if="options.showDevice" class="cm-stats-device-card stats-overlay-device-card">
        <div
          class="cm-stats-device-icon flex h-9 w-9 shrink-0 items-center justify-center transition-colors"
          :class="state.connected ? 'is-connected text-(--cs-accent-blue)' : 'text-(--cs-text-secondary)'"
        >
          <Gamepad2 class="h-8 w-8 shrink-0" />
        </div>

        <div
          ref="marqueeContainerRef"
          class="stats-marquee-container"
          :class="{ 'has-overflow': isOverflow }"
        >
          <div
            class="stats-marquee-track"
            :class="{ 'is-scrolling': isOverflow }"
            :style="isOverflow ? { animationDuration: `${marqueeDurationSec}s` } : {}"
          >
            <span
              ref="marqueeContentRef"
              class="cm-stats-device-name stats-device-name"
              :class="state.connected ? 'text-(--cs-text-primary)' : 'text-(--cs-text-secondary)'"
            >
              {{ displayName }}
            </span>
            <template v-if="isOverflow">
              <span class="stats-marquee-spacer" />
              <span
                class="cm-stats-device-name stats-device-name"
                :class="state.connected ? 'text-(--cs-text-primary)' : 'text-(--cs-text-secondary)'"
              >
                {{ displayName }}
              </span>
              <span class="stats-marquee-spacer" />
            </template>
          </div>
        </div>
      </header>

      <!-- 统计指标 2x2 网格 -->
      <div class="cm-stats-grid stats-overlay-panel">
        <article
          v-for="card in cards"
          :key="card.key"
          class="cm-stats-card stats-overlay-card"
          :data-stat-key="card.key"
        >
          <div class="cm-stats-card-header flex items-center gap-2 text-(--cs-text-secondary)">
            <div
              class="cm-stats-card-icon flex h-7 w-7 shrink-0 items-center justify-center"
              :style="{ color: card.valueColor }"
            >
              <component :is="card.icon" class="h-7 w-7 shrink-0" />
            </div>
            <span class="cm-stats-label text-[18px] leading-none font-semibold tracking-[0.01em]">{{ card.label }}</span>
          </div>

          <div class="flex min-w-0 items-end gap-2">
            <span
              class="cm-stats-value cs-mono min-w-0 truncate text-[40px] leading-none font-extrabold tracking-[0.02em]"
              :style="{ color: card.valueColor }"
            >
              {{ card.value }}
            </span>
            <span class="cm-stats-unit cs-mono shrink-0 whitespace-nowrap pb-[3px] text-[15px] leading-none font-medium text-(--cs-text-secondary)">
              {{ card.unit }}
            </span>
          </div>
        </article>
      </div>
    </div>
    </div>
  </OverlayScaleStage>
</template>

<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, reactive, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { Activity, Clock3, Gamepad2, Gauge, Timer } from 'lucide-vue-next'
import OverlayScaleStage from '../components/OverlayScaleStage.vue'
import { state } from '../composables/useAppState'
import { useDisplayMetrics } from '../composables/useDisplayMetrics'
import { getDesktopOverlayTemplate } from '../utils/overlayTemplates'
import {
  createStatsOverlaySession,
  syncStatsOverlaySession,
  formatStatsDuration,
  formatOverlayMetric,
  resolveStatsOverlayDeviceName,
  resolveStatsOverlayOptions,
} from '../utils/statsOverlay'

const options = resolveStatsOverlayOptions(window.location.href)
// 通过内部 --cm-url-* 变量注入 URL 参数，确保 OBS Custom CSS 的 --cm-stats-* 始终优先（无需 !important）
const urlOverrideStyle = computed<Record<string, string>>(() => {
  const style: Record<string, string> = {}
  if (options.pollingColor) style['--cm-url-stats-polling-color'] = options.pollingColor
  if (options.jitterColor) style['--cm-url-stats-jitter-color'] = options.jitterColor
  if (options.latencyColor) style['--cm-url-stats-latency-color'] = options.latencyColor
  if (options.uptimeColor) style['--cm-url-stats-uptime-color'] = options.uptimeColor
  return style
})

const statsTemplate = getDesktopOverlayTemplate('stats')
const stageSize = {
  width: statsTemplate.defaultWidth,
  height: statsTemplate.defaultHeight,
}

const { t } = useI18n()
const { displayMetricsState } = useDisplayMetrics()
const session = reactive(createStatsOverlaySession())
const nowMs = ref(Date.now())
let timerId = 0

// 跑马灯与文本滚动相关
const marqueeContainerRef = ref<HTMLElement | null>(null)
const marqueeContentRef = ref<HTMLElement | null>(null)
const isOverflow = ref(false)
const marqueeDurationSec = ref(10)
let resizeObserver: ResizeObserver | null = null

const resolvedDevice = computed(() => {
  return resolveStatsOverlayDeviceName({
    connected: state.connected,
    deviceName: state.deviceName,
    customName: state.customName,
  })
})

const displayName = computed(() => {
  if (!state.connected) {
    return t('status.no_device')
  }
  return resolvedDevice.value.name || t('status.no_device')
})

function checkOverflow() {
  const container = marqueeContainerRef.value
  const content = marqueeContentRef.value
  if (!container || !content) {
    isOverflow.value = false
    return
  }
  const containerWidth = container.clientWidth
  const contentWidth = content.scrollWidth
  const overflow = contentWidth > containerWidth
  isOverflow.value = overflow
  if (overflow) {
    // 匀速平滑流动，保证文字清晰可读（约 38px/s），设置安全下限 6 秒
    const speedPxPerSec = 38
    marqueeDurationSec.value = Math.max(6, Number(((contentWidth + 48) / speedPxPerSec).toFixed(1)))
  }
}

watch(displayName, () => {
  nextTick(checkOverflow)
})

function syncNow() {
  nowMs.value = Date.now()
  syncStatsOverlaySession(session, { connected: state.connected, deviceName: state.deviceName }, nowMs.value)
}

const cards = computed(() => {
  const isLongSession = session.connectedSinceMs > 0 && (nowMs.value - session.connectedSinceMs) >= 3_600_000
  const duration = session.connectedSinceMs > 0
    ? formatStatsDuration(nowMs.value - session.connectedSinceMs)
    : '00:00'

  return [
    {
      key: 'reportRate',
      label: t('overlay.stats_report_rate'),
      value: formatOverlayMetric(displayMetricsState.values.reportRate, 2),
      unit: t('overlay.unit_hz'),
      icon: Gauge,
      valueColor: 'var(--cm-stats-polling-color, var(--cm-url-stats-polling-color, var(--cs-accent-blue)))',
    },
    {
      key: 'jitter',
      label: t('overlay.stats_jitter'),
      value: formatOverlayMetric(displayMetricsState.values.jitter, 3),
      unit: t('overlay.unit_ms'),
      icon: Activity,
      valueColor: 'var(--cm-stats-jitter-color, var(--cm-url-stats-jitter-color, var(--cs-accent-orange)))',
    },
    {
      key: 'latency',
      label: t('overlay.stats_packet_latency'),
      value: formatOverlayMetric(displayMetricsState.values.latency, 3),
      unit: t('overlay.unit_ms'),
      icon: Clock3,
      valueColor: 'var(--cm-stats-latency-color, var(--cm-url-stats-latency-color, var(--cs-accent-green)))',
    },
    {
      key: 'connectionTime',
      label: t('overlay.stats_connection_time'),
      value: state.connected ? duration : '00:00',
      unit: isLongSession ? t('overlay.stats_duration_long') : t('overlay.stats_duration_short'),
      icon: Timer,
      valueColor: 'var(--cm-stats-uptime-color, var(--cm-url-stats-uptime-color, var(--cs-text-primary)))',
    },
  ]
})

onMounted(() => {
  syncNow()
  timerId = window.setInterval(syncNow, 250)
  nextTick(checkOverflow)

  if (typeof ResizeObserver !== 'undefined') {
    resizeObserver = new ResizeObserver(() => {
      checkOverflow()
    })
    if (marqueeContainerRef.value) {
      resizeObserver.observe(marqueeContainerRef.value)
    }
    if (marqueeContentRef.value) {
      resizeObserver.observe(marqueeContentRef.value)
    }
  }

  if (typeof document !== 'undefined' && 'fonts' in document) {
    document.fonts.ready.then(() => {
      checkOverflow()
    })
  }
})

onBeforeUnmount(() => {
  window.clearInterval(timerId)
  if (resizeObserver) {
    resizeObserver.disconnect()
    resizeObserver = null
  }
})
</script>

<style>
.cm-overlay--stats .stats-overlay-stage-inner {
  width: 100%;
  height: 100%;
  display: flex;
  align-items: stretch;
  justify-content: center;
  padding: var(--cm-stats-padding, 0px);
}

.cm-overlay--stats .stats-overlay-container {
  width: var(--cm-stats-width, 100%);
  height: 100%;
  display: flex;
  flex-direction: column;
  gap: var(--cm-stats-gap, 10px);
}

.cm-overlay--stats .stats-overlay-device-card {
  height: 66px;
  display: flex;
  align-items: center;
  gap: 14px;
  border-radius: var(--cm-stats-card-radius, 16px);
  border: 1px solid var(--cm-stats-card-border, color-mix(in srgb, var(--cs-border) 76%, transparent));
  background: var(--cm-stats-card-bg, rgba(var(--cs-card-rgb), 0.8));
  padding: 0 20px;
  box-shadow: var(--cm-stats-card-shadow, 0 12px 28px rgba(0, 0, 0, 0.16));
  backdrop-filter: blur(var(--cm-stats-card-blur, 8px));
  -webkit-backdrop-filter: blur(var(--cm-stats-card-blur, 8px));
  overflow: hidden;
}

.cm-overlay--stats .cm-stats-device-icon {
  background: var(--cm-stats-icon-bg, transparent);
}

.cm-overlay--stats .cm-stats-device-icon.is-connected {
  color: var(--cm-stats-device-icon-color, var(--cs-accent-blue));
}

.cm-overlay--stats .cm-stats-device-name {
  color: var(--cm-stats-device-name-color, inherit);
}

.cm-overlay--stats .stats-marquee-container {
  flex: 1;
  min-width: 0;
  overflow: hidden;
  position: relative;
  display: flex;
  align-items: center;
}

.cm-overlay--stats .stats-marquee-container.has-overflow {
  mask-image: linear-gradient(90deg, transparent 0, #000 12px, #000 calc(100% - 12px), transparent 100%);
  -webkit-mask-image: linear-gradient(90deg, transparent 0, #000 12px, #000 calc(100% - 12px), transparent 100%);
}

.cm-overlay--stats .stats-marquee-track {
  display: inline-flex;
  align-items: center;
  white-space: nowrap;
  will-change: transform;
}

.cm-overlay--stats .stats-marquee-track.is-scrolling {
  animation: stats-marquee-scroll linear infinite;
}

.cm-overlay--stats .stats-marquee-track.is-scrolling:hover {
  animation-play-state: paused;
}

.cm-overlay--stats .stats-device-name {
  font-size: 26px;
  font-weight: 700;
  letter-spacing: 0.015em;
  white-space: nowrap;
}

.cm-overlay--stats .stats-marquee-spacer {
  display: inline-block;
  width: 48px;
  flex-shrink: 0;
}

@keyframes stats-marquee-scroll {
  0% {
    transform: translate3d(0, 0, 0);
  }
  100% {
    transform: translate3d(-50%, 0, 0);
  }
}

.cm-overlay--stats .stats-overlay-panel {
  width: 100%;
  flex: 1;
  min-height: 0;
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  grid-template-rows: repeat(2, minmax(0, 1fr));
  gap: var(--cm-stats-gap, 10px);
}

.cm-overlay--stats .stats-overlay-card {
  min-height: 88px;
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  border-radius: var(--cm-stats-card-radius, 16px);
  border: 1px solid var(--cm-stats-card-border, color-mix(in srgb, var(--cs-border) 76%, transparent));
  background: var(--cm-stats-card-bg, rgba(var(--cs-card-rgb), 0.8));
  padding: 16px 20px;
  box-shadow: var(--cm-stats-card-shadow, 0 12px 28px rgba(0, 0, 0, 0.16));
  backdrop-filter: blur(var(--cm-stats-card-blur, 8px));
  -webkit-backdrop-filter: blur(var(--cm-stats-card-blur, 8px));
}

.cm-overlay--stats .cm-stats-card-icon {
  background: var(--cm-stats-icon-bg, transparent);
}

.cm-overlay--stats .cm-stats-label {
  color: var(--cm-stats-label-color, var(--cs-text-secondary));
}

.cm-overlay--stats .cm-stats-unit {
  color: var(--cm-stats-unit-color, var(--cs-text-secondary));
}

:where(.cm-overlay--stats .stats-overlay-stage-inner.is-transparent .stats-overlay-device-card),
:where(.cm-overlay--stats .stats-overlay-stage-inner.is-transparent .stats-overlay-card) {
  background: var(--cm-stats-card-bg, transparent);
  border-color: var(--cm-stats-card-border, transparent);
  box-shadow: var(--cm-stats-card-shadow, none);
  backdrop-filter: none;
  -webkit-backdrop-filter: none;
  text-shadow: 0 1px 4px rgba(0, 0, 0, 0.85), 0 0 10px rgba(0, 0, 0, 0.45);
}
</style>
