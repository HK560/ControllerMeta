<script setup lang="ts">
import { computed } from 'vue'

import type { ButtonTokenPresentation } from '../utils/buttonPresentation'

const props = withDefaults(defineProps<{
  token: ButtonTokenPresentation
  valuePercent?: number
  compact?: boolean
  highOpacity?: boolean
}>(), {
  valuePercent: undefined,
  compact: false,
  highOpacity: false,
})

const kindClassMap: Record<ButtonTokenPresentation['kind'], string> = {
  face: 'size-10 rounded-full justify-center px-0',
  dpad: 'min-w-10 h-9 rounded-xl justify-center px-2.5',
  shoulder: 'min-w-16 h-9 rounded-full justify-center px-4',
  trigger: 'min-w-16 h-9 rounded-full justify-center px-4',
  stick: 'min-w-10 h-9 rounded-xl justify-center px-3',
  system: 'min-w-10 h-9 rounded-xl justify-center px-3',
  extra: 'min-w-10 h-9 rounded-xl justify-center px-3',
}

const compactKindClassMap: Record<ButtonTokenPresentation['kind'], string> = {
  face: 'size-7 rounded-full justify-center px-0',
  dpad: 'min-w-7 h-7 rounded-lg justify-center px-2',
  shoulder: 'min-w-10 h-7 rounded-full justify-center px-2.5',
  trigger: 'min-w-10 h-7 rounded-full justify-center px-2.5',
  stick: 'min-w-7 h-7 rounded-lg justify-center px-2',
  system: 'min-w-7 h-7 rounded-lg justify-center px-2',
  extra: 'min-w-7 h-7 rounded-lg justify-center px-2',
}

const toneClassMap = computed<Record<ButtonTokenPresentation['tone'], string>>(() => {
  if (props.highOpacity) {
    return {
      blue: 'border-(--cs-accent-blue)/80 bg-(--cs-bg-primary) text-(--cs-accent-blue)',
      green: 'border-(--cs-accent-green)/80 bg-(--cs-bg-primary) text-(--cs-accent-green)',
      red: 'border-(--cs-accent-red)/80 bg-(--cs-bg-primary) text-(--cs-accent-red)',
      orange: 'border-(--cs-accent-orange)/80 bg-(--cs-bg-primary) text-(--cs-accent-orange)',
      purple: 'border-(--cs-accent-purple)/80 bg-(--cs-bg-primary) text-(--cs-accent-purple)',
      neutral: 'border-(--cs-border)/80 bg-(--cs-bg-primary) text-(--cs-text-primary)',
    }
  }
  return {
    blue: 'border-(--cs-accent-blue)/45 bg-(--cs-accent-blue)/15 text-(--cs-accent-blue)',
    green: 'border-(--cs-accent-green)/45 bg-(--cs-accent-green)/15 text-(--cs-accent-green)',
    red: 'border-(--cs-accent-red)/45 bg-(--cs-accent-red)/15 text-(--cs-accent-red)',
    orange: 'border-(--cs-accent-orange)/45 bg-(--cs-accent-orange)/15 text-(--cs-accent-orange)',
    purple: 'border-(--cs-accent-purple)/45 bg-(--cs-accent-purple)/15 text-(--cs-accent-purple)',
    neutral: 'border-(--cs-border) bg-(--cs-bg-primary)/70 text-(--cs-text-primary)',
  }
})

const resolvedToneClass = computed(() => {
  const o = props.highOpacity
  if (props.token.tone !== 'neutral') {
    return toneClassMap.value[props.token.tone]
  }
  switch (props.token.kind) {
    case 'dpad':
      return o
        ? 'border-(--cs-accent-purple)/80 bg-(--cs-bg-primary) text-(--cs-accent-purple)'
        : 'border-(--cs-accent-purple)/35 bg-(--cs-accent-purple)/12 text-(--cs-accent-purple)'
    case 'shoulder':
    case 'trigger':
      return o
        ? 'border-(--cs-accent-blue)/80 bg-(--cs-bg-primary) text-(--cs-accent-blue)'
        : 'border-(--cs-accent-blue)/35 bg-(--cs-accent-blue)/12 text-(--cs-accent-blue)'
    default:
      return toneClassMap.value.neutral
  }
})

const displayedPercent = computed(() => {
  if (props.valuePercent === undefined || !Number.isFinite(props.valuePercent)) {
    return null
  }
  return Math.round(Math.min(100, Math.max(0, props.valuePercent)))
})

const isPlayStationSymbol = computed(() => {
  return ['×', '○', '□', '△'].includes(props.token.label)
})
</script>

<template>
  <span
    data-button-token
    :data-kind="token.kind"
    :data-tone="token.tone"
    class="cm-button-token inline-flex shrink-0 items-center gap-2 border font-bold leading-none shadow-sm transition-colors"
    :class="[
      compact ? compactKindClassMap[token.kind] : kindClassMap[token.kind],
      resolvedToneClass,
      compact ? 'text-[10px]' : 'text-xs',
    ]"
  >
    <span v-if="!isPlayStationSymbol">{{ token.label }}</span>
    <span v-else class="flex items-center justify-center shrink-0" :class="compact ? 'size-3.5' : 'size-5'">
      <!-- 叉 (×) -->
      <svg v-if="token.label === '×'" class="w-full h-full" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="3.5" stroke-linecap="round" stroke-linejoin="round">
        <line x1="18" y1="6" x2="6" y2="18"></line>
        <line x1="6" y1="6" x2="18" y2="18"></line>
      </svg>
      <!-- 圆 (○) -->
      <svg v-else-if="token.label === '○'" class="w-full h-full" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="3.5">
        <circle cx="12" cy="12" r="8.5"></circle>
      </svg>
      <!-- 方 (□) -->
      <svg v-else-if="token.label === '□'" class="w-full h-full" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="3.5" stroke-linecap="round" stroke-linejoin="round">
        <rect x="4.5" y="4.5" width="15" height="15" rx="1"></rect>
      </svg>
      <!-- 三角 (△) -->
      <svg v-else-if="token.label === '△'" class="w-full h-full" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="3.5" stroke-linecap="round" stroke-linejoin="round">
        <polygon points="12 4.5 4 19 20 19"></polygon>
      </svg>
    </span>
    <!-- 暂时不显示扳机按压百分比 -->
    <!--
    <span
      v-if="token.kind === 'trigger' && !compact && displayedPercent !== null"
      class="cs-mono text-[10px] font-semibold opacity-70"
    >
      {{ displayedPercent }}%
    </span>
    -->
  </span>
</template>
