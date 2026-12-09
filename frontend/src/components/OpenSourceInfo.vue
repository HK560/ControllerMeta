<template>
  <div class="open-source-info">
    <div class="cs-card p-5 rounded-2xl border border-(--cs-border) shadow-sm">
      <details class="group">
        <summary class="flex items-center justify-between cursor-pointer list-none outline-none">
          <div class="flex items-center gap-2">
            <Info class="h-5 w-5 text-(--cs-text-primary)" />
            <h3 class="text-sm font-bold text-(--cs-text-primary)">{{ t('open_source.title') }}</h3>
          </div>
          <ChevronDown class="h-5 w-5 text-(--cs-text-secondary) transition-transform duration-300 group-open:rotate-180" />
        </summary>
        
        <div class="mt-4 pt-4 border-t border-(--cs-border)">
          <pre class="bg-(--cs-bg-primary) p-4 rounded-xl text-xs md:text-sm text-(--cs-text-secondary) font-mono whitespace-pre-wrap overflow-auto max-h-96 border border-(--cs-border) leading-relaxed">
{{ noticeText }}
          </pre>
        </div>
      </details>
    </div>
  </div>
</template>

<script setup lang="ts">
import { Info, ChevronDown } from 'lucide-vue-next'
import { computed } from 'vue'
import { useI18n } from 'vue-i18n'

const { t } = useI18n()
const noticeText = computed(() => t('open_source.notice'))
</script>

<style scoped>
/* 隐藏默认的 details 箭头 */
details summary::-webkit-details-marker {
  display: none;
}
</style>
