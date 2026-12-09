<template>
  <OverlayScaleStage :base-width="stageWidth" :base-height="stageHeight">
    <div
      class="cm-overlay cm-overlay--buttons button-overlay-root"
      :data-align="options.align"
      :style="urlOverrideStyle"
    >
      <div class="cm-button-container button-overlay-container">
        <TransitionGroup
          name="button-token-list"
          tag="div"
          class="cm-button-list flex flex-wrap items-start gap-3"
          :class="alignJustifyClass"
        >
          <ButtonToken
            v-for="item in activeKeys"
            :key="item.token.key"
            :token="item.token"
            :value-percent="item.valuePercent"
            high-opacity
          />
        </TransitionGroup>
      </div>
    </div>
  </OverlayScaleStage>
</template>

<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import { state } from '../composables/useAppState'
import ButtonToken from '../components/ButtonToken.vue'
import OverlayScaleStage from '../components/OverlayScaleStage.vue'
import { getDesktopOverlayTemplate } from '../utils/overlayTemplates'
import { resolveButtonOverlayOptions } from '../utils/overlayParamSchemas'
import {
  getPressedButtonTokens,
  getTriggerToken,
  resolveControllerLayout,
  type ButtonTokenPresentation,
} from '../utils/buttonPresentation'

interface CurrentToken {
  readonly token: ButtonTokenPresentation
  readonly valuePercent?: number
}

// 严格保持模板设定的 640:180 (32:9) 宽高比，同时维持原有 117px 逻辑高度下的舒适按钮字号。
const buttonTemplate = getDesktopOverlayTemplate('buttons')
const options = resolveButtonOverlayOptions(window.location.href)
const alignJustifyClass = computed(() => {
  if (options.align === 'center') return 'justify-center'
  if (options.align === 'right') return 'justify-end'
  return 'justify-start'
})
// 通过内部 --cm-url-* 变量注入 URL 参数，确保 OBS Custom CSS 的 --cm-btn-* 始终优先（无需 !important）
const urlOverrideStyle = computed<Record<string, string>>(() => {
  const style: Record<string, string> = {}
  if (options.gap !== null) style['--cm-url-btn-gap'] = `${options.gap}px`
  if (options.opacity !== null) style['--cm-url-btn-opacity'] = String(options.opacity)
  return style
})
const stageHeight = 117
const stageWidth = Math.round((buttonTemplate.defaultWidth / buttonTemplate.defaultHeight) * stageHeight)

const currentLayout = computed(() => resolveControllerLayout(
  state.layoutType,
  state.profileName,
  state.deviceName,
))

// 维护一个按时间顺序按下的按键队列
const activeKeys = ref<CurrentToken[]>([])

function normalizedTriggerPercent(value: number): number {
  if (!Number.isFinite(value)) {
    return 0
  }
  return Math.min(100, Math.max(0, value * 100))
}

// 深度监听 buttons, triggerL, triggerR，维护 activeKeys 队列
watch(
  () => [state.buttons, state.triggerL, state.triggerR, currentLayout.value],
  ([buttonsVal, triggerLVal, triggerRVal, layoutVal]) => {
    const buttons = buttonsVal as number
    const triggerL = triggerLVal as number
    const triggerR = triggerRVal as number
    const layout = layoutVal as any

    // 1. 获取当前所有处于按下状态的按键 Token 列表
    const rawTokens = getPressedButtonTokens(buttons, layout)
    const currentList: CurrentToken[] = rawTokens.map(token => ({ token }))

    if (triggerL > 0) {
      currentList.push({
        token: getTriggerToken('left', layout),
        valuePercent: normalizedTriggerPercent(triggerL),
      })
    }
    if (triggerR > 0) {
      currentList.push({
        token: getTriggerToken('right', layout),
        valuePercent: normalizedTriggerPercent(triggerR),
      })
    }

    const currentKeysSet = new Set(currentList.map(item => item.token.key))

    // 2. 过滤掉已经松开的按键
    activeKeys.value = activeKeys.value.filter(item => currentKeysSet.has(item.token.key))

    // 3. 追加新按下的按键
    const existingKeysSet = new Set(activeKeys.value.map(item => item.token.key))
    for (const item of currentList) {
      if (!existingKeysSet.has(item.token.key)) {
        activeKeys.value.push(item)
      }
    }

    // 4. 更新仍在按下的按键的数据（如扳机的模拟百分比量）
    for (const activeItem of activeKeys.value) {
      const match = currentList.find(item => item.token.key === activeItem.token.key)
      if (match) {
        (activeItem as any).valuePercent = match.valuePercent
      }
    }
  },
  { immediate: true }
)
</script>

<style>
.cm-overlay--buttons.button-overlay-root {
  width: 100%;
  height: 100%;
  display: flex;
  align-items: flex-start;
  justify-content: flex-start;
  overflow: hidden;
  padding: var(--cm-btn-padding, 0px);
}

.cm-overlay--buttons .button-overlay-container {
  width: 100%;
  display: flex;
  align-items: flex-start;
  justify-content: flex-start;
  min-height: 50px;
}

:where(.cm-overlay--buttons[data-align="center"] .button-overlay-container) {
  justify-content: center;
}

:where(.cm-overlay--buttons[data-align="right"] .button-overlay-container) {
  justify-content: flex-end;
}

.cm-overlay--buttons .cm-button-list {
  width: 100%;
  gap: var(--cm-btn-gap, var(--cm-url-btn-gap, 12px));
}

/* 默认保留 ButtonToken 按 tone/kind 区分的配色；OBS Custom CSS 可直接覆盖 .cm-button-token 或按 [data-tone] / [data-kind] 精细定制 */
.cm-overlay--buttons .cm-button-token {
  opacity: var(--cm-btn-opacity, var(--cm-url-btn-opacity, 1));
}

/* 微动画动效：按下按键时缩放淡入，松开时缩放淡出 */
.cm-overlay--buttons .button-token-list-enter-active,
.cm-overlay--buttons .button-token-list-leave-active {
  transition: all 0.1s cubic-bezier(0.34, 1.56, 0.64, 1);
}

.cm-overlay--buttons .button-token-list-enter-from,
.cm-overlay--buttons .button-token-list-leave-to {
  opacity: 0;
  transform: scale(0.7) translateY(4px);
}
</style>
