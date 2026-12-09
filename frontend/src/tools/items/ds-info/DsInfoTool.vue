<template>
  <div class="h-full w-full flex flex-col bg-(--cs-bg-primary) text-(--cs-text-primary) overflow-hidden">
    <!-- 顶部栏 -->
    <header class="h-13 px-5 border-b border-(--cs-border) bg-(--cs-bg-card) flex items-center justify-between gap-3 shrink-0">
      <div class="flex items-center gap-2.5 min-w-0">
        <span
          class="inline-block w-2.5 h-2.5 rounded-full shrink-0"
          :class="payload?.connected ? 'bg-(--cs-accent-green)' : 'bg-(--cs-text-secondary)/40'"
        />
        <h1 class="text-sm font-bold tracking-wide truncate">
          {{ $t('tools.items.ds_info.title') }}
        </h1>
        <span
          v-if="payload?.model"
          class="px-2 py-0.5 text-[10px] font-bold uppercase tracking-wider rounded bg-(--cs-accent-blue)/15 text-(--cs-accent-blue) border border-(--cs-accent-blue)/30 shrink-0"
        >
          {{ payload.model }}
        </span>
        <span
          v-if="payload?.connectionType"
          class="px-2 py-0.5 text-[10px] font-bold uppercase tracking-wider rounded bg-(--cs-bg-card-hover) text-(--cs-text-secondary) border border-(--cs-border) shrink-0"
        >
          {{ payload.connectionType }}
        </span>
      </div>

      <div class="flex items-center gap-2 shrink-0">
        <button
          v-if="payload?.connected"
          type="button"
          @click="copyJson"
          class="px-2.5 py-1.5 text-xs font-medium rounded-lg border border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue) transition-colors flex items-center gap-1.5"
        >
          <Check v-if="copied" class="w-3.5 h-3.5 text-(--cs-accent-green)" />
          <Copy v-else class="w-3.5 h-3.5" />
          <span>{{ copied ? $t('tools.items.ds_info.copied') : $t('tools.items.ds_info.copy_json') }}</span>
        </button>

        <button
          type="button"
          @click="refreshDiagnostics"
          :disabled="loading"
          class="px-3 py-1.5 text-xs font-medium rounded-lg border border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue) transition-colors flex items-center gap-1.5 disabled:opacity-50"
        >
          <RefreshCw class="w-3.5 h-3.5" :class="{ 'animate-spin': loading }" />
          <span>{{ $t('tools.items.ds_info.refresh') }}</span>
        </button>
      </div>
    </header>

    <!-- 主内容滚动区 -->
    <div class="flex-1 overflow-y-auto p-4 space-y-4">
      <div
        v-if="loading && !payload"
        class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card) p-8 flex flex-col items-center justify-center text-center gap-2 text-xs text-(--cs-text-secondary)"
      >
        <RefreshCw class="w-6 h-6 animate-spin text-(--cs-accent-blue)" />
        <span>{{ $t('tools.items.ds_info.loading') }}</span>
      </div>

      <div
        v-if="errorMsg"
        class="rounded-lg border border-(--cs-accent-red)/40 bg-(--cs-accent-red)/10 px-4 py-2.5 text-xs text-(--cs-accent-red)"
      >
        {{ errorMsg }}
      </div>

      <div
        v-if="!loading && payload && !payload.connected"
        class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card) p-10 flex flex-col items-center justify-center text-center gap-2"
      >
        <Gamepad2 class="w-10 h-10 text-(--cs-text-secondary)/45 mb-1" />
        <p class="text-sm font-semibold text-(--cs-text-primary)">
          {{ $t('tools.items.ds_info.no_device_title') }}
        </p>
        <p class="text-xs text-(--cs-text-secondary) max-w-md">
          {{ $t('tools.items.ds_info.no_device_desc') }}
        </p>
      </div>

      <template v-if="payload?.connected">
        <CollapsibleSection :title="$t('tools.items.ds_info.section_hardware')">
          <div class="divide-y divide-(--cs-border)/40 px-4 py-1">
            <div
              v-for="row in hardwareRows"
              :key="row.labelKey"
              class="py-2 flex items-start justify-between gap-4 text-xs"
            >
              <span class="text-(--cs-text-secondary) shrink-0">{{ $t(row.labelKey) }}</span>
              <span
                class="cs-mono text-right text-(--cs-text-primary) break-all select-text"
                :class="row.highlight ? 'text-(--cs-accent-blue) font-semibold' : ''"
              >
                {{ row.value }}
              </span>
            </div>
            <div v-if="hardwareRows.length === 0" class="py-4 text-center text-xs text-(--cs-text-secondary)">
              {{ $t('tools.items.ds_info.no_hardware_data') }}
            </div>
          </div>
        </CollapsibleSection>

        <CollapsibleSection :title="$t('tools.items.ds_info.section_diagnostics')">
          <div class="p-4 space-y-5">
            <div v-if="!payload.diagnostics?.available" class="py-4 text-center text-xs text-(--cs-text-secondary)">
              {{ $t('tools.items.ds_info.diagnostics_unavailable') }}
            </div>

            <template v-else>
              <div class="space-y-1.5">
                <h3 class="text-[11px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                  {{ $t('tools.items.ds_info.group_usage_time') }}
                </h3>
                <div class="divide-y divide-(--cs-border)/40 rounded-lg bg-(--cs-bg-primary)/40 border border-(--cs-border)/60 px-3.5">
                  <div
                    v-for="row in usageTimeRows"
                    :key="row.labelKey"
                    class="py-2 flex items-center justify-between gap-4 text-xs"
                  >
                    <span class="text-(--cs-text-secondary)">{{ $t(row.labelKey) }}</span>
                    <span class="cs-mono font-medium text-(--cs-text-primary)">{{ row.value }}</span>
                  </div>
                </div>
              </div>

              <div v-if="connBatteryRows.length > 0" class="space-y-1.5">
                <h3 class="text-[11px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                  {{ $t('tools.items.ds_info.group_conn_battery') }}
                </h3>
                <div class="grid grid-cols-1 sm:grid-cols-2 gap-x-6 gap-y-1.5 rounded-lg bg-(--cs-bg-primary)/40 border border-(--cs-border)/60 px-3.5 py-2.5 text-xs">
                  <div
                    v-for="row in connBatteryRows"
                    :key="row.labelKey"
                    class="flex items-center justify-between gap-2 py-0.5"
                  >
                    <span class="text-(--cs-text-secondary) truncate">{{ $t(row.labelKey) }}</span>
                    <span class="cs-mono font-medium text-(--cs-text-primary) shrink-0">{{ row.value }}</span>
                  </div>
                </div>
              </div>

              <div v-if="buttonRows.length > 0" class="space-y-1.5">
                <h3 class="text-[11px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                  {{ $t('tools.items.ds_info.group_button_counts') }}
                </h3>
                <div class="grid grid-cols-2 gap-x-6 gap-y-1.5 rounded-lg bg-(--cs-bg-primary)/40 border border-(--cs-border)/60 px-3.5 py-2.5 text-xs">
                  <div
                    v-for="row in buttonRows"
                    :key="row.labelKey"
                    class="flex items-center justify-between gap-2 py-0.5"
                  >
                    <span class="text-(--cs-text-secondary) truncate">{{ $t(row.labelKey) }}</span>
                    <span class="cs-mono font-semibold text-(--cs-text-primary) shrink-0">{{ row.value.toLocaleString() }}</span>
                  </div>
                </div>
              </div>
            </template>
          </div>
        </CollapsibleSection>
      </template>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, onMounted, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { Check, Copy, Gamepad2, RefreshCw } from 'lucide-vue-next'
import type { ToolHostContext } from '../../types'
import { useToolIpc } from '../../useToolIpc'
import { getWebView2Bridge } from '../../webviewBridge'
import CollapsibleSection from './CollapsibleSection.vue'
import { buildButtonRows, buildConnBatteryRows, buildHardwareRows, buildUsageTimeRows } from './formatters'
import type { DsDiagnosticsPayload } from './types'

const props = defineProps<{
  context: ToolHostContext
}>()

const { t, te } = useI18n()
const ipc = useToolIpc(props.context.toolId, props.context.windowId)

const loading = ref(false)
const errorMsg = ref('')
const copied = ref(false)
const payload = ref<DsDiagnosticsPayload | null>(null)

function resolveColorLabel(code?: string): string {
  if (!code) return ''
  const key = `tools.items.ds_info.colors.${code}`
  return te(key) ? t(key) : code
}

const hardwareRows = computed(() => buildHardwareRows(payload.value?.hardware, resolveColorLabel))
const usageTimeRows = computed(() => buildUsageTimeRows(payload.value?.diagnostics))
const connBatteryRows = computed(() => buildConnBatteryRows(payload.value?.diagnostics))
const buttonRows = computed(() => buildButtonRows(payload.value?.diagnostics?.buttons))

async function refreshDiagnostics() {
  loading.value = true
  errorMsg.value = ''
  try {
    const data = await ipc.request<DsDiagnosticsPayload>(
      'read_ds_info',
      { deviceId: props.context.selectedDeviceId },
      15000,
    )
    payload.value = data
    if (data.error) {
      errorMsg.value = data.error
    }
  } catch (err) {
    if (getWebView2Bridge()) {
      errorMsg.value = err instanceof Error ? err.message : String(err)
    }
  } finally {
    loading.value = false
  }
}

async function copyJson() {
  if (!payload.value) return
  try {
    await navigator.clipboard.writeText(JSON.stringify(payload.value, null, 2))
    copied.value = true
    setTimeout(() => {
      copied.value = false
    }, 1800)
  } catch {
    // 剪贴板权限不可用时静默忽略
  }
}

watch(() => props.context.selectedDeviceId, refreshDiagnostics)
onMounted(refreshDiagnostics)
</script>
