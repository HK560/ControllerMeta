<template>
  <!-- 覆盖层等比缩放舞台：按模板设定尺寸与宽高比自动适配当前视口（OBS 浏览器源 / 桌面悬浮窗 / 预览 iframe） -->
  <div
    ref="viewportRef"
    class="cm-overlay-viewport"
    :style="viewportStyle"
  >
    <div
      class="cm-overlay-stage"
      :style="stageStyle"
    >
      <slot :scale="scale" />
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import { computeOverlayStageScale } from '../utils/overlayStage'

const props = withDefaults(defineProps<{
  /** 设计基准宽度（px） */
  baseWidth: number
  /** 设计基准高度（px） */
  baseHeight: number
}>(), {})

const viewportRef = ref<HTMLElement | null>(null)
const scale = ref(1)
let resizeObserver: ResizeObserver | null = null

function updateScale() {
  const el = viewportRef.value
  const viewportWidth = el?.clientWidth || window.innerWidth
  const viewportHeight = el?.clientHeight || window.innerHeight
  scale.value = computeOverlayStageScale(
    viewportWidth,
    viewportHeight,
    props.baseWidth,
    props.baseHeight,
  )
}

const viewportStyle = computed(() => ({
  '--cm-overlay-scale': String(scale.value),
}))

const stageStyle = computed(() => ({
  width: `${props.baseWidth}px`,
  height: `${props.baseHeight}px`,
  transform: `scale(${scale.value})`,
}))

watch(
  () => [props.baseWidth, props.baseHeight],
  () => {
    updateScale()
  },
)

onMounted(() => {
  updateScale()
  window.addEventListener('resize', updateScale)

  if (viewportRef.value && typeof ResizeObserver !== 'undefined') {
    resizeObserver = new ResizeObserver(() => {
      updateScale()
    })
    resizeObserver.observe(viewportRef.value)
  }
})

onBeforeUnmount(() => {
  window.removeEventListener('resize', updateScale)
  if (resizeObserver) {
    resizeObserver.disconnect()
    resizeObserver = null
  }
})
</script>

<style>
.cm-overlay-viewport {
  position: fixed;
  inset: 0;
  width: 100%;
  height: 100%;
  display: flex;
  align-items: center;
  justify-content: center;
  overflow: hidden;
}

.cm-overlay-stage {
  position: relative;
  flex-shrink: 0;
  transform-origin: center center;
  overflow: hidden;
}
</style>
