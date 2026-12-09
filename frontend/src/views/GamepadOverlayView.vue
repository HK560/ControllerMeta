<template>
  <!-- 外部覆盖层：完整手柄布局，背景透明，自动检测手柄类型 -->
  <div class="cm-overlay cm-overlay--gamepad gamepad-overlay-root">
    <div class="cm-gamepad-stage gamepad-overlay-stage">
      <GamepadVisualizer
        :hideStatusBar="true"
        :overlayMode="true"
        :buttons="buttons"
        :leftStickX="leftStickX"
        :leftStickY="leftStickY"
        :rightStickX="rightStickX"
        :rightStickY="rightStickY"
        :profileName="profileName"
        :triggerL="triggerL"
        :triggerR="triggerR"
        :layoutType="layoutType"
        :touchpad="touchpad"
        :triggerStopL="triggerStopL"
        :triggerStopR="triggerStopR"
      />
    </div>
  </div>
</template>

<script setup>
import GamepadVisualizer from '../components/GamepadVisualizer.vue'

defineProps({
  buttons:      { type: Number, default: 0 },
  leftStickX:   { type: Number, default: 0 },
  leftStickY:   { type: Number, default: 0 },
  rightStickX:  { type: Number, default: 0 },
  rightStickY:  { type: Number, default: 0 },
  profileName:  { type: String, default: '' },
  triggerL:     { type: Number, default: 0 },
  triggerR:     { type: Number, default: 0 },
  layoutType:   { type: String, default: '' },
  touchpad:     { type: Array, default: () => [] },
  triggerStopL: { type: Number, default: undefined },
  triggerStopR: { type: Number, default: undefined },
})
</script>

<style>
.cm-overlay--gamepad.gamepad-overlay-root {
  width: 100vw;
  height: 100vh;
  display: flex;
  align-items: center;
  justify-content: center;
  overflow: hidden;
}

.cm-overlay--gamepad .gamepad-overlay-stage {
  position: relative;
  isolation: isolate;
  width: min(100vw, calc(100vh * 5 / 3));
  height: min(100vh, calc(100vw * 3 / 5));
}

/* 去除内边距，让 SVG 撑满容器 */
.cm-overlay--gamepad .gamepad-overlay-stage .gamepad-viz {
  position: relative;
  z-index: 1;
  padding: 0;
  width: 100%;
  height: 100%;
}

/* SVG 按比例填满视口（等效 object-fit: contain） */
.cm-overlay--gamepad .gamepad-overlay-stage .gamepad-viz > svg {
  max-width: 100%;
  max-height: 100%;
  width: 100%;
  height: 100%;
}
</style>
