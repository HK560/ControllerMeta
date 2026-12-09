<template>
  <SpringCheck
    v-bind="$attrs"
    :model-value="modelValue"
    :label="label"
    :disabled="disabled"
    :fill-color="resolvedFillColor"
    :box-size="boxSize"
    :box-radius="boxRadius"
    :font-size="fontSize"
    strike="none"
    @update:model-value="val => emit('update:modelValue', val)"
    @change="val => emit('change', val)"
  >
    <slot />
  </SpringCheck>
</template>

<script setup lang="ts">
import { computed } from 'vue'
import SpringCheck from './SpringCheck.vue'

defineOptions({
  inheritAttrs: false
})

const props = withDefaults(
  defineProps<{
    modelValue?: boolean
    label?: string
    disabled?: boolean
    color?: string
    boxSize?: number
    boxRadius?: number
    fontSize?: number
  }>(),
  {
    modelValue: false,
    label: '',
    disabled: false,
    color: 'blue',
    boxSize: 18,
    boxRadius: 5,
    fontSize: 12
  }
)

const emit = defineEmits<{
  'update:modelValue': [value: boolean]
  change: [checked: boolean]
}>()

const COLOR_MAP: Record<string, string> = {
  blue: 'var(--cs-accent-blue)',
  purple: 'var(--cs-accent-purple)',
  orange: 'var(--cs-accent-orange)',
  red: 'var(--cs-accent-red)',
  green: 'var(--cs-accent-green)'
}

const resolvedFillColor = computed(() => {
  return COLOR_MAP[props.color] || props.color || 'var(--cs-accent-blue)'
})
</script>

