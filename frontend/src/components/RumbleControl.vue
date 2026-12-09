<template>
  <div class="rumble-control relative">
    <!-- Advanced Rumble Testing View -->
    <AdvancedRumbleControl
      v-if="viewMode === 'advanced'"
      ref="advancedRef"
      :gripEnabled="gripEnabled"
      :triggerEnabled="triggerEnabled"
      @back="exitAdvancedMode"
      @rumble="handleAdvancedRumble"
    />

    <!-- Basic Rumble Testing View -->
    <div v-else>
      <div class="flex items-center justify-between mb-3">
        <h4 class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">{{ $t('vibration.title') }}</h4>
        <SquishSwitch
          data-gp-focusable
          size="sm"
          v-model="linkageEnabled"
          :label="$t('vibration.linkage')"
          @change="toggleLinkage"
        />
      </div>

      <div class="mb-3 flex flex-wrap gap-x-4 gap-y-2">
        <CsCheckbox data-gp-focusable :model-value="gripEnabledLocal && features.gripRumble !== false"
          :disabled="features.gripRumble === false" @update:model-value="gripEnabledLocal = $event" @change="handleChannelChange" color="blue"
          :label="$t('vibration.grip_channel')" />
        <CsTooltip v-if="showTriggerChannelCheckbox" :text="triggerChannelTooltip" position="top">
          <CsCheckbox data-gp-focusable :model-value="triggerEnabledLocal && canTriggerRumble" :disabled="!canTriggerRumble"
            @update:model-value="triggerEnabledLocal = $event" @change="handleChannelChange" color="blue"
            :label="$t('vibration.trigger_channel')" />
        </CsTooltip>
      </div>
      <p v-if="features.rumbleReason === 'unconfirmed'" class="mb-3 text-[11px] leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.unconfirmed') }}</p>
      <p v-else-if="features.rumbleReason === 'gameinput_runtime_unsupported'"
        class="mb-3 text-[11px] leading-relaxed text-(--cs-text-secondary)">
        <span>{{ $t('feature_availability.gameinput_runtime_unsupported') }}</span><a data-gp-focusable
          href="#" class="ml-1 cursor-pointer text-(--cs-accent-blue) underline-offset-2 hover:underline"
          @click.prevent="openGameInputDocs">{{ $t('feature_availability.gameinput_runtime_unsupported_more') }}</a>
      </p>
      <p v-else-if="!canTriggerRumble && isGameInputMode" class="mb-3 text-[11px] leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.gameinput_trigger_unavailable') }}</p>
      <p v-else-if="!canTriggerRumble && state.layoutType === 'xbox'" class="mb-3 text-[11px] leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.trigger_unavailable') }}</p>
      <p v-else-if="features.leftTriggerRumble === false && features.rightTriggerRumble !== false" class="mb-3 text-[11px] text-(--cs-text-secondary)">{{ $t('feature_availability.left_trigger_unavailable') }}</p>
      <p v-else-if="features.rightTriggerRumble === false && features.leftTriggerRumble !== false" class="mb-3 text-[11px] text-(--cs-text-secondary)">{{ $t('feature_availability.right_trigger_unavailable') }}</p>

      <p v-if="features.gripRumble === false" class="mb-3 text-[11px] leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.grip_unavailable') }}</p>
      <div class="space-y-3">
        <!-- Left Motor -->
        <div>
          <div class="flex items-center justify-between mb-1">
            <span class="text-[11px] text-(--cs-text-secondary)">{{ $t('vibration.left_motor') }}</span>
            <span class="cs-mono text-[11px] text-(--cs-accent-purple)">{{ leftMotor }}</span>
          </div>
          <input data-gp-focusable type="range" min="0" max="65535" v-model.number="leftMotor" @input="sendRumble"
            :disabled="linkageEnabled" class="cs-slider cs-slider-purple"
            :style="{ background: `linear-gradient(90deg, var(--cs-accent-purple) ${(leftMotor / 65535) * 100}%, var(--cs-border) ${(leftMotor / 65535) * 100}%)` }" />
        </div>

        <!-- Right Motor -->
        <div>
          <div class="flex items-center justify-between mb-1">
            <span class="text-[11px] text-(--cs-text-secondary)">{{ $t('vibration.right_motor') }}</span>
            <span class="cs-mono text-[11px] text-(--cs-accent-orange)">{{ rightMotor }}</span>
          </div>
          <input data-gp-focusable type="range" min="0" max="65535" v-model.number="rightMotor" @input="sendRumble"
            :disabled="linkageEnabled" class="cs-slider cs-slider-orange"
            :style="{ background: `linear-gradient(90deg, var(--cs-accent-orange) ${(rightMotor / 65535) * 100}%, var(--cs-border) ${(rightMotor / 65535) * 100}%)` }" />
        </div>

        <!-- Quick actions (Row 1) -->
        <div class="flex gap-2 pt-1">
          <button data-gp-focusable @click="stopRumble" :disabled="linkageEnabled"
            class="flex-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary)/60 text-(--cs-text-secondary) hover:text-(--cs-accent-red) border border-(--cs-border) transition-colors disabled:opacity-50 disabled:cursor-not-allowed cursor-pointer">
            <Ban class="h-3 w-3 inline-block mr-1" />
            {{ $t('vibration.stop_all') }}
          </button>

          <button data-gp-focusable @click="testRumble" :disabled="linkageEnabled"
            class="flex-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary)/60 text-(--cs-text-secondary) hover:text-(--cs-accent-green) border border-(--cs-border) transition-colors disabled:opacity-50 disabled:cursor-not-allowed cursor-pointer">
            <Zap class="h-3 w-3 inline-block mr-1" />
            {{ $t('vibration.test_pulse') }}
          </button>
        </div>

        <!-- 游戏模拟与高级测试入口 -->
        <div class="flex gap-2">
          <button data-gp-focusable @click="runGameSim" :disabled="linkageEnabled"
            class="flex-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary)/60 text-(--cs-text-secondary) hover:text-(--cs-accent-blue) border border-(--cs-border) transition-colors disabled:opacity-50 disabled:cursor-not-allowed cursor-pointer">
            <Gamepad2 class="h-3 w-3 inline-block mr-1" />
            {{ $t('vibration.game_immersion') }}
          </button>

          <button data-gp-focusable @click="enterAdvancedMode" :disabled="linkageEnabled"
            class="flex-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary)/60 text-(--cs-text-secondary) hover:text-(--cs-accent-purple) hover:border-(--cs-accent-purple)/50 border border-(--cs-border) transition-colors disabled:opacity-50 disabled:cursor-not-allowed cursor-pointer font-medium">
            <SlidersHorizontal class="h-3 w-3 inline-block mr-1 text-(--cs-accent-purple)" />
            {{ $t('vibration.advanced_test') }}
          </button>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { computed, ref, watch, onUnmounted } from 'vue'
import { useI18n } from 'vue-i18n'
import { Ban, Zap, Gamepad2, SlidersHorizontal } from 'lucide-vue-next'
import CsCheckbox from './CsCheckbox.vue'
import CsTooltip from './CsTooltip.vue'
import SquishSwitch from './SquishSwitch.vue'
import AdvancedRumbleControl from './AdvancedRumbleControl.vue'
import { shouldEmitManualRumble } from '../utils/rumbleCadence.ts'
import { state } from '../composables/useAppState.ts'
import { useDeviceFeatures } from '../composables/useDeviceFeatures'
import { APP_CONFIG } from '../config'

const props = defineProps({
  currentLeft: { type: Number, default: 0 },
  currentRight: { type: Number, default: 0 },
  gripEnabled: { type: Boolean, default: true },
  triggerEnabled: { type: Boolean, default: true }
})

const emit = defineEmits(['rumble', 'toggleLinkage', 'setRumbleChannels'])
const { t } = useI18n()
const { device, features } = useDeviceFeatures()
const canTriggerRumble = computed(() => features.value.leftTriggerRumble !== false || features.value.rightTriggerRumble !== false)
const isGameInputMode = computed(() => {
  const protocol = (device.value?.protocol || device.value?.protocolLabel || '').toLowerCase()
  const dataSource = (device.value?.dataSource || state.dataSource || '').toLowerCase()
  return protocol === 'gameinput' || dataSource === 'gameinput'
})
const showTriggerChannelCheckbox = computed(() =>
  state.layoutType === 'xbox' || isGameInputMode.value || canTriggerRumble.value
)
const triggerChannelTooltip = computed(() => {
  if (!canTriggerRumble.value && isGameInputMode.value) {
    if (features.value.rumbleReason === 'gameinput_runtime_unsupported') {
      return t('feature_availability.gameinput_runtime_unsupported')
    }
    return t('feature_availability.gameinput_trigger_unavailable')
  }
  return t('vibration.trigger_channel_support')
})

const viewMode = ref('basic')
const advancedRef = ref(null)

const leftMotor = ref(0)
const rightMotor = ref(0)
const linkageEnabled = ref(false)
const gripEnabledLocal = ref(props.gripEnabled)
const triggerEnabledLocal = ref(props.triggerEnabled)

let animFrameId = null
let timeoutId = null
let lastSentTime = 0

function clearSim() {
  if (animFrameId) cancelAnimationFrame(animFrameId)
  if (timeoutId) clearTimeout(timeoutId)
  // Ensure we also clear from window in case of closure issues
  if (window._cm_anim) cancelAnimationFrame(window._cm_anim)
  animFrameId = null
  timeoutId = null
  window._cm_anim = null
}

watch(() => [props.currentLeft, props.currentRight], ([l, r]) => {
  if (linkageEnabled.value) {
    leftMotor.value = l
    rightMotor.value = r
  }
})

watch(() => props.gripEnabled, (enabled) => {
  gripEnabledLocal.value = enabled
})

watch(() => props.triggerEnabled, (enabled) => {
  triggerEnabledLocal.value = enabled
})

function toggleLinkage() {
  emit('toggleLinkage', linkageEnabled.value)
}

function handleChannelChange() {
  emit('setRumbleChannels', {
    gripEnabled: gripEnabledLocal.value,
    triggerEnabled: triggerEnabledLocal.value
  })
}

// 打开官网 GameInput 运行库说明页；WebView2 下交给宿主用系统浏览器打开。
function openGameInputDocs() {
  const url = APP_CONFIG.official.gameInputDocsUrl
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'open_url', url }))
  } else {
    window.open(url, '_blank')
  }
}

function sendRumble(force = false) {
  const now = performance.now()
  if (shouldEmitManualRumble({
    now,
    lastSentAt: lastSentTime,
    force
  })) {
    emit('rumble', { left: leftMotor.value, right: rightMotor.value })
    lastSentTime = now
  }
}

onUnmounted(() => {
  clearSim()
})

function stopRumble() {
  if (linkageEnabled.value) return
  clearSim()
  leftMotor.value = 0
  rightMotor.value = 0
  sendRumble(true)
}

function enterAdvancedMode() {
  if (linkageEnabled.value) return
  stopRumble()
  viewMode.value = 'advanced'
}

function exitAdvancedMode() {
  advancedRef.value?.reset()
  viewMode.value = 'basic'
}

function handleAdvancedRumble(data) {
  emit('rumble', data)
}

function testRumble() {
  clearSim()
  const startTime = performance.now()
  const duration = 5000

  const animate = (time) => {
    const elapsed = time - startTime
    if (elapsed >= duration) {
      stopRumble()
      return
    }

    const cycle = elapsed % 150
    if (cycle < 100) {
      leftMotor.value = 55000
      rightMotor.value = 55000
    } else {
      leftMotor.value = 0
      rightMotor.value = 0
    }

    sendRumble()
    animFrameId = window._cm_anim = requestAnimationFrame(animate)
  }
  animFrameId = window._cm_anim = requestAnimationFrame(animate)
}

function runGameSim() {
  clearSim()
  const startTime = performance.now()

  const animate = (time) => {
    const elapsed = time - startTime

    if (elapsed < 1000) {
      leftMotor.value = Math.floor(12000 + Math.sin(time / 60) * 2000)
      rightMotor.value = Math.floor(8000 + Math.cos(time / 60) * 2000)
    } else if (elapsed < 2500) {
      const p = (elapsed - 1000) / 1500
      leftMotor.value = Math.floor(14000 + p * 20000)
      rightMotor.value = Math.floor(14000 + p * 45000)
    } else if (elapsed < 2600) {
      leftMotor.value = 0
      rightMotor.value = 0
    } else if (elapsed < 2800) {
      leftMotor.value = 55000
      rightMotor.value = 45000
    } else if (elapsed < 4000) {
      leftMotor.value = Math.floor(25000 + Math.sin(time / 40) * 8000)
      rightMotor.value = Math.floor(45000 + Math.cos(time / 40) * 10000)
    } else if (elapsed < 4200) {
      leftMotor.value = 65535
      rightMotor.value = 65535
    } else if (elapsed < 5000) {
      const p = 1.0 - ((elapsed - 4200) / 800)
      leftMotor.value = Math.floor(p * 65535)
      rightMotor.value = Math.floor(p * 65535)
    } else {
      stopRumble()
      return
    }

    sendRumble()
    animFrameId = window._cm_anim = requestAnimationFrame(animate)
  }
  animFrameId = window._cm_anim = requestAnimationFrame(animate)
}

// 切换设备时重置 UI 状态，不发送震动指令（后端切换时已主动停止震动）
watch(() => JSON.stringify(features.value), () => reset(), { flush: 'sync' })

function reset() {
  clearSim()
  linkageEnabled.value = false
  leftMotor.value = 0
  rightMotor.value = 0
  advancedRef.value?.reset()
}

defineExpose({ reset })
</script>
