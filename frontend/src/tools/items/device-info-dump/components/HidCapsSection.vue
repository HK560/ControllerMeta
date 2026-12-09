<template>
  <div class="space-y-4">
    <div
      v-if="interfaces.length === 0"
      class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card) p-6 text-center text-xs text-(--cs-text-secondary)"
    >
      {{ $t('tools.items.device_info_dump.hid_empty') }}
    </div>

    <template v-else>
      <!-- 接口切换标签 -->
      <div class="flex flex-wrap gap-2">
        <button
          v-for="(iface, idx) in interfaces"
          :key="iface.path"
          type="button"
          @click="selectedIdx = idx"
          class="px-3 py-1.5 rounded-lg border text-xs transition-colors flex items-center gap-2"
          :class="selectedIdx === idx
            ? 'bg-(--cs-accent-blue)/15 border-(--cs-accent-blue) text-(--cs-accent-blue) font-semibold'
            : 'bg-(--cs-bg-card) border-(--cs-border) text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:border-(--cs-accent-blue)/50'"
        >
          <span class="cs-mono">{{ formatHex(iface.usagePage) }}:{{ formatHex(iface.usage) }}</span>
          <span class="truncate max-w-44">{{ iface.usageName }}</span>
          <span
            v-if="iface.isGamepadClass"
            class="px-1.5 py-0.5 rounded text-[9px] font-bold uppercase bg-(--cs-accent-green)/15 text-(--cs-accent-green)"
          >
            {{ $t('tools.items.device_info_dump.hid_gamepad_tag') }}
          </span>
          <span
            v-else-if="iface.usagePage >= 0xFF00"
            class="px-1.5 py-0.5 rounded text-[9px] font-bold uppercase bg-(--cs-accent-purple)/15 text-(--cs-accent-purple)"
          >
            {{ $t('tools.items.device_info_dump.hid_vendor_tag') }}
          </span>
        </button>
      </div>

      <div v-if="active" class="space-y-4">
        <!-- HID 接口基础属性与 Caps 摘要 -->
        <div class="cs-card space-y-3">
          <div class="flex flex-wrap items-center justify-between gap-2 pb-2.5 border-b border-(--cs-border)/70">
            <div class="min-w-0">
              <div class="text-xs font-bold text-(--cs-text-primary)">
                {{ active.usagePageName }} — {{ active.usageName }}
              </div>
              <div class="text-[11px] cs-mono text-(--cs-text-secondary) break-all select-text mt-0.5">
                {{ active.path }}
              </div>
            </div>
            <div class="flex flex-wrap items-center gap-1.5 shrink-0">
              <span
                class="px-2 py-0.5 rounded text-[10px] font-bold cs-mono border"
                :class="!active.queryOpenOk
                  ? 'bg-(--cs-accent-red)/15 text-(--cs-accent-red) border-(--cs-accent-red)/30'
                  : active.readAccessOk
                    ? 'bg-(--cs-accent-green)/15 text-(--cs-accent-green) border-(--cs-accent-green)/30'
                    : 'bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) border-(--cs-accent-orange)/30'"
              >
                {{ !active.queryOpenOk
                  ? `${$t('tools.items.device_info_dump.hid_open_failed')} (${active.queryOpenErrorCode})`
                  : active.readAccessOk
                    ? $t('tools.items.device_info_dump.hid_read_ok')
                    : `${$t('tools.items.device_info_dump.hid_read_blocked')} (${active.readAccessErrorCode})` }}
              </span>
              <span
                class="px-2 py-0.5 rounded text-[10px] font-bold cs-mono border"
                :class="active.inRawInput
                  ? 'bg-(--cs-accent-blue)/15 text-(--cs-accent-blue) border-(--cs-accent-blue)/30'
                  : 'bg-(--cs-bg-primary) text-(--cs-text-secondary) border-(--cs-border)'"
              >
                RawInput: {{ active.inRawInput ? $t('tools.items.device_info_dump.status_yes') : $t('tools.items.device_info_dump.status_no') }}
              </span>
            </div>
          </div>

          <div class="grid grid-cols-2 sm:grid-cols-4 gap-3 text-xs select-text">
            <div>
              <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.hid_report_lengths') }}</div>
              <div class="cs-mono font-semibold mt-0.5">
                In {{ active.inputReportByteLength }}B / Out {{ active.outputReportByteLength }}B / Feat {{ active.featureReportByteLength }}B
              </div>
            </div>
            <div>
              <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.hid_input_buffers') }}</div>
              <div class="cs-mono font-semibold mt-0.5">{{ active.inputBufferCount }}</div>
            </div>
            <div>
              <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.hid_report_ids') }}</div>
              <div class="cs-mono font-semibold mt-0.5 truncate">
                In:[{{ active.inputReportIds.join(',') || '-' }}] Out:[{{ active.outputReportIds.join(',') || '-' }}] Feat:[{{ active.featureReportIds.join(',') || '-' }}]
              </div>
            </div>
            <div>
              <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.hid_strings') }}</div>
              <div class="cs-mono text-[11px] mt-0.5 truncate">
                {{ active.serialNumberString || active.productString || '-' }}
              </div>
            </div>
          </div>
        </div>

        <!-- 报告类型切换与 Caps 表格 -->
        <div class="cs-card !p-0 overflow-hidden">
          <div class="px-4 py-2.5 border-b border-(--cs-border) flex flex-wrap items-center justify-between gap-2">
            <RubberSegment
              v-model="reportTab"
              :items="reportTabs"
              size="sm"
              :equal-slots="false"
            />
          </div>

          <!-- Input / Output / Feature Caps -->
          <div v-if="reportTab !== 'collections'" class="p-4 space-y-4">
            <div v-if="currentValueCaps.length > 0" class="space-y-2">
              <h4 class="text-[11px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                {{ $t('tools.items.device_info_dump.hid_value_caps') }} ({{ currentValueCaps.length }})
              </h4>
              <div class="overflow-x-auto rounded-lg border border-(--cs-border)">
                <table class="w-full text-left border-collapse text-[11px] cs-mono select-text">
                  <thead class="bg-(--cs-bg-primary)/70 text-(--cs-text-secondary)">
                    <tr>
                      <th class="px-2.5 py-1.5">#</th>
                      <th class="px-2.5 py-1.5">ReportID</th>
                      <th class="px-2.5 py-1.5">UsagePage</th>
                      <th class="px-2.5 py-1.5">Usage</th>
                      <th class="px-2.5 py-1.5">Bits×Cnt</th>
                      <th class="px-2.5 py-1.5">Logical</th>
                      <th class="px-2.5 py-1.5">Physical</th>
                      <th class="px-2.5 py-1.5">Flags</th>
                      <th class="px-2.5 py-1.5">LC</th>
                    </tr>
                  </thead>
                  <tbody class="divide-y divide-(--cs-border)/50">
                    <tr v-for="(cap, idx) in currentValueCaps" :key="idx" class="hover:bg-(--cs-bg-card-hover)/40">
                      <td class="px-2.5 py-1.5 text-(--cs-text-secondary)">{{ idx }}</td>
                      <td class="px-2.5 py-1.5">{{ cap.reportId }}</td>
                      <td class="px-2.5 py-1.5">{{ formatHex(cap.usagePage) }} ({{ cap.usagePageName }})</td>
                      <td class="px-2.5 py-1.5 text-(--cs-accent-blue)">
                        {{ cap.isRange ? `${formatHex(cap.usageMin)}..${formatHex(cap.usageMax)}` : formatHex(cap.usageMin) }}
                        <span class="text-(--cs-text-primary)">({{ cap.usageName }})</span>
                      </td>
                      <td class="px-2.5 py-1.5">{{ cap.bitSize }} × {{ cap.reportCount }}</td>
                      <td class="px-2.5 py-1.5">[{{ cap.logicalMin }} .. {{ cap.logicalMax }}]</td>
                      <td class="px-2.5 py-1.5">[{{ cap.physicalMin }} .. {{ cap.physicalMax }}]</td>
                      <td class="px-2.5 py-1.5">{{ cap.isAbsolute ? 'Abs' : 'Rel' }}{{ cap.hasNull ? ' Null' : '' }}</td>
                      <td class="px-2.5 py-1.5">{{ cap.linkCollection }}</td>
                    </tr>
                  </tbody>
                </table>
              </div>
            </div>

            <div v-if="currentButtonCaps.length > 0" class="space-y-2">
              <h4 class="text-[11px] font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                {{ $t('tools.items.device_info_dump.hid_button_caps') }} ({{ currentButtonCaps.length }})
              </h4>
              <div class="overflow-x-auto rounded-lg border border-(--cs-border)">
                <table class="w-full text-left border-collapse text-[11px] cs-mono select-text">
                  <thead class="bg-(--cs-bg-primary)/70 text-(--cs-text-secondary)">
                    <tr>
                      <th class="px-2.5 py-1.5">#</th>
                      <th class="px-2.5 py-1.5">ReportID</th>
                      <th class="px-2.5 py-1.5">UsagePage</th>
                      <th class="px-2.5 py-1.5">Usage Range</th>
                      <th class="px-2.5 py-1.5">Count</th>
                      <th class="px-2.5 py-1.5">DataIndex</th>
                      <th class="px-2.5 py-1.5">LC</th>
                    </tr>
                  </thead>
                  <tbody class="divide-y divide-(--cs-border)/50">
                    <tr v-for="(cap, idx) in currentButtonCaps" :key="idx" class="hover:bg-(--cs-bg-card-hover)/40">
                      <td class="px-2.5 py-1.5 text-(--cs-text-secondary)">{{ idx }}</td>
                      <td class="px-2.5 py-1.5">{{ cap.reportId }}</td>
                      <td class="px-2.5 py-1.5">{{ formatHex(cap.usagePage) }} ({{ cap.usagePageName }})</td>
                      <td class="px-2.5 py-1.5 text-(--cs-accent-green)">
                        {{ cap.isRange ? `${formatHex(cap.usageMin)}..${formatHex(cap.usageMax)}` : formatHex(cap.usageMin) }}
                        <span class="text-(--cs-text-primary)">({{ cap.usageName }})</span>
                      </td>
                      <td class="px-2.5 py-1.5">{{ cap.count }}</td>
                      <td class="px-2.5 py-1.5">[{{ cap.dataIndexMin }} .. {{ cap.dataIndexMax }}]</td>
                      <td class="px-2.5 py-1.5">{{ cap.linkCollection }}</td>
                    </tr>
                  </tbody>
                </table>
              </div>
            </div>

            <div
              v-if="currentValueCaps.length === 0 && currentButtonCaps.length === 0"
              class="py-6 text-center text-xs text-(--cs-text-secondary)"
            >
              {{ $t('tools.items.device_info_dump.hid_no_caps_in_tab') }}
            </div>
          </div>

          <!-- Link Collections -->
          <div v-else class="p-4">
            <div v-if="active.linkCollections.length === 0" class="py-6 text-center text-xs text-(--cs-text-secondary)">
              {{ $t('tools.items.device_info_dump.hid_no_caps_in_tab') }}
            </div>
            <div v-else class="overflow-x-auto rounded-lg border border-(--cs-border)">
              <table class="w-full text-left border-collapse text-[11px] cs-mono select-text">
                <thead class="bg-(--cs-bg-primary)/70 text-(--cs-text-secondary)">
                  <tr>
                    <th class="px-2.5 py-1.5">Index</th>
                    <th class="px-2.5 py-1.5">Type</th>
                    <th class="px-2.5 py-1.5">UsagePage</th>
                    <th class="px-2.5 py-1.5">Usage</th>
                    <th class="px-2.5 py-1.5">Parent</th>
                    <th class="px-2.5 py-1.5">Children</th>
                  </tr>
                </thead>
                <tbody class="divide-y divide-(--cs-border)/50">
                  <tr v-for="lc in active.linkCollections" :key="lc.index" class="hover:bg-(--cs-bg-card-hover)/40">
                    <td class="px-2.5 py-1.5">{{ lc.index }}</td>
                    <td class="px-2.5 py-1.5 text-(--cs-accent-purple)">{{ lc.collectionTypeName }}</td>
                    <td class="px-2.5 py-1.5">{{ formatHex(lc.usagePage) }} ({{ lc.usagePageName }})</td>
                    <td class="px-2.5 py-1.5">{{ formatHex(lc.usage) }} ({{ lc.usageName }})</td>
                    <td class="px-2.5 py-1.5">{{ lc.parent }}</td>
                    <td class="px-2.5 py-1.5">{{ lc.numberOfChildren }}</td>
                  </tr>
                </tbody>
              </table>
            </div>
          </div>
        </div>
      </div>
    </template>
  </div>
</template>

<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import RubberSegment from '../../../../components/RubberSegment.vue'
import { formatHex } from '../formatters'
import type { HidInterfaceDump } from '../types'

const props = defineProps<{
  interfaces: HidInterfaceDump[]
}>()

const { t } = useI18n()
const selectedIdx = ref(0)
const reportTab = ref<'input' | 'output' | 'feature' | 'collections'>('input')

watch(
  () => props.interfaces,
  (list) => {
    const gpIdx = list.findIndex((i) => i.isGamepadClass)
    selectedIdx.value = gpIdx >= 0 ? gpIdx : 0
    reportTab.value = 'input'
  },
  { immediate: true },
)

const active = computed(() => props.interfaces[selectedIdx.value] ?? null)

const reportTabs = computed(() => {
  const h = active.value
  return [
    {
      value: 'input' as const,
      label: `${t('tools.items.device_info_dump.hid_tab_input')} (${(h?.inputValueCaps.length ?? 0) + (h?.inputButtonCaps.length ?? 0)})`,
    },
    {
      value: 'output' as const,
      label: `${t('tools.items.device_info_dump.hid_tab_output')} (${(h?.outputValueCaps.length ?? 0) + (h?.outputButtonCaps.length ?? 0)})`,
    },
    {
      value: 'feature' as const,
      label: `${t('tools.items.device_info_dump.hid_tab_feature')} (${(h?.featureValueCaps.length ?? 0) + (h?.featureButtonCaps.length ?? 0)})`,
    },
    {
      value: 'collections' as const,
      label: `${t('tools.items.device_info_dump.hid_tab_collections')} (${h?.linkCollections.length ?? 0})`,
    },
  ]
})

const currentValueCaps = computed(() => {
  const h = active.value
  if (!h) return []
  if (reportTab.value === 'input') return h.inputValueCaps
  if (reportTab.value === 'output') return h.outputValueCaps
  if (reportTab.value === 'feature') return h.featureValueCaps
  return []
})

const currentButtonCaps = computed(() => {
  const h = active.value
  if (!h) return []
  if (reportTab.value === 'input') return h.inputButtonCaps
  if (reportTab.value === 'output') return h.outputButtonCaps
  if (reportTab.value === 'feature') return h.featureButtonCaps
  return []
})
</script>
