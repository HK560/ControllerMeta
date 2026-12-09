<template>
  <!-- 覆盖层视图：圆形摇杆轨迹，背景完全透明，供 OBS Browser Source 采集 -->
  <!-- URL params: #overlay?l → 仅左摇杆, #overlay?r → 仅右摇杆, #overlay → 两个 -->
  <OverlayScaleStage :base-width="stageWidth" :base-height="stageHeight">
    <div
      class="cm-overlay cm-overlay--sticks overlay-root"
      :class="singleMode ? 'single' : 'dual'"
      :style="urlOverrideStyle"
    >
      <StickOverlay
        v-if="showLeft"
        :points="leftStickBatch"
        :maxPoints="maxPoints"
        :resetSignal="resetSignal"
        :label="options.showLabel ? 'L' : ''"
        class="cm-stick-item overlay-stick"
      />
      <StickOverlay
        v-if="showRight"
        :points="rightStickBatch"
        :maxPoints="maxPoints"
        :resetSignal="resetSignal"
        :label="options.showLabel ? 'R' : ''"
        class="cm-stick-item overlay-stick"
      />
    </div>
  </OverlayScaleStage>
</template>

<script setup>
import { computed } from 'vue'
import OverlayScaleStage from '../components/OverlayScaleStage.vue'
import StickOverlay from '../components/StickOverlay.vue'
import { getDesktopOverlayTemplate } from '../utils/overlayTemplates'
import { resolveSticksOverlayOptions } from '../utils/overlayParamSchemas'

defineProps({
  leftStickBatch:  { type: Array,  default: () => [] },
  rightStickBatch: { type: Array,  default: () => [] },
  maxPoints:       { type: Number, default: 2500 },
  resetSignal:     { type: Number, default: 0 }
})

// #overlay?l → 只显示左摇杆
// #overlay?r → 只显示右摇杆
// #overlay   → 显示两个摇杆
const options = resolveSticksOverlayOptions(window.location.href)
const showLeft = options.stickMode !== 'right'
const showRight = options.stickMode !== 'left'
const singleMode = options.stickMode === 'left' || options.stickMode === 'right'

const urlOverrideStyle = computed(() => {
  const style = {}
  // 通过内部 --cm-url-* 变量注入 URL 参数，确保 OBS Custom CSS 中的 --cm-stick-* 始终拥有更高优先级（无需 !important）
  if (options.transparentBg) style['--cm-url-stick-bg'] = 'transparent'
  if (options.dotSize !== null) style['--cm-url-stick-dot-size'] = `${options.dotSize}px`
  if (options.trailSize !== null) style['--cm-url-stick-trail-size'] = `${options.trailSize}px`
  if (options.dotColor) style['--cm-url-stick-dot'] = options.dotColor
  if (options.dotGlow) style['--cm-url-stick-dot-glow'] = options.dotGlow
  if (options.trailColor) style['--cm-url-stick-trail'] = options.trailColor
  return style
})

const sticksTemplate = getDesktopOverlayTemplate('sticks')
const stageHeight = sticksTemplate.defaultHeight
const stageWidth = singleMode ? sticksTemplate.defaultHeight : sticksTemplate.defaultWidth
</script>

<style>
.cm-overlay--sticks.overlay-root {
  width: 100%;
  height: 100%;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: var(--cm-sticks-gap, 16px);
  overflow: hidden;
}

.cm-overlay--sticks .overlay-stick {
  width: var(--cm-sticks-size, 352px);
  flex-shrink: 0;
}

.cm-overlay--sticks.single .overlay-stick {
  width: var(--cm-sticks-single-size, 420px);
}
</style>
