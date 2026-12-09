<template>
  <div class="h-full flex flex-col">
    <div class="flex items-center justify-between mb-2 shrink-0">
       <div class="text-(--cs-accent-primary) font-bold text-sm uppercase">
        {{ $t('debug.raw_hid_axes') }}
      </div>
      <div class="text-[10px] text-(--cs-text-secondary)">
        {{ axes.length }} {{ $t('debug.items') }}
      </div>
    </div>
    
    <div class="flex-1 overflow-y-auto max-h-[300px] bg-(--cs-bg-primary)/60 rounded-xl p-3 text-[10px] shadow-inner border border-(--cs-border)/50">
      <div v-if="axes.length === 0" class="text-(--cs-text-secondary) italic text-center py-4">
        {{ $t('debug.no_axis_data') }}
      </div>
      <div v-for="(ax, i) in axes" :key="i" class="mb-1 border-b border-(--cs-border)/30 pb-1 last:border-0">
        <div class="flex justify-between text-(--cs-text-secondary) cs-mono">
          <span>Pg:0x{{ ax.page.toString(16).padStart(2,'0') }}</span>
          <span>Us:0x{{ ax.usage.toString(16).padStart(2,'0') }}</span>
        </div>
        <div class="flex justify-between items-center text-(--cs-text-primary) cs-mono">
          <span>Raw: {{ ax.raw }}</span>
          <span class="text-(--cs-accent-green) font-bold">{{ ax.norm.toFixed(5) }}</span>
        </div>
        <div class="text-[9px] text-(--cs-text-secondary) opacity-70 cs-mono">
          Range: [{{ ax.min }}..{{ ax.max }}] {{ ax.bits }}bit
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
defineProps({
  axes: { type: Array, default: () => [] }
})
</script>
