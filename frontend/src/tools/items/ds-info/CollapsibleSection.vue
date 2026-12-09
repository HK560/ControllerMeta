<template>
  <section class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card) overflow-hidden">
    <button
      type="button"
      @click="expanded = !expanded"
      class="w-full px-4 py-3 flex items-center justify-between border-b border-(--cs-border)/70 hover:bg-(--cs-bg-card-hover)/50 transition-colors"
    >
      <span class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
        {{ title }}
      </span>
      <ChevronDown
        class="w-4 h-4 text-(--cs-text-secondary) transition-transform"
        :class="{ 'rotate-180': expanded }"
      />
    </button>

    <div v-show="expanded">
      <slot />
    </div>
  </section>
</template>

<script setup lang="ts">
import { ref } from 'vue'
import { ChevronDown } from 'lucide-vue-next'

const props = withDefaults(defineProps<{
  title: string
  defaultExpanded?: boolean
}>(), {
  defaultExpanded: true,
})

const expanded = ref(props.defaultExpanded)
</script>
