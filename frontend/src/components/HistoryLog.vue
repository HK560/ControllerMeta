<template>
  <div class="h-full flex flex-col text-[11px] select-text">
    <!-- Log Area -->
    <div ref="logContainer" @scroll="onScroll" class="flex-1 overflow-y-auto bg-(--cs-bg-primary)/60 shadow-inner relative cs-scrollbar">
      <div v-if="history.length === 0"
        class="absolute inset-0 flex flex-col items-center justify-center text-(--cs-text-secondary) italic opacity-50 pointer-events-none z-10">
        <ClipboardList class="h-12 w-12 mb-2 opacity-50" />
        {{ $t('logs.no_records') }}
      </div>

      <div :style="{ height: `${displayedHistory.length * ITEM_HEIGHT}px` }" class="relative w-full overflow-hidden">
        <div v-for="(entry, localIdx) in visibleItems" :key="entry.id"
          class="absolute left-0 right-0 grid grid-cols-[100px_1fr] gap-3 py-1.5 border-b border-(--cs-border)/20 hover:bg-(--cs-bg-card-hover) transition-colors group px-4 box-border items-center overflow-hidden"
          :style="{ top: `${entry.listIndex * ITEM_HEIGHT}px`, height: `${ITEM_HEIGHT}px` }">
          
          <!-- Timestamp -->
          <div class="text-(--cs-text-secondary) opacity-60 cs-mono text-[10px] truncate">
            {{ formatTime(entry.timestamp) }}
          </div>

          <!-- Content -->
          <div class="flex flex-col justify-center overflow-hidden whitespace-nowrap">
            <!-- Device Name On Change -->
            <div v-if="entry.isDeviceChanged"
              class="text-(--cs-accent-purple) font-bold flex shrink-0 items-center gap-1 mb-0.5">
              ▶ <span class="truncate" :title="entry.deviceName">{{ entry.deviceName }}</span>
            </div>

            <div class="flex items-center gap-x-3 overflow-hidden">
              <!-- Buttons -->
              <div v-if="entry.buttons !== 0" class="flex gap-1 shrink-0">
                <span class="text-(--cs-accent-blue)">{{ $t('logs.button_prefix') }}</span>
                <span class="text-(--cs-text-primary) cs-mono">0x{{
                  entry.buttons.toString(16).toUpperCase().padStart(8, '0') }}</span>
              </div>

              <!-- Sticks -->
              <div class="flex gap-2 text-(--cs-text-secondary) shrink-0">
                <span>L:<span :class="entry.lx !== 0 || entry.ly !== 0 ? 'text-(--cs-accent-green)' : ''"
                    class="cs-mono">{{ entry.lx.toFixed(5) }},{{ entry.ly.toFixed(5) }}</span></span>
                <span>R:<span :class="entry.rx !== 0 || entry.ry !== 0 ? 'text-(--cs-accent-green)' : ''"
                    class="cs-mono">{{ entry.rx.toFixed(5) }},{{ entry.ry.toFixed(5) }}</span></span>
              </div>

              <!-- Triggers -->
              <div class="flex gap-2 text-(--cs-text-secondary) shrink-0">
                <span>LT:<span :class="entry.lt > 0 ? 'text-(--cs-accent-blue)' : ''" class="cs-mono">{{ entry.lt }}</span></span>
                <span>RT:<span :class="entry.rt > 0 ? 'text-(--cs-accent-blue)' : ''" class="cs-mono">{{ entry.rt }}</span></span>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, watch, computed, nextTick } from 'vue'
import { ClipboardList } from 'lucide-vue-next'

const props = withDefaults(defineProps<{
  history?: any[]
  displayLimit?: number
  isPaused?: boolean
}>(), {
  history: () => [],
  displayLimit: 0,
  isPaused: false
})

const logContainer = ref<HTMLElement | null>(null)
const frozenHistory = ref<any[]>([])

watch(() => props.isPaused, (newVal) => {
  if (newVal) {
    frozenHistory.value = [...props.history]
  }
})

const displayedHistory = computed(() => {
  const source = props.isPaused ? frozenHistory.value : props.history
  const arr = [...source].reverse()
  if (props.displayLimit === 0) return arr
  return arr.slice(0, props.displayLimit)
})

const scrollStartIdx = ref(0)
const ITEM_HEIGHT = 42
const isAutoScroll = ref(true)

function onScroll(e: Event) {
  const target = e.target as HTMLElement
  const newStartIdx = Math.max(0, Math.floor(target.scrollTop / ITEM_HEIGHT) - 5)
  if (scrollStartIdx.value !== newStartIdx) {
    scrollStartIdx.value = newStartIdx
  }
  
  // Smart auto-scroll: if user is near the top, keep auto tracking
  isAutoScroll.value = target.scrollTop < 20
}

const visibleItems = computed(() => {
  const source = displayedHistory.value
  const total = source.length
  if (total === 0) return []

  const startIdx = scrollStartIdx.value
  const limit = 50 // Ensures enough items covered for screen height
  const endIdx = Math.min(total, startIdx + limit)

  const result = []
  for (let i = startIdx; i < endIdx; i++) {
    result.push({
      ...source[i],
      listIndex: i,
      isDeviceChanged: i === total - 1 || source[i + 1].deviceName !== source[i].deviceName
    })
  }
  return result
})

function formatTime(ts: number) {
  const d = new Date(ts)
  return d.toLocaleTimeString('en-GB', { hour12: false }) + '.' + d.getMilliseconds().toString().padStart(3, '0')
}

// Auto scroll to top smoothly when history gets appended
watch(() => props.history.length, async () => {
  if (props.isPaused) return
  if (isAutoScroll.value && logContainer.value) {
    await nextTick()
    logContainer.value.scrollTop = 0
  }
})
</script>

<style scoped>
::-webkit-scrollbar {
  width: 8px;
}

::-webkit-scrollbar-thumb {
  background: var(--cs-border);
  border-radius: 4px;
}

::-webkit-scrollbar-thumb:hover {
  background: var(--cs-accent-blue);
}
</style>
