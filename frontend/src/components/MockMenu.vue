<template>
  <div class="flex items-center gap-2 bg-(--cs-bg-card) border-(--cs-border) rounded-lg px-3 py-1 shadow-sm">
    <span class="text-[10px] font-bold text-(--cs-text-secondary) uppercase tracking-wider whitespace-nowrap">
      {{ $t('mock.select_profile') }}:
    </span>
    <CsSelect 
      :modelValue="activeProfileId"
      @update:modelValue="$emit('select', $event)"
      :options="options"
      class="min-w-[140px]"
      size="sm"
    />
  </div>
</template>

<script setup>
import { computed } from 'vue'
import { MOCK_PROFILES } from '../utils/MockManager'
import CsSelect from './CsSelect.vue'

defineProps({
  activeProfileId: String
})

defineEmits(['select'])

const profiles = Object.values(MOCK_PROFILES)
const options = computed(() => profiles.map(p => ({
  label: p.deviceName,
  value: p.id
})))
</script>

<style scoped>
.no-scrollbar::-webkit-scrollbar {
  display: none;
}
.no-scrollbar {
  -ms-overflow-style: none;
  scrollbar-width: none;
}
</style>
