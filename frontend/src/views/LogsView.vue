<template>
  <div class="h-full flex flex-col gap-4 overflow-hidden">
    <!-- Header -->
    <header class="cs-card flex flex-wrap items-center justify-between gap-4 p-4 shrink-0">
      <div class="flex min-w-0 items-center gap-4">
        <FileCode2 class="h-7 w-7 text-(--cs-accent-blue) shrink-0 ml-1" />
        <div class="min-w-0">
          <h1 class="text-base font-bold tracking-tight text-(--cs-text-primary)">
            {{ $t('logs.title') }}
          </h1>
          <p class="mt-1 text-xs text-(--cs-text-secondary)">
            {{ $t('logs.description') }}
          </p>
        </div>
      </div>

      <!-- Actions / Controls -->
      <div class="flex items-center gap-4">
        <div class="flex items-center gap-3">
          <span class="text-xs text-(--cs-text-secondary) cs-mono select-none">
            {{ displayCount }} {{ $t('logs.entries') }}
          </span>

          <CsSelect 
            :modelValue="displayLimit"
            @update:modelValue="displayLimit = $event"
            :options="[
              { label: $t('logs.display_100'), value: 100 },
              { label: $t('logs.display_200'), value: 200 },
              { label: $t('logs.display_500'), value: 500 },
              { label: $t('logs.display_all'), value: 0 }
            ]"
            class="w-36" 
          />
        </div>

        <div class="flex items-center gap-2 border-l border-(--cs-border) pl-4">
          <button data-gp-focusable @click="togglePause"
            class="px-4 py-2 rounded-xl flex items-center gap-2 transition-all font-bold text-xs uppercase tracking-wider cursor-pointer"
            :class="!isPaused
              ? 'bg-(--cs-accent-red) text-white shadow-lg shadow-red-900/20'
              : 'bg-(--cs-accent-blue) text-white shadow-lg shadow-blue-900/20'">
            <div class="w-2 h-2 rounded-full" :class="!isPaused ? 'bg-white animate-pulse' : 'bg-white/50'"></div>
            {{ !isPaused ? $t('logs.pause') : $t('logs.resume') }}
          </button>

          <button data-gp-focusable @click="handleClear"
            class="px-3 py-2 text-xs font-bold uppercase tracking-wider bg-(--cs-bg-primary)/60 rounded-xl border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center gap-2 cursor-pointer">
            <Trash2 class="h-3.5 w-3.5" />
            {{ $t('logs.clear_logs') }}
          </button>
        </div>
      </div>
    </header>

    <!-- 下方独立事件流窗口 -->
    <div class="flex-1 cs-card flex flex-col overflow-hidden p-0 min-h-0">
      <HistoryLog 
        :history="history" 
        :display-limit="displayLimit"
        :is-paused="isPaused"
        class="h-full"
      />
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, computed, watch } from 'vue'
import { FileCode2, Trash2 } from 'lucide-vue-next'
import CsSelect from '../components/CsSelect.vue'
import HistoryLog from '../components/HistoryLog.vue'

const props = withDefaults(defineProps<{
  history?: any[]
}>(), {
  history: () => []
})

const emit = defineEmits<{
  (e: 'clear'): void
}>()

const displayLimit = ref(0)
const isPaused = ref(false)
const frozenCount = ref(0)

function togglePause() {
  isPaused.value = !isPaused.value
  if (isPaused.value) {
    frozenCount.value = props.history.length
  }
}

function handleClear() {
  frozenCount.value = 0
  emit('clear')
}

watch(() => props.history.length, (newLen) => {
  if (newLen === 0) {
    frozenCount.value = 0
  }
})

const displayCount = computed(() => {
  return isPaused.value ? frozenCount.value : props.history.length
})
</script>
