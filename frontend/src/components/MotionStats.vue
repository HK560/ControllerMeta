<template>
  <div class="grid grid-cols-2 gap-3">
    <!-- 陀螺仪当前值 -->
    <div class="cs-card p-3">
      <div class="text-xs mb-2" style="color: var(--cs-text-secondary)">{{ $t('motion.gyroscope') }} ({{ $t('motion.unit_dps') }})</div>
      <div class="space-y-1 font-mono text-sm">
        <div class="flex justify-between items-center group">
          <span style="color:#ef4444">X</span>
          <CsTooltip position="left">
            <span class="cursor-help">{{ fmt(gyro.x) }}</span>
            <template #content>
              <div class="space-y-1">
                <div class="flex justify-between gap-4"><span>MAX:</span><span class="text-(--cs-accent-blue)">{{ fmt(gyroMax.x) }}</span></div>
                <div class="flex justify-between gap-4"><span>MIN:</span><span class="text-(--cs-accent-orange)">{{ fmt(gyroMin.x) }}</span></div>
              </div>
            </template>
          </CsTooltip>
        </div>
        <div class="flex justify-between items-center group">
          <span style="color:#22c55e">Y</span>
          <CsTooltip position="left">
            <span class="cursor-help">{{ fmt(gyro.y) }}</span>
            <template #content>
              <div class="space-y-1">
                <div class="flex justify-between gap-4"><span>MAX:</span><span class="text-(--cs-accent-blue)">{{ fmt(gyroMax.y) }}</span></div>
                <div class="flex justify-between gap-4"><span>MIN:</span><span class="text-(--cs-accent-orange)">{{ fmt(gyroMin.y) }}</span></div>
              </div>
            </template>
          </CsTooltip>
        </div>
        <div class="flex justify-between items-center group">
          <span style="color:#3b82f6">Z</span>
          <CsTooltip position="left">
            <span class="cursor-help">{{ fmt(gyro.z) }}</span>
            <template #content>
              <div class="space-y-1">
                <div class="flex justify-between gap-4"><span>MAX:</span><span class="text-(--cs-accent-blue)">{{ fmt(gyroMax.z) }}</span></div>
                <div class="flex justify-between gap-4"><span>MIN:</span><span class="text-(--cs-accent-orange)">{{ fmt(gyroMin.z) }}</span></div>
              </div>
            </template>
          </CsTooltip>
        </div>
      </div>
    </div>
    <!-- 加速度计当前值 -->
    <div class="cs-card p-3">
      <div class="text-xs mb-2" style="color: var(--cs-text-secondary)">{{ $t('motion.accelerometer') }} ({{ $t('motion.unit_g') }})</div>
      <div class="space-y-1 font-mono text-sm">
        <div class="flex justify-between items-center group">
          <span style="color:#ef4444">X</span>
          <CsTooltip position="left">
            <span class="cursor-help">{{ fmt(accel.x) }}</span>
            <template #content>
              <div class="space-y-1">
                <div class="flex justify-between gap-4"><span>MAX:</span><span class="text-(--cs-accent-blue)">{{ fmt(accelMax.x) }}</span></div>
                <div class="flex justify-between gap-4"><span>MIN:</span><span class="text-(--cs-accent-orange)">{{ fmt(accelMin.x) }}</span></div>
              </div>
            </template>
          </CsTooltip>
        </div>
        <div class="flex justify-between items-center group">
          <span style="color:#22c55e">Y</span>
          <CsTooltip position="left">
            <span class="cursor-help">{{ fmt(accel.y) }}</span>
            <template #content>
              <div class="space-y-1">
                <div class="flex justify-between gap-4"><span>MAX:</span><span class="text-(--cs-accent-blue)">{{ fmt(accelMax.y) }}</span></div>
                <div class="flex justify-between gap-4"><span>MIN:</span><span class="text-(--cs-accent-orange)">{{ fmt(accelMin.y) }}</span></div>
              </div>
            </template>
          </CsTooltip>
        </div>
        <div class="flex justify-between items-center group">
          <span style="color:#3b82f6">Z</span>
          <CsTooltip position="left">
            <span class="cursor-help">{{ fmt(accel.z) }}</span>
            <template #content>
              <div class="space-y-1">
                <div class="flex justify-between gap-4"><span>MAX:</span><span class="text-(--cs-accent-blue)">{{ fmt(accelMax.z) }}</span></div>
                <div class="flex justify-between gap-4"><span>MIN:</span><span class="text-(--cs-accent-orange)">{{ fmt(accelMin.z) }}</span></div>
              </div>
            </template>
          </CsTooltip>
        </div>
      </div>
    </div>
    <!-- 采样率 -->
    <div class="cs-card p-3 col-span-2">
      <div class="flex items-center gap-1.5 text-xs mb-2" style="color: var(--cs-text-secondary)">
        <span>{{ $t('motion.sample_rate') }}</span>
        <CsTooltip v-if="isNintendo" :text="$t('motion.sample_rate_tooltip')" position="top">
          <CircleHelp class="w-3.5 h-3.5 cursor-help opacity-70 hover:opacity-100 transition-opacity" />
        </CsTooltip>
      </div>
      <div class="text-2xl font-mono font-bold" style="color: var(--cs-text-primary)">
        {{ sampleRate > 0 ? sampleRate.toFixed(0) : '—' }}
        <span class="text-sm font-normal" style="color: var(--cs-text-secondary)">{{ $t('motion.unit_hz') }}</span>
      </div>
    </div>
  </div>
</template>

<script setup>
import { reactive, computed } from 'vue'
import { CircleHelp } from 'lucide-vue-next'
import CsTooltip from './CsTooltip.vue'

const props = defineProps({
  gyro: { type: Object, default: () => ({ x: 0, y: 0, z: 0 }) },
  accel: { type: Object, default: () => ({ x: 0, y: 0, z: 0 }) },
  gyroPeak: { type: Object, default: () => ({ x: 0, y: 0, z: 0 }) },
  gyroMin: { type: Object, default: () => ({ x: 0, y: 0, z: 0 }) },
  gyroMax: { type: Object, default: () => ({ x: 0, y: 0, z: 0 }) },
  accelMin: { type: Object, default: () => ({ x: 0, y: 0, z: 0 }) },
  accelMax: { type: Object, default: () => ({ x: 0, y: 0, z: 0 }) },
  sampleRate: { type: Number, default: 0 },
  isNintendo: { type: Boolean, default: false },
})

function fmt(v) {
  if (v === undefined || v === null) return '—'
  return v.toFixed(2)
}
</script>
