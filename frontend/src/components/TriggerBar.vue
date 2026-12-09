<template>
  <div class="trigger-bar">
    <div class="flex items-center justify-between mb-1">
      <span class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary)">{{ label }}</span>
      <span class="cs-mono text-xs text-(--cs-text-primary)">{{ rawValue }}</span>
    </div>
    <!-- Progress bar -->
    <div class="relative h-6 rounded-md overflow-hidden bg-(--cs-bg-primary)/60 border border-(--cs-border)">
      <div 
        class="absolute inset-y-0 left-0 rounded-md transition-[width] duration-30 ease-linear"
        :class="isTailwindColor ? barColor : ''"
        :style="{ 
          width: percentage + '%',
          backgroundColor: isTailwindColor ? '' : barColor,
          boxShadow: `0 0 10px ${resolvedColor}44`
        }"
      ></div>
      <div class="absolute inset-0 flex items-center justify-center cs-mono text-[10px] text-white/80">
        {{ percentage.toFixed(1) }}%
      </div>
    </div>
    <!-- Step info -->
    <div class="mt-1 flex justify-between text-[10px] text-(--cs-text-secondary)">
      <button
        type="button"
        class="inline-flex items-center gap-1 cursor-pointer hover:text-(--cs-text-primary) transition-colors"
        :title="$t('common.reset')"
        @click="$emit('reset-unique')"
      >
        <span>{{ $t('dashboard.uniqueValue') || 'Unique' }}:</span>
        <span class="cs-mono text-(--cs-accent-green)">{{ step }}</span>
      </button>
      <span>{{ $t('dashboard.raw') || 'Raw' }}: <span class="cs-mono">{{ rawValue }} / {{ maxValue }}</span></span>
    </div>
  </div>
</template>

<script setup>
import { computed } from 'vue'

defineEmits(['reset-unique'])

const props = defineProps({
  label: { type: String, default: 'Trigger' },
  rawValue: { type: Number, default: 0 },
  maxValue: { type: Number, default: 255 },
  step: { type: Number, default: 0 },
  barColor: { type: String, default: '#4f8cff' },
})

const percentage = computed(() => {
  if (props.maxValue === 0) return 0
  return (props.rawValue / props.maxValue) * 100
})

const isTailwindColor = computed(() => {
  return props.barColor.startsWith('bg-') || props.barColor.startsWith('text-')
})

const resolvedColor = computed(() => {
  if (isTailwindColor.value) {
    // Extract var name from bg-(--cs-accent-blue) or similar
    const match = props.barColor.match(/\((--cs-[^)]+)\)/)
    if (match) {
      return `var(${match[1]})`
    }
    return '' // Fallback for pure tailwind classes like bg-blue-500
  }
  return props.barColor
})
</script>
