<template>
  <div class="h-full w-full flex flex-col bg-(--cs-bg-primary) text-(--cs-text-primary) overflow-hidden">
    <!-- 未找到对应工具 -->
    <div v-if="!manifest" class="flex-1 flex flex-col items-center justify-center p-8 text-center gap-2">
      <AlertCircle class="w-10 h-10 text-(--cs-accent-red)" />
      <p class="text-sm font-semibold">{{ $t('tools.host.not_found_title') }}</p>
      <p class="text-xs text-(--cs-text-secondary) cs-mono">toolId: {{ toolId || '(empty)' }}</p>
    </div>

    <!-- 运行时错误边界兜底 -->
    <div v-else-if="runtimeError" class="flex-1 flex flex-col items-center justify-center p-8 text-center gap-3">
      <AlertCircle class="w-10 h-10 text-(--cs-accent-red)" />
      <p class="text-sm font-semibold">{{ $t('tools.host.error_title') }}</p>
      <p class="text-xs text-(--cs-text-secondary) cs-mono max-w-md break-all">{{ runtimeError }}</p>
      <button
        @click="reloadTool"
        class="px-3.5 py-1.5 text-xs font-medium rounded-lg bg-(--cs-accent-blue) text-white hover:opacity-90 transition-opacity"
      >
        {{ $t('tools.host.reload') }}
      </button>
    </div>

    <!-- 异步加载并挂载工具主组件 -->
    <component
      v-else-if="resolvedComponent"
      :is="resolvedComponent"
      :key="reloadKey"
      :context="hostContext"
    />

    <!-- 加载中状态 -->
    <div v-else class="flex-1 flex items-center justify-center text-xs text-(--cs-text-secondary)">
      {{ $t('tools.host.loading') }}
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, onErrorCaptured, onMounted, onUnmounted, reactive, ref, shallowRef } from 'vue'
import type { Component } from 'vue'
import { useI18n } from 'vue-i18n'
import { AlertCircle } from 'lucide-vue-next'
import type { BackendMessage, DeviceInfo, GamepadDataPayload, UISyncData } from '../types/ipc'
import { applySyncData, applyTheme, ipcSend, loadTheme } from '../utils/themeManager'
import { getToolManifest } from './registry'
import type { ToolHostContext } from './types'
import { subscribeWebView2Messages } from './webviewBridge'

const props = defineProps<{
  toolId: string
  windowId: string
}>()

const { locale, t } = useI18n()

const manifest = computed(() => getToolManifest(props.toolId))
const resolvedComponent = shallowRef<Component | null>(null)
const runtimeError = ref('')
const reloadKey = ref(0)

const hostContext = reactive<ToolHostContext>({
  toolId: props.toolId,
  windowId: props.windowId,
  devices: [] as DeviceInfo[],
  selectedDeviceId: '',
  latestGamepadData: null as GamepadDataPayload | null,
})

async function loadToolComponent() {
  runtimeError.value = ''
  resolvedComponent.value = null
  const current = manifest.value
  if (!current) return

  try {
    const mod = await current.component()
    resolvedComponent.value = mod.default
  } catch (err) {
    runtimeError.value = err instanceof Error ? err.message : String(err)
  }
}

function reloadTool() {
  reloadKey.value++
  loadToolComponent()
}

onErrorCaptured((err) => {
  runtimeError.value = err instanceof Error ? err.message : String(err)
  return false
})

let unsubscribeHostMessages: (() => void) | null = null

function handleHostMessage(raw: unknown) {
  if (!raw || typeof raw !== 'object') return
  const msg = raw as BackendMessage

  if (msg.type === 'theme_update' && 'ui_sync' in msg && msg.ui_sync) {
    applySyncData(msg.ui_sync as UISyncData, locale)
    document.title = manifest.value ? t(manifest.value.titleKey) : 'ControllerMeta Tool'
    return
  }

  if (msg.type === 'ui_sync' && 'data' in msg && msg.data) {
    applySyncData(msg.data as UISyncData, locale)
    document.title = manifest.value ? t(manifest.value.titleKey) : 'ControllerMeta Tool'
    return
  }

  if (msg.type === 'device_list') {
    const prevSelectedId = hostContext.selectedDeviceId
    hostContext.devices = msg.devices ?? []
    if (typeof msg.selectedId === 'string') {
      hostContext.selectedDeviceId = msg.selectedId
    }
    // 设备断连/重连或切换设备后清理陈旧数据帧，避免静止重连时仍沿用旧的 connected:false 状态
    const hasConnectedDevice = hostContext.devices.some((d) => d.connected)
    if (
      !hasConnectedDevice ||
      hostContext.latestGamepadData?.connected === false ||
      (prevSelectedId && typeof msg.selectedId === 'string' && msg.selectedId !== prevSelectedId)
    ) {
      hostContext.latestGamepadData = null
    }
    return
  }

  if (msg.type === 'gamepad_data') {
    hostContext.latestGamepadData = msg
  }
}

onMounted(() => {
  loadTheme()
  applyTheme()
  if (manifest.value) {
    document.title = t(manifest.value.titleKey)
  }

  unsubscribeHostMessages = subscribeWebView2Messages(handleHostMessage)

  // 向后端宣告工具窗口已就绪，并上报默认订阅列表
  ipcSend({
    type: 'tool_window_ready',
    windowId: props.windowId,
    toolId: props.toolId,
    subscriptions: manifest.value?.subscriptions ?? ['device_list'],
  })

  loadToolComponent()
})

onUnmounted(() => {
  unsubscribeHostMessages?.()
  unsubscribeHostMessages = null
})
</script>
