<template>
  <OverlayScaleStage :base-width="stageWidth" :base-height="stageHeight">
    <div
      class="cm-overlay cm-overlay--gyro flex h-full w-full flex-col gap-3 overflow-hidden"
      :class="{ 'is-transparent': viewOptions.transparentBg }"
      :style="urlOverrideStyle"
    >
      <div v-show="!viewOptions.statusOnly" class="cm-gyro-panels flex min-h-0 flex-1 flex-col gap-3">
        <section class="cm-gyro-panel gyro-wave-panel flex-1" data-wave="gyro">
          <div class="cm-gyro-panel-title gyro-wave-label">
            {{ $t('motion.gyroscope') }}
          </div>
          <MotionWaveform ref="gyroWaveformRef" :range="2000" :auto-scale="true" :time-window="3" />
        </section>

        <section class="cm-gyro-panel gyro-wave-panel flex-1" data-wave="accel">
          <div class="cm-gyro-panel-title gyro-wave-label">
            {{ $t('motion.accelerometer') }}
          </div>
          <MotionWaveform ref="accelWaveformRef" :range="4" :auto-scale="true" :time-window="3" />
        </section>
      </div>

      <div class="shrink-0" :class="{ 'my-auto': viewOptions.statusOnly }">
        <div class="cm-gyro-hud gyro-hud mx-auto flex max-w-[920px] items-center gap-4 rounded-[24px] px-5 py-3">
          <div
            v-if="!overlayState.hasSample"
            class="shrink-0 rounded-xl border border-white/10 bg-white/6 px-3 py-1 text-[11px] font-medium text-(--cs-text-secondary)"
          >
            {{ $t('overlay.gyro_no_data') }}
          </div>

          <div class="min-w-0 flex-1">
            <div class="gyro-hud-title">GYRO</div>
            <div class="mt-1 flex flex-wrap gap-x-4 gap-y-1 cs-mono text-[13px] font-bold text-(--cs-text-primary)">
              <span class="axis-x">X {{ formatGyroOverlayValue(overlayState.gyro.x, overlayState.hasSample) }}</span>
              <span class="axis-y">Y {{ formatGyroOverlayValue(overlayState.gyro.y, overlayState.hasSample) }}</span>
              <span class="axis-z">Z {{ formatGyroOverlayValue(overlayState.gyro.z, overlayState.hasSample) }}</span>
            </div>
          </div>

          <div class="gyro-hud-divider"></div>

          <div class="min-w-0 flex-1">
            <div class="gyro-hud-title">ACCEL</div>
            <div class="mt-1 flex flex-wrap gap-x-4 gap-y-1 cs-mono text-[13px] font-bold text-(--cs-text-primary)">
              <span class="axis-x">X {{ formatGyroOverlayValue(overlayState.accel.x, overlayState.hasSample) }}</span>
              <span class="axis-y">Y {{ formatGyroOverlayValue(overlayState.accel.y, overlayState.hasSample) }}</span>
              <span class="axis-z">Z {{ formatGyroOverlayValue(overlayState.accel.z, overlayState.hasSample) }}</span>
            </div>
          </div>

          <div class="gyro-hud-divider"></div>

          <div class="shrink-0 text-right">
            <div class="gyro-hud-title">{{ $t('motion.sample_rate') }}</div>
            <div class="mt-1 cs-mono text-[20px] font-black leading-none text-(--cs-text-primary)">
              {{ formatGyroOverlaySampleRate(sampleRate, overlayState.hasSample) }}
              <span class="ml-1 text-[11px] font-semibold text-(--cs-text-secondary)">
                {{ $t('motion.unit_hz') }}
              </span>
            </div>
          </div>
        </div>
      </div>
    </div>
  </OverlayScaleStage>
</template>

<script setup lang="ts">
import { computed, onMounted, onUnmounted, reactive, ref, watch } from 'vue'
import MotionWaveform from '../components/MotionWaveform.vue'
import OverlayScaleStage from '../components/OverlayScaleStage.vue'
import { state } from '../composables/useAppState'
import { getDesktopOverlayTemplate } from '../utils/overlayTemplates'
import {
  applyImuOverlayEvent,
  formatGyroOverlaySampleRate,
  formatGyroOverlayValue,
  normalizeGyroOverlayEvent,
  createEmptyGyroOverlayState,
  resetGyroOverlayState,
  resolveGyroOverlayViewOptions,
  type GyroOverlayEvent,
} from '../utils/gyroOverlay'

type MotionWaveformRef = {
  pushSamples: (samples: Array<Record<string, number>>) => void
  getSampleRate: () => number
  clear: () => void
}

const gyroWaveformRef = ref<MotionWaveformRef | null>(null)
const accelWaveformRef = ref<MotionWaveformRef | null>(null)
const overlayState = reactive(createEmptyGyroOverlayState())
const sampleRate = ref(0)
const viewOptions = resolveGyroOverlayViewOptions(window.location.href)
// 通过内部 --cm-url-* 变量注入 URL 参数，确保 OBS Custom CSS 的 --cm-gyro-* 始终优先（无需 !important）
const urlOverrideStyle = computed<Record<string, string>>(() => {
  const style: Record<string, string> = {}
  if (viewOptions.xColor) style['--cm-url-gyro-axis-x'] = viewOptions.xColor
  if (viewOptions.yColor) style['--cm-url-gyro-axis-y'] = viewOptions.yColor
  if (viewOptions.zColor) style['--cm-url-gyro-axis-z'] = viewOptions.zColor
  return style
})
const gyroTemplate = getDesktopOverlayTemplate('gyro')
const stageWidth = gyroTemplate.defaultWidth
const stageHeight = viewOptions.statusOnly ? 120 : gyroTemplate.defaultHeight

function clearOverlay() {
  resetGyroOverlayState(overlayState)
  sampleRate.value = 0
  gyroWaveformRef.value?.clear()
  accelWaveformRef.value?.clear()
}

function handleImuData(event: Event) {
  const msg = (event as CustomEvent<GyroOverlayEvent>).detail
  if (!msg) {
    return
  }

  const normalized = normalizeGyroOverlayEvent(msg, Date.now())
  if (normalized.length === 0) {
    return
  }

  gyroWaveformRef.value?.pushSamples(
    normalized.map(sample => ({ gx: sample.gx, gy: sample.gy, gz: sample.gz, t: sample.t })),
  )
  accelWaveformRef.value?.pushSamples(
    normalized.map(sample => ({ ax: sample.ax, ay: sample.ay, az: sample.az, t: sample.t })),
  )

  applyImuOverlayEvent(overlayState, msg, Date.now())
  sampleRate.value = gyroWaveformRef.value?.getSampleRate() ?? 0
}

watch(
  () => [state.connected, state.hasMotion] as const,
  ([connected, hasMotion]) => {
    if (!connected || !hasMotion) {
      clearOverlay()
    }
  },
  { immediate: true },
)

onMounted(() => {
  document.body.style.backgroundColor = 'transparent'
  document.documentElement.style.backgroundColor = 'transparent'
  window.addEventListener('imu_data', handleImuData as EventListener)
})

onUnmounted(() => {
  window.removeEventListener('imu_data', handleImuData as EventListener)
})
</script>

<style>
.cm-overlay--gyro .gyro-wave-panel {
  position: relative;
  min-height: 0;
  overflow: hidden;
  border-radius: var(--cm-gyro-panel-radius, 22px);
  border: 1px solid var(--cm-gyro-panel-border, color-mix(in srgb, var(--cs-border) 78%, transparent));
  background: var(--cm-gyro-panel-bg, rgba(var(--cs-card-rgb), 0.78));
  box-shadow: var(--cm-gyro-panel-shadow, none);
  backdrop-filter: blur(var(--cm-gyro-panel-blur, 14px));
  -webkit-backdrop-filter: blur(var(--cm-gyro-panel-blur, 14px));
}

.cm-overlay--gyro .gyro-wave-label {
  position: absolute;
  left: 16px;
  top: 12px;
  z-index: 10;
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.18em;
  text-transform: uppercase;
  color: var(--cm-gyro-label-color, var(--cs-text-secondary));
}

.cm-overlay--gyro .gyro-hud {
  border-radius: var(--cm-gyro-hud-radius, 24px);
  border: 1px solid var(--cm-gyro-hud-border, color-mix(in srgb, var(--cs-border) 78%, transparent));
  background: var(--cm-gyro-hud-bg, rgba(var(--cs-card-rgb), 0.78));
  box-shadow: var(--cm-gyro-hud-shadow, none);
  backdrop-filter: blur(var(--cm-gyro-hud-blur, 14px));
  -webkit-backdrop-filter: blur(var(--cm-gyro-hud-blur, 14px));
}

.cm-overlay--gyro .gyro-hud-title {
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.28em;
  text-transform: uppercase;
  color: var(--cm-gyro-hud-title-color, var(--cs-text-secondary));
}

.cm-overlay--gyro .gyro-hud-divider {
  width: 1px;
  height: 36px;
  flex-shrink: 0;
  background: var(--cm-gyro-divider-color, color-mix(in srgb, var(--cs-border) 55%, transparent));
}

.cm-overlay--gyro .axis-x {
  color: var(--cm-gyro-axis-x, var(--cm-url-gyro-axis-x, #f87171));
}

.cm-overlay--gyro .axis-y {
  color: var(--cm-gyro-axis-y, var(--cm-url-gyro-axis-y, #4ade80));
}

.cm-overlay--gyro .axis-z {
  color: var(--cm-gyro-axis-z, var(--cm-url-gyro-axis-z, #60a5fa));
}

:where(.cm-overlay--gyro.is-transparent .gyro-wave-panel) {
  background: var(--cm-gyro-panel-bg, transparent);
  border-color: var(--cm-gyro-panel-border, transparent);
  box-shadow: var(--cm-gyro-panel-shadow, none);
  backdrop-filter: none;
  -webkit-backdrop-filter: none;
  text-shadow: 0 1px 4px rgba(0, 0, 0, 0.85), 0 0 10px rgba(0, 0, 0, 0.45);
}

:where(.cm-overlay--gyro.is-transparent .gyro-hud) {
  background: var(--cm-gyro-hud-bg, transparent);
  border-color: var(--cm-gyro-hud-border, transparent);
  box-shadow: var(--cm-gyro-hud-shadow, none);
  backdrop-filter: none;
  -webkit-backdrop-filter: none;
  text-shadow: 0 1px 4px rgba(0, 0, 0, 0.85), 0 0 10px rgba(0, 0, 0, 0.45);
}
</style>
