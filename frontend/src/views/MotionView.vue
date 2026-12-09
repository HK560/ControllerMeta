<template>
  <div data-guide="motion-overview" class="h-full flex flex-col gap-4 overflow-hidden">
    <!-- Header -->
    <header class="cs-card flex flex-wrap items-center justify-between gap-4 p-4 shrink-0">
      <div class="flex min-w-0 items-center gap-4">
        <Navigation class="h-7 w-7 text-(--cs-accent-blue) shrink-0 ml-1" />
        <div class="min-w-0">
          <h1 class="text-base font-bold tracking-tight text-(--cs-text-primary)">
            {{ $t('motion.title') }}
          </h1>
          <p class="mt-1 text-xs text-(--cs-text-secondary)">
            {{ $t('motion.description') }}
          </p>
        </div>
      </div>
      <div class="flex items-center gap-4">
        <div class="flex items-center gap-2 border-(--cs-border) pl-4">


          <!-- 录制/暂停 -->
          <button data-gp-focusable @click="paused = !paused"
            :disabled="!hasMotion"
            class="px-4 py-2 rounded-xl flex items-center gap-2 transition-all font-bold text-xs uppercase tracking-wider"
            :class="!paused ? 'bg-(--cs-accent-red) text-white shadow-lg shadow-red-900/20' : 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20'">
            <div class="w-2 h-2 rounded-full" :class="!paused ? 'bg-white animate-pulse' : 'bg-white/50'"></div>
            {{ !paused ? $t('latency.stop_recording') : $t('latency.start_recording') }}
          </button>

          <!-- 清除/重置 -->
          <button data-gp-focusable @click="clearAll"
            :disabled="!hasMotion"
            class="px-3 py-1.5 text-xs font-bold uppercase tracking-wider bg-(--cs-bg-primary)/60 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-primary) hover:text-(--cs-text-primary) transition-colors flex items-center gap-2">
            <RotateCcw class="h-3.5 w-3.5" />
            {{ $t('common.reset') }}
          </button>
                    <!-- 校准陀螺仪 -->
          <button data-gp-focusable @click="startCalibration"
            :disabled="!canCalibrate || calibrationState !== 'idle'"
            class="px-3 py-1.5 text-xs font-bold uppercase tracking-wider bg-(--cs-bg-primary)/60 rounded-lg border border-(--cs-border) transition-colors flex items-center gap-2"
            :class="canCalibrate && calibrationState === 'idle' ? 'text-(--cs-text-primary) hover:bg-(--cs-bg-primary) hover:text-(--cs-text-primary)' : 'text-(--cs-text-tertiary) opacity-50 cursor-not-allowed'">
            <Navigation class="h-3.5 w-3.5" />
            {{ $t('motion.calibrate_gyro') }}
          </button>
        </div>
      </div>
    </header>
    <p v-if="props.state.connected && !canCalibrate" class="px-4 text-xs leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.calibration_unavailable') }}</p>

    <!-- 设备不支持 IMU 时的提示 -->
    <div v-if="!hasMotion" class="flex-1 flex items-center justify-center">
      <div class="cs-card text-center space-y-2">
        <RotateCcw class="h-12 w-12 mx-auto opacity-20" style="color: var(--cs-text-secondary)" />
        <p class="text-sm" style="color: var(--cs-text-secondary)">
          {{ !props.state?.connected ? $t('motion.no_device') : $t('motion.not_supported') }}
        </p>
        <p class="text-xs" style="color: var(--cs-text-tertiary)">{{ $t(props.state.connected ? 'feature_availability.motion_unavailable' : 'motion.supported_devices') }}</p>
      </div>
    </div>

    <!-- 主内容 -->
    <template v-else>
      <div class="flex-1 flex gap-4 min-h-0 overflow-hidden">
        <!-- 左列：波形图 -->
        <div class="flex-1 flex flex-col gap-4 min-h-0">
          <!-- 陀螺仪波形 -->
          <div class="flex-1 cs-card relative p-1 overflow-hidden min-h-0">
            <div class="absolute top-2 left-3 text-xs font-medium z-10" style="color: var(--cs-text-secondary)">
              {{ $t('motion.gyroscope') }} ({{ $t('motion.unit_dps') }})
            </div>
            <div
              class="absolute top-1 right-6 flex gap-3 text-[10px] font-bold z-20 bg-(--cs-bg-card)/80 px-2 py-1 rounded"
              style="color: var(--cs-text-secondary)">
              <span class="flex items-center gap-1"><span class="inline-block w-3 h-0.5 rounded"
                  style="background:#ef4444"></span>X</span>
              <span class="flex items-center gap-1"><span class="inline-block w-3 h-0.5 rounded"
                  style="background:#22c55e"></span>Y</span>
              <span class="flex items-center gap-1"><span class="inline-block w-3 h-0.5 rounded"
                  style="background:#3b82f6"></span>Z</span>
            </div>
            <MotionWaveform ref="gyroWaveformRef" :range="2000" :auto-scale="true" :time-window="timeWindow"
              :paused="paused" />
          </div>
          <!-- 加速度计波形 -->
          <div class="flex-1 cs-card relative p-1 overflow-hidden min-h-0">
            <div class="absolute top-2 left-3 text-xs font-medium z-10" style="color: var(--cs-text-secondary)">
              {{ $t('motion.accelerometer') }} ({{ $t('motion.unit_g') }})
            </div>
            <div
              class="absolute top-1 right-6 flex gap-3 text-[10px] font-bold z-20 bg-(--cs-bg-card)/80 px-2 py-1 rounded"
              style="color: var(--cs-text-secondary)">
              <span class="flex items-center gap-1"><span class="inline-block w-3 h-0.5 rounded"
                  style="background:#ef4444"></span>X</span>
              <span class="flex items-center gap-1"><span class="inline-block w-3 h-0.5 rounded"
                  style="background:#22c55e"></span>Y</span>
              <span class="flex items-center gap-1"><span class="inline-block w-3 h-0.5 rounded"
                  style="background:#3b82f6"></span>Z</span>
            </div>
            <MotionWaveform ref="accelWaveformRef" :range="4" :auto-scale="true" :time-window="timeWindow"
              :paused="paused" />
          </div>

          <!-- 校准状态显示 -->
          <div v-if="calibrationState !== 'idle'" class="cs-card p-4">
            <div class="flex items-center justify-between gap-4">
              <div class="flex-1 space-y-2">
                <div class="flex items-center justify-between">
                  <span class="text-sm font-medium" style="color: var(--cs-text-primary)">
                    {{ calibrationMessage }}
                  </span>
                  <span class="text-xs" style="color: var(--cs-text-secondary)">
                    {{ Math.round(calibrationProgress * 100) }}%
                  </span>
                </div>
                <div class="h-2 rounded-full overflow-hidden" style="background: var(--cs-bg-secondary)">
                  <div
                    class="h-full transition-all duration-300"
                    :class="calibrationState === 'completed' ? 'bg-green-500' : calibrationState === 'failed' ? 'bg-red-500' : 'bg-purple-500'"
                    :style="{ width: `${calibrationProgress * 100}%` }">
                  </div>
                </div>
              </div>
              <button
                v-if="calibrationState === 'collecting'"
                @click="cancelCalibration"
                class="px-3 py-1.5 text-xs rounded-lg border transition-colors hover:text-(--cs-text-primary)"
                style="border-color: var(--cs-border); color: var(--cs-text-secondary)">
                {{ $t('common.cancel') }}
              </button>
            </div>

          </div>
        </div>
        <!-- 右列：姿态预览 + 数值面板 -->
        <div class="w-72 shrink-0 flex flex-col gap-4 overflow-y-auto">
          <MotionOrientation ref="orientationRef" :paused="paused" />
          <MotionStats :gyro="currentGyro" :accel="currentAccel" :gyro-peak="gyroPeak" :gyro-min="gyroMin"
            :gyro-max="gyroMax" :accel-min="accelMin" :accel-max="accelMax" :sample-rate="sampleRate"
            :is-nintendo="isNintendo" />

          <!-- 校准信息面板 -->
          <div v-if="calibrationTimestamp > 0" class="cs-card p-3">
            <div class="flex items-center justify-between mb-2">
              <span class="text-[10px] font-bold uppercase tracking-wider" style="color: var(--cs-text-secondary)">
                {{ $t('motion.calibrate_gyro') }}
              </span>
              <button
                @click="resetBias"
                class="px-2 py-0.5 text-[10px] rounded border transition-colors hover:bg-(--cs-bg-primary)"
                style="border-color: var(--cs-border); color: var(--cs-text-secondary)">
                {{ $t('motion.reset_bias') }}
              </button>
            </div>

            <div class="flex gap-3 font-mono text-[11px]">
              <div class="flex-1 text-center">
                <div style="color: var(--cs-text-secondary)">X</div>
                <div style="color: var(--cs-text-primary)">{{ biasX.toFixed(3) }}</div>
              </div>
              <div class="flex-1 text-center">
                <div style="color: var(--cs-text-secondary)">Y</div>
                <div style="color: var(--cs-text-primary)">{{ biasY.toFixed(3) }}</div>
              </div>
              <div class="flex-1 text-center">
                <div style="color: var(--cs-text-secondary)">Z</div>
                <div style="color: var(--cs-text-primary)">{{ biasZ.toFixed(3) }}</div>
              </div>
            </div>
          </div>

          <!-- <div class="mt-auto cs-card p-4 flex flex-col gap-3">
            <div class="flex flex-col gap-1.5">
              <div class="flex justify-between items-center text-[10px] uppercase font-bold text-(--cs-text-secondary)">
                <span>Samples (Buffer)</span>
                <span :class="totalSamples >= 10000 ? 'text-(--cs-accent-red)' : ''">
                  {{ totalSamples.toLocaleString() }} / 10,000
                </span>
              </div>
              <div class="h-1.5 bg-(--cs-bg-primary) rounded-full overflow-hidden border border-(--cs-border)/30">
                <div class="h-full bg-(--cs-accent-blue) transition-all duration-300"
                  :style="{ width: Math.min(100, (totalSamples / 10000) * 100) + '%' }"></div>
              </div>
            </div>
          </div> -->
        </div>
      </div>
    </template>
  </div>
</template>

<script setup lang="ts">
import { ref, reactive, computed, watch, onMounted, onUnmounted, inject } from 'vue'
import { useI18n } from 'vue-i18n'
import type { AppState, IMUSample, StickPoint } from '../types/ipc'
import { Navigation, RotateCcw } from 'lucide-vue-next'
import MotionWaveform from '../components/MotionWaveform.vue'
import MotionStats from '../components/MotionStats.vue'
import MotionOrientation from '../components/MotionOrientation.vue'
import { useDeviceFeatures } from '../composables/useDeviceFeatures'

const { t } = useI18n()
const toast = inject<any>('toast')

const props = defineProps<{
  state: AppState;
  isActive?: boolean;
}>()

const gyroWaveformRef = ref<any>(null)
const accelWaveformRef = ref<any>(null)
const orientationRef = ref<any>(null)
const paused = ref(false)
const timeWindow = ref(3)

const { features, device } = useDeviceFeatures()
const hasMotion = computed(() => props.state.connected && features.value.motion)
const canCalibrate = computed(() => hasMotion.value && features.value.gyroCalibration && !props.state.isMockMode)
const isNintendo = computed(() => {
  const layout = props.state?.layoutType?.toLowerCase()
  const device = props.state?.deviceName?.toLowerCase() || ''
  const profile = props.state?.profileName?.toLowerCase() || ''
  return layout === 'nintendo' || device.includes('switch') || profile.includes('switch') || profile.includes('nintendo')
})

// 校准状态
const calibrationState = ref<'idle' | 'preparing' | 'collecting' | 'completed' | 'failed'>('idle')
const calibrationProgress = ref(0)
const calibrationMessage = ref('')
const biasX = ref(0)
const biasY = ref(0)
const biasZ = ref(0)
const calibrationTimestamp = ref(0)

// 实时数值（由 RAF 更新）
const currentGyro = reactive({ x: 0, y: 0, z: 0 })
const currentAccel = reactive({ x: 0, y: 0, z: 0 })
const gyroPeak = reactive({ x: 0, y: 0, z: 0 })
const gyroMin = reactive({ x: 0, y: 0, z: 0 })
const gyroMax = reactive({ x: 0, y: 0, z: 0 })
const accelMin = reactive({ x: 0, y: 0, z: 0 })
const accelMax = reactive({ x: 0, y: 0, z: 0 })
const sampleRate = ref(0)
const totalSamples = ref(0)
const totalPushed = ref(0)

// IMU streaming 控制
function startStreaming() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_imu_streaming',
      enabled: true
    }))
  }
}

function stopStreaming() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_imu_streaming',
      enabled: false,
    }))
  }
}

function clearAll() {
  gyroWaveformRef.value?.clear()
  accelWaveformRef.value?.clear()
  orientationRef.value?.resetOrientation()
  currentGyro.x = currentGyro.y = currentGyro.z = 0
  currentAccel.x = currentAccel.y = currentAccel.z = 0
  gyroPeak.x = gyroPeak.y = gyroPeak.z = 0
  gyroMin.x = gyroMin.y = gyroMin.z = 0
  gyroMax.x = gyroMax.y = gyroMax.z = 0
  accelMin.x = accelMin.y = accelMin.z = 0
  accelMax.x = accelMax.y = accelMax.z = 0
  sampleRate.value = 0
  totalSamples.value = 0
  totalPushed.value = 0
}

// 接收 IMU 数据（由 App.vue 调用）
function handleIMUData(samples: IMUSample[], calibrationStatus?: any) {
  if (!samples?.length) return

  // 更新校准状态
  if (calibrationStatus) {
    updateCalibrationStatus(calibrationStatus)
  }

  // 分离陀螺仪和加速度计数据推入各自波形
  const gyroSamples = samples.map(s => ({ gx: s.gx, gy: s.gy, gz: s.gz, t: s.t }))
  const accelSamples = samples.map(s => ({ ax: s.ax, ay: s.ay, az: s.az, t: s.t }))

  gyroWaveformRef.value?.pushSamples(gyroSamples)
  accelWaveformRef.value?.pushSamples(accelSamples)
  orientationRef.value?.updateOrientation(samples)

  // 更新实时数值
  const latest = samples[samples.length - 1]
  currentGyro.x = latest.gx
  currentGyro.y = latest.gy
  currentGyro.z = latest.gz
  currentAccel.x = latest.ax
  currentAccel.y = latest.ay
  currentAccel.z = latest.az

  // 更新峰值和采样率
  const peaks = gyroWaveformRef.value?.getPeaks()
  if (peaks) {
    Object.assign(gyroPeak, peaks)
  }
  const minMax = gyroWaveformRef.value?.getMinMax()
  if (minMax) {
    Object.assign(gyroMin, minMax.min)
    Object.assign(gyroMax, minMax.max)
  }
  const accelMinMax = accelWaveformRef.value?.getMinMax()
  if (accelMinMax) {
    Object.assign(accelMin, accelMinMax.min)
    Object.assign(accelMax, accelMinMax.max)
  }
  sampleRate.value = gyroWaveformRef.value?.getSampleRate() ?? 0
  totalSamples.value = gyroWaveformRef.value?.getCount() ?? 0
  totalPushed.value = gyroWaveformRef.value?.getTotalPushed() ?? 0
}

// 校准相关方法
function startCalibration() {
  if (!canCalibrate.value || calibrationState.value !== 'idle') return

  if (window.chrome?.webview) {
    const message = JSON.stringify({
      type: 'start_gyro_calibration',
      duration: 10000  // 改为10秒，获取更准确的零偏
    })
    window.chrome.webview.postMessage(message)
    calibrationMessage.value = t('motion.calibration_prepare')
    // 显示开始提示
    toast?.show(t('motion.calibration_prepare'), 'info', 3000)
  }
}

function cancelCalibration() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'cancel_gyro_calibration'
    }))
  }
  calibrationState.value = 'idle'
  calibrationProgress.value = 0
}

function resetBias() {
  if (!canCalibrate.value) return
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'reset_gyro_bias'
    }))
  }
  biasX.value = 0
  biasY.value = 0
  biasZ.value = 0
  calibrationTimestamp.value = 0
  calibrationState.value = 'idle'
}

// 更新校准状态（从 IMU 数据中提取）
function updateCalibrationStatus(status: any) {
  if (!status) return
  const prevState = calibrationState.value
  calibrationState.value = status.state
  calibrationProgress.value = status.progress || 0

  // 更新零偏值（只要有就更新，不管状态）
  if (status.biasX !== undefined) {
    biasX.value = status.biasX
    biasY.value = status.biasY
    biasZ.value = status.biasZ
    calibrationTimestamp.value = status.timestamp || 0
  }

  if (status.state === 'collecting') {
    calibrationMessage.value = t('motion.calibration_collecting')
    // 只在状态变化时显示 Toast
    if (prevState !== 'collecting') {
      toast?.show(t('motion.calibration_collecting'), 'info', 2000)
    }
  } else if (status.state === 'completed') {
    calibrationMessage.value = t('motion.calibration_completed')
    // 显示成功 Toast
    if (prevState !== 'completed') {
      const biasMsg = `X: ${status.biasX?.toFixed(3)}°/s, Y: ${status.biasY?.toFixed(3)}°/s, Z: ${status.biasZ?.toFixed(3)}°/s`
      toast?.show(`${t('motion.calibration_completed')} - ${biasMsg}`, 'success', 5000)
    }
    // 不自动重置状态，让用户看到结果面板
    // 用户可以通过点击"重置为默认"或再次点击校准按钮来清除
  } else if (status.state === 'failed') {
    calibrationMessage.value = t('motion.calibration_failed')
    // 显示失败 Toast
    if (prevState !== 'failed') {
      toast?.show(t('motion.calibration_failed'), 'error', 3000)
    }
    // 失败后3秒自动重置
    setTimeout(() => {
      if (calibrationState.value === 'failed') {
        calibrationState.value = 'idle'
      }
    }, 3000)
  }
}

defineExpose({ handleIMUData })

// 路由和能力变化时同步停止旧 streaming；不使用延时启动，避免切换后误启用。
watch(() => [props.isActive !== false, hasMotion.value, props.state.selectedDeviceId, device.value?.dataSource], () => {
  stopStreaming()
  calibrationState.value = 'idle'
  calibrationProgress.value = 0
  biasX.value = biasY.value = biasZ.value = 0
  calibrationTimestamp.value = 0
  if (props.isActive !== false && hasMotion.value) startStreaming()
}, { flush: 'post' })

onMounted(() => {
  if (props.isActive !== false && hasMotion.value) startStreaming()
})

onUnmounted(() => {
  stopStreaming()
})
</script>
