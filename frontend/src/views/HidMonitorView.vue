<template>
  <div class="mx-auto flex max-w-[1680px] flex-col gap-4">
    <section class="cs-card overflow-hidden">
      <div class="flex flex-col gap-4 lg:flex-row lg:items-start lg:justify-between">
        <div class="min-w-0 space-y-2">
          <div class="flex items-center gap-2">
            <div class="rounded-full border border-(--cs-accent-blue)/25 bg-(--cs-accent-blue)/10 px-2.5 py-1 text-[10px] font-bold uppercase tracking-[0.24em] text-(--cs-accent-blue)">
              {{ $t('hid_monitor.title') }}
            </div>
            <div
              class="inline-flex items-center gap-1.5 rounded-full border px-2.5 py-1 text-[10px] font-bold uppercase tracking-[0.2em]"
              :class="snapshot?.runtime?.hasProtocolHandler ? 'border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 text-(--cs-accent-orange)' : 'border-(--cs-accent-blue)/25 bg-(--cs-accent-blue)/10 text-(--cs-accent-blue)'">
              <span>{{ snapshot?.runtime?.protocolName || 'Generic HID' }}</span>
              <CsTooltip :text="$t('hid_monitor.protocol_badge_hint')" position="bottom">
                <CircleHelp class="h-3.5 w-3.5 opacity-60" />
              </CsTooltip>
            </div>
          </div>
          <div class="flex flex-wrap items-center gap-3">
            <h2 class="text-xl font-black tracking-tight text-(--cs-text-primary) lg:text-2xl">
              {{ snapshot?.device?.name || $t('hid_monitor.no_device') }}
            </h2>
            <span class="rounded-full border border-(--cs-border) bg-(--cs-bg-primary)/70 px-2.5 py-1 cs-mono text-[11px] text-(--cs-text-secondary)">
              {{ fmtTimestamp(snapshot?.runtime?.timestampUs) }}
            </span>
          </div>
          <div class="max-w-4xl rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/55 px-4 py-3">
            <p class="text-sm leading-relaxed text-(--cs-text-secondary)">
              {{ $t('hid_monitor.subtitle') }}
            </p>
          </div>
          <div v-if="state.hidMonitor.error" class="rounded-xl border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/10 px-3 py-2 text-xs text-(--cs-accent-red)">
            {{ state.hidMonitor.error }}
          </div>
          <div v-else-if="state.hidMonitor.unsupported" class="rounded-xl border border-(--cs-accent-orange)/30 bg-(--cs-accent-orange)/10 px-3 py-2 text-xs text-(--cs-accent-orange)">
            {{ $t('hid_monitor.waiting_for_hid') }}
          </div>
        </div>

        <div class="flex flex-wrap gap-2 lg:max-w-[420px] lg:justify-end">
          <button
            data-gp-focusable
            @click="requestSnapshot"
            class="inline-flex cursor-pointer items-center gap-2 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-xs font-bold text-(--cs-text-primary) transition-colors hover:border-(--cs-accent-blue) hover:text-(--cs-accent-blue)">
            <RefreshCw class="h-4 w-4" />
            {{ $t('hid_monitor.refresh') }}
          </button>
          <button
            data-gp-focusable
            @click="probeFeatures"
            class="inline-flex cursor-pointer items-center gap-2 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-xs font-bold text-(--cs-text-primary) transition-colors hover:border-(--cs-accent-orange) hover:text-(--cs-accent-orange)">
            <Radar class="h-4 w-4" />
            {{ $t('hid_monitor.probe_feature') }}
          </button>
          <button
            data-gp-focusable
            @click="copySnapshot"
            class="inline-flex cursor-pointer items-center gap-2 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-xs font-bold text-(--cs-text-primary) transition-colors hover:border-(--cs-accent-green) hover:text-(--cs-accent-green)">
            <Copy class="h-4 w-4" />
            {{ $t('hid_monitor.copy_snapshot') }}
          </button>
          <button
            data-gp-focusable
            @click="copyReportHex"
            class="inline-flex cursor-pointer items-center gap-2 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-xs font-bold text-(--cs-text-primary) transition-colors hover:border-(--cs-accent-purple) hover:text-(--cs-accent-purple)">
            <Copy class="h-4 w-4" />
            {{ $t('hid_monitor.copy_report_hex') }}
          </button>
        </div>
      </div>

      <div class="mt-4 grid grid-cols-2 gap-3 xl:grid-cols-6">
        <div v-for="card in summaryCards" :key="card.label" class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/72 px-4 py-3 shadow-[inset_0_1px_0_rgba(255,255,255,0.05)]">
          <div class="flex items-center gap-1.5 text-[10px] font-bold uppercase tracking-[0.24em] text-(--cs-text-secondary)">
            <span>{{ card.label }}</span>
            <CsTooltip v-if="card.tooltip" :text="card.tooltip" position="bottom">
              <CircleHelp class="h-3.5 w-3.5 opacity-45" />
            </CsTooltip>
          </div>
          <div class="mt-2 min-h-[2.25rem] break-all cs-mono text-sm font-bold text-(--cs-text-primary)">{{ card.value }}</div>
        </div>
      </div>
    </section>

    <section class="grid grid-cols-1 gap-4 2xl:grid-cols-[minmax(0,1.05fr)_minmax(0,1.2fr)_minmax(340px,0.85fr)]">
      <div class="cs-card space-y-4">
        <div class="flex items-center justify-between">
          <div>
            <div class="flex items-center gap-1.5">
              <h3 class="text-sm font-black uppercase tracking-[0.22em] text-(--cs-text-primary)">
                {{ $t('hid_monitor.raw_input_report') }}
              </h3>
              <CsTooltip :text="$t('hid_monitor.raw_input_report_hint')" position="bottom">
                <CircleHelp class="h-3.5 w-3.5 text-(--cs-text-secondary) opacity-55" />
              </CsTooltip>
            </div>
            <div class="mt-1 text-[11px] text-(--cs-text-secondary)">
              {{ $t('hid_monitor.report_meta', {
                reportId: fmtHex(snapshot?.rawInputReport?.reportId, 2),
                bytes: snapshot?.rawInputReport?.byteLength ?? 0
              }) }}
            </div>
          </div>
          <div class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) px-2 py-1 text-[10px] text-(--cs-text-secondary)">
            {{ fmtTimestamp(snapshot?.rawInputReport?.timestampUs) }}
          </div>
        </div>

        <div class="rounded-2xl border border-(--cs-border) bg-black/28 p-3 shadow-[inset_0_1px_0_rgba(255,255,255,0.04)]">
          <pre class="cs-mono max-h-[360px] overflow-auto whitespace-pre-wrap break-all text-[11px] leading-6 text-(--cs-text-primary)">{{ snapshot?.rawInputReport?.hex || $t('hid_monitor.no_report_data') }}</pre>
        </div>

        <div class="grid grid-cols-2 gap-3">
          <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3">
            <div class="flex items-center gap-1.5 text-[10px] font-bold uppercase tracking-[0.22em] text-(--cs-text-secondary)">
              <span>{{ $t('hid_monitor.buttons_pressed') }}</span>
              <CsTooltip :text="$t('hid_monitor.buttons_pressed_hint')" position="bottom">
                <CircleHelp class="h-3.5 w-3.5 opacity-45" />
              </CsTooltip>
            </div>
            <div class="mt-3 flex min-h-[72px] flex-wrap content-start gap-2">
              <span
                v-for="usage in pressedButtonUsages"
                :key="`btn-${usage}`"
                class="rounded-xl border border-(--cs-accent-blue)/25 bg-(--cs-accent-blue)/10 px-2.5 py-1.5 cs-mono text-[11px] text-(--cs-accent-blue)">
                B {{ fmtHex(usage, 2) }}
              </span>
              <span v-if="pressedButtonUsages.length === 0" class="self-center text-xs text-(--cs-text-secondary)">
                {{ $t('hid_monitor.none_pressed') }}
              </span>
            </div>
          </div>

          <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3">
            <div class="flex items-center gap-1.5 text-[10px] font-bold uppercase tracking-[0.22em] text-(--cs-text-secondary)">
              <span>{{ $t('hid_monitor.consumer_page') }}</span>
              <CsTooltip :text="$t('hid_monitor.consumer_page_hint')" position="bottom">
                <CircleHelp class="h-3.5 w-3.5 opacity-45" />
              </CsTooltip>
            </div>
            <div class="mt-3 flex min-h-[72px] flex-wrap content-start gap-2">
              <span
                v-for="usage in pressedConsumerUsages"
                :key="`cc-${usage}`"
                class="rounded-xl border border-(--cs-accent-orange)/25 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 cs-mono text-[11px] text-(--cs-accent-orange)">
                CC {{ fmtHex(usage, 2) }}
              </span>
              <span v-if="pressedConsumerUsages.length === 0" class="self-center text-xs text-(--cs-text-secondary)">
                {{ $t('hid_monitor.none_pressed') }}
              </span>
            </div>
          </div>
        </div>

        <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3">
          <div class="text-[10px] font-bold uppercase tracking-[0.22em] text-(--cs-text-secondary)">{{ $t('hid_monitor.capture_notes') }}</div>
          <div class="mt-3 grid gap-2 text-[12px] leading-6 text-(--cs-text-secondary)">
            <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card)/55 px-3 py-2">{{ $t('hid_monitor.capture_note_latest') }}</div>
            <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card)/55 px-3 py-2">{{ $t('hid_monitor.capture_note_probe') }}</div>
            <div v-if="snapshot?.descriptors?.reportDescriptor?.error" class="rounded-xl border border-(--cs-accent-orange)/25 bg-(--cs-accent-orange)/10 px-3 py-2 text-(--cs-accent-orange)">
              {{ snapshot?.descriptors?.reportDescriptor?.error }}
            </div>
          </div>
        </div>
      </div>

      <div class="flex flex-col gap-4">
        <div class="cs-card">
          <div class="flex items-center justify-between">
            <div>
              <div class="flex items-center gap-1.5">
                <h3 class="text-sm font-black uppercase tracking-[0.22em] text-(--cs-text-primary)">{{ $t('hid_monitor.axes_runtime') }}</h3>
                <CsTooltip :text="$t('hid_monitor.axes_runtime_tooltip')" position="bottom">
                  <CircleHelp class="h-3.5 w-3.5 text-(--cs-text-secondary) opacity-55" />
                </CsTooltip>
              </div>
              <div class="mt-1 text-[11px] text-(--cs-text-secondary)">{{ $t('hid_monitor.axes_runtime_hint') }}</div>
            </div>
            <div class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) px-2 py-1 text-[10px] text-(--cs-text-secondary)">
              {{ axes.length }} {{ $t('hid_monitor.items') }}
            </div>
          </div>

          <div class="mt-4 space-y-3">
            <div
              v-for="axis in axes"
              :key="`${axis.usagePage}-${axis.usage}-${axis.role}`"
              class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/72 p-3 shadow-[inset_0_1px_0_rgba(255,255,255,0.04)]">
              <div class="flex flex-wrap items-center justify-between gap-2">
                <div class="flex flex-wrap items-center gap-2">
                  <span class="rounded-lg border border-(--cs-accent-blue)/20 bg-(--cs-accent-blue)/10 px-2 py-1 text-[10px] font-bold uppercase tracking-[0.18em] text-(--cs-accent-blue)">{{ axis.role }}</span>
                  <span class="cs-mono text-[11px] text-(--cs-text-secondary)">Pg {{ fmtHex(axis.usagePage, 2) }} / Us {{ fmtHex(axis.usage, 2) }}</span>
                  <span class="cs-mono text-[11px] text-(--cs-text-secondary)">RID {{ fmtHex(axis.reportId, 2) }}</span>
                </div>
                <div class="cs-mono text-xs font-bold text-(--cs-text-primary)">
                  {{ axis.raw }} / {{ axis.signedRaw }}
                </div>
              </div>

              <div class="mt-3 h-2 overflow-hidden rounded-full bg-(--cs-border)">
                <div
                  class="h-full rounded-full bg-linear-to-r from-(--cs-accent-blue) via-(--cs-accent-purple) to-(--cs-accent-red) shadow-[0_0_18px_rgba(59,130,246,0.18)]"
                  :style="{ width: `${normalizedPercent(axis.normalized)}%` }"></div>
              </div>

              <div class="mt-3 grid grid-cols-2 gap-2 text-[11px] text-(--cs-text-secondary) xl:grid-cols-5">
                <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card)/60 px-2 py-1.5">
                  <div class="text-[9px] uppercase tracking-[0.18em]">{{ $t('hid_monitor.raw') }}</div>
                  <div class="cs-mono mt-1 text-(--cs-text-primary)">{{ axis.raw }}</div>
                </div>
                <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card)/60 px-2 py-1.5">
                  <div class="text-[9px] uppercase tracking-[0.18em]">{{ $t('hid_monitor.signed') }}</div>
                  <div class="cs-mono mt-1 text-(--cs-text-primary)">{{ axis.signedRaw }}</div>
                </div>
                <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card)/60 px-2 py-1.5">
                  <div class="text-[9px] uppercase tracking-[0.18em]">{{ $t('hid_monitor.normalized') }}</div>
                  <div class="cs-mono mt-1 text-(--cs-text-primary)">{{ axis.normalized.toFixed(5) }}</div>
                </div>
                <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card)/60 px-2 py-1.5">
                  <div class="text-[9px] uppercase tracking-[0.18em]">{{ $t('hid_monitor.logical_range') }}</div>
                  <div class="cs-mono mt-1 text-(--cs-text-primary)">{{ axis.logicalMin }}..{{ axis.logicalMax }}</div>
                </div>
                <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card)/60 px-2 py-1.5">
                  <div class="text-[9px] uppercase tracking-[0.18em]">{{ $t('hid_monitor.bits') }}</div>
                  <div class="cs-mono mt-1 text-(--cs-text-primary)">{{ axis.bitSize }} / {{ axis.reportCount }}</div>
                </div>
              </div>
            </div>
            <div v-if="axes.length === 0" class="rounded-2xl border border-dashed border-(--cs-border) px-4 py-10 text-center text-sm text-(--cs-text-secondary)">
              {{ $t('hid_monitor.no_axes') }}
            </div>
          </div>
        </div>

        <div class="cs-card">
          <div class="flex items-center justify-between">
            <div class="flex items-center gap-1.5">
              <h3 class="text-sm font-black uppercase tracking-[0.22em] text-(--cs-text-primary)">{{ $t('hid_monitor.descriptor_tables') }}</h3>
              <CsTooltip :text="$t('hid_monitor.descriptor_tables_hint')" position="bottom">
                <CircleHelp class="h-3.5 w-3.5 text-(--cs-text-secondary) opacity-55" />
              </CsTooltip>
            </div>
            <div class="text-[11px] text-(--cs-text-secondary)">
              {{ $t('hid_monitor.link_collections', { count: linkCollections.length }) }}
            </div>
          </div>

          <div class="mt-4 grid gap-4 lg:grid-cols-2">
            <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/72 p-3">
              <div class="mb-2 text-[10px] font-bold uppercase tracking-[0.22em] text-(--cs-text-secondary)">{{ $t('hid_monitor.input_value_caps') }}</div>
              <div class="max-h-[240px] overflow-auto rounded-xl border border-(--cs-border) bg-black/20">
                <table class="min-w-full cs-mono text-[10px]">
                  <thead class="sticky top-0 bg-(--cs-bg-card)">
                    <tr class="text-left text-(--cs-text-secondary)">
                      <th class="px-2 py-2">Usage</th>
                      <th class="px-2 py-2">RID</th>
                      <th class="px-2 py-2">Bits</th>
                      <th class="px-2 py-2">Range</th>
                    </tr>
                  </thead>
                  <tbody>
                    <tr v-for="(cap, index) in inputValueCaps" :key="`iv-${index}`" class="border-t border-(--cs-border)/40 text-(--cs-text-primary)">
                      <td class="px-2 py-1.5">P{{ fmtHex(cap.usagePage as number, 2) }} {{ fmtHex(cap.usageMin as number, 2) }}-{{ fmtHex(cap.usageMax as number, 2) }}</td>
                      <td class="px-2 py-1.5">{{ fmtHex(cap.reportId as number, 2) }}</td>
                      <td class="px-2 py-1.5">{{ cap.bitSize }}</td>
                      <td class="px-2 py-1.5">{{ cap.logicalMin }}..{{ cap.logicalMax }}</td>
                    </tr>
                  </tbody>
                </table>
              </div>
            </div>

            <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/72 p-3">
              <div class="mb-2 text-[10px] font-bold uppercase tracking-[0.22em] text-(--cs-text-secondary)">{{ $t('hid_monitor.input_button_caps') }}</div>
              <div class="max-h-[240px] overflow-auto rounded-xl border border-(--cs-border) bg-black/20">
                <table class="min-w-full cs-mono text-[10px]">
                  <thead class="sticky top-0 bg-(--cs-bg-card)">
                    <tr class="text-left text-(--cs-text-secondary)">
                      <th class="px-2 py-2">Usage</th>
                      <th class="px-2 py-2">RID</th>
                      <th class="px-2 py-2">Link</th>
                    </tr>
                  </thead>
                  <tbody>
                    <tr v-for="(cap, index) in inputButtonCaps" :key="`ib-${index}`" class="border-t border-(--cs-border)/40 text-(--cs-text-primary)">
                      <td class="px-2 py-1.5">P{{ fmtHex(cap.usagePage as number, 2) }} {{ fmtHex(cap.usageMin as number, 2) }}-{{ fmtHex(cap.usageMax as number, 2) }}</td>
                      <td class="px-2 py-1.5">{{ fmtHex(cap.reportId as number, 2) }}</td>
                      <td class="px-2 py-1.5">{{ cap.linkCollection }}</td>
                    </tr>
                  </tbody>
                </table>
              </div>
            </div>
          </div>
        </div>
      </div>

      <div class="flex flex-col gap-4">
        <div class="cs-card">
          <div class="flex items-center gap-1.5">
            <h3 class="text-sm font-black uppercase tracking-[0.22em] text-(--cs-text-primary)">{{ $t('hid_monitor.runtime_summary') }}</h3>
            <CsTooltip :text="$t('hid_monitor.runtime_summary_hint')" position="bottom">
              <CircleHelp class="h-3.5 w-3.5 text-(--cs-text-secondary) opacity-55" />
            </CsTooltip>
          </div>
          <div class="mt-4 grid grid-cols-2 gap-3">
            <div v-for="item in runtimeCards" :key="item.label" class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3">
              <div class="flex items-center gap-1.5 text-[10px] font-bold uppercase tracking-[0.2em] text-(--cs-text-secondary)">
                <span>{{ item.label }}</span>
                <CsTooltip v-if="item.tooltip" :text="item.tooltip" position="top">
                  <CircleHelp class="h-3.5 w-3.5 opacity-45" />
                </CsTooltip>
              </div>
              <div class="mt-2 cs-mono text-sm font-bold text-(--cs-text-primary)">{{ item.value }}</div>
            </div>
          </div>
        </div>

        <div class="cs-card">
          <div class="flex items-center gap-1.5">
            <h3 class="text-sm font-black uppercase tracking-[0.22em] text-(--cs-text-primary)">{{ $t('hid_monitor.probe_results') }}</h3>
            <CsTooltip :text="$t('hid_monitor.probe_results_hint')" position="bottom">
              <CircleHelp class="h-3.5 w-3.5 text-(--cs-text-secondary) opacity-55" />
            </CsTooltip>
          </div>
          <div class="mt-4 space-y-3">
            <div v-if="probeErrors.length > 0" class="rounded-2xl border border-(--cs-accent-red)/25 bg-(--cs-accent-red)/10 p-3 text-xs text-(--cs-accent-red)">
              <div v-for="(error, index) in probeErrors" :key="`pe-${index}`">{{ error }}</div>
            </div>
            <div v-for="report in featureReports" :key="`fr-${report.reportId}`" class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3">
              <div class="flex items-center justify-between gap-3">
                <div class="cs-mono text-xs font-bold text-(--cs-text-primary)">Feature {{ fmtHex(report.reportId, 2) }}</div>
                <div :class="report.success ? 'text-(--cs-accent-green)' : 'text-(--cs-accent-red)'" class="text-[10px] font-bold uppercase tracking-[0.18em]">
                  {{ report.success ? $t('hid_monitor.success') : $t('hid_monitor.failed') }}
                </div>
              </div>
              <pre class="cs-mono mt-3 max-h-[120px] overflow-auto whitespace-pre-wrap break-all text-[10px] leading-5 text-(--cs-text-primary)">{{ report.hex || report.error || '-' }}</pre>
            </div>
            <div v-if="featureReports.length === 0 && probeErrors.length === 0" class="rounded-2xl border border-dashed border-(--cs-border) px-4 py-8 text-center text-sm text-(--cs-text-secondary)">
              {{ $t('hid_monitor.no_probe_data') }}
            </div>
          </div>
        </div>

        <div class="cs-card">
          <div class="flex items-center gap-1.5">
            <h3 class="text-sm font-black uppercase tracking-[0.22em] text-(--cs-text-primary)">{{ $t('hid_monitor.link_collection_tree') }}</h3>
            <CsTooltip :text="$t('hid_monitor.link_collection_tree_hint')" position="bottom">
              <CircleHelp class="h-3.5 w-3.5 text-(--cs-text-secondary) opacity-55" />
            </CsTooltip>
          </div>
          <div class="mt-4 max-h-[300px] overflow-auto rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3">
            <div v-for="(node, index) in linkCollections" :key="`lc-${index}`" class="border-b border-(--cs-border)/40 py-2 last:border-b-0">
              <div class="cs-mono text-[11px] font-bold text-(--cs-text-primary)">#{{ index }} P{{ fmtHex(node.linkUsagePage as number, 2) }} / {{ fmtHex(node.linkUsage as number, 2) }}</div>
              <div class="mt-1 grid grid-cols-2 gap-2 text-[10px] text-(--cs-text-secondary)">
                <span>Parent {{ node.parent }}</span>
                <span>First {{ node.firstChild }}</span>
                <span>Next {{ node.nextSibling }}</span>
                <span>Type {{ node.collectionType }}</span>
              </div>
            </div>
            <div v-if="linkCollections.length === 0" class="text-sm text-(--cs-text-secondary)">
              {{ $t('hid_monitor.no_link_collections') }}
            </div>
          </div>
        </div>
      </div>
    </section>
  </div>
</template>

<script setup lang="ts">
import { computed, inject } from 'vue'
import { useI18n } from 'vue-i18n'
import { CircleHelp, Copy, Radar, RefreshCw } from 'lucide-vue-next'
import type { AppState } from '@/types/ipc'
import CsTooltip from '../components/CsTooltip.vue'

const props = defineProps<{ state: AppState }>()
const toast = inject<any>('toast', null)
const { t } = useI18n()

const snapshot = computed(() => props.state.hidMonitor.snapshot)
const axes = computed(() => snapshot.value?.axes || [])
const pressedButtonUsages = computed(() => snapshot.value?.buttons?.pressedUsages || [])
const pressedConsumerUsages = computed(() => snapshot.value?.buttons?.pressedConsumerUsages || [])
const inputValueCaps = computed(() => snapshot.value?.descriptors?.inputValueCaps || [])
const inputButtonCaps = computed(() => snapshot.value?.descriptors?.inputButtonCaps || [])
const linkCollections = computed(() => snapshot.value?.descriptors?.linkCollections || [])
const featureReports = computed(() => props.state.hidMonitor.probeResult?.featureReports || [])
const probeErrors = computed(() => {
  const errors = [...(props.state.hidMonitor.probeResult?.errors || [])]
  if (props.state.hidMonitor.probeResult?.error) errors.unshift(props.state.hidMonitor.probeResult.error)
  return errors
})

const summaryCards = computed(() => [
  { label: t('hid_monitor.vendor_product'), value: `${fmtHex(snapshot.value?.device?.vendorId)} / ${fmtHex(snapshot.value?.device?.productId)}`, tooltip: t('hid_monitor.vendor_product_hint') },
  { label: t('hid_monitor.usage'), value: `${fmtHex(snapshot.value?.device?.usagePage)} / ${fmtHex(snapshot.value?.device?.usage)}`, tooltip: t('hid_monitor.usage_hint') },
  { label: t('hid_monitor.data_source'), value: snapshot.value?.device?.dataSource || '-', tooltip: t('hid_monitor.data_source_hint') },
  { label: t('hid_monitor.report_size'), value: `${snapshot.value?.device?.inputReportByteLength ?? 0}/${snapshot.value?.device?.outputReportByteLength ?? 0}/${snapshot.value?.device?.featureReportByteLength ?? 0}`, tooltip: t('hid_monitor.report_size_hint') },
  { label: t('hid_monitor.connection'), value: snapshot.value?.device?.connectionType || '-', tooltip: t('hid_monitor.connection_hint') },
  { label: t('hid_monitor.path_short'), value: shorten(snapshot.value?.device?.devicePath || '-'), tooltip: t('hid_monitor.path_short_hint') },
])

const runtimeCards = computed(() => [
  { label: t('hid_monitor.buttons_hex'), value: snapshot.value?.runtime?.buttonsHex || '-', tooltip: t('hid_monitor.buttons_hex_hint') },
  { label: 'LT / RT', value: `${snapshot.value?.runtime?.triggerL ?? 0} / ${snapshot.value?.runtime?.triggerR ?? 0}`, tooltip: t('hid_monitor.trigger_pair_hint') },
  { label: 'LX / LY', value: `${fmtFloat(snapshot.value?.runtime?.leftStickX)} / ${fmtFloat(snapshot.value?.runtime?.leftStickY)}`, tooltip: t('hid_monitor.left_stick_pair_hint') },
  { label: 'RX / RY', value: `${fmtFloat(snapshot.value?.runtime?.rightStickX)} / ${fmtFloat(snapshot.value?.runtime?.rightStickY)}`, tooltip: t('hid_monitor.right_stick_pair_hint') },
  { label: t('hid_monitor.report_rate'), value: fmtFloat(snapshot.value?.runtime?.reportRateHz, 1, ' Hz'), tooltip: t('hid_monitor.report_rate_hint') },
  { label: t('hid_monitor.jitter'), value: fmtFloat(snapshot.value?.runtime?.jitterMs, 3, ' ms'), tooltip: t('hid_monitor.jitter_hint') },
  { label: t('hid_monitor.latency'), value: fmtFloat(snapshot.value?.runtime?.latencyMs, 3, ' ms'), tooltip: t('hid_monitor.latency_hint') },
  { label: t('hid_monitor.hat'), value: snapshot.value?.runtime?.hatAvailable ? String(snapshot.value?.runtime?.hatValue) : '-', tooltip: t('hid_monitor.hat_hint') },
])

function normalizedPercent(value?: number) {
  const v = typeof value === 'number' ? value : 0
  return Math.max(0, Math.min(100, ((v + 1) / 2) * 100))
}

function fmtHex(value?: number, pad = 4) {
  if (typeof value !== 'number' || Number.isNaN(value)) return '-'
  return `0x${value.toString(16).toUpperCase().padStart(pad, '0')}`
}

function fmtFloat(value?: number, digits = 4, suffix = '') {
  if (typeof value !== 'number' || Number.isNaN(value)) return '-'
  return `${value.toFixed(digits)}${suffix}`
}

function fmtTimestamp(value?: number) {
  if (!value) return '-'
  return `${value} us`
}

function shorten(value: string) {
  if (value.length <= 26) return value
  return `${value.slice(0, 10)}...${value.slice(-12)}`
}

function postMessage(payload: Record<string, unknown>) {
  if (!(window as any).chrome?.webview) return
  ;(window as any).chrome.webview.postMessage(JSON.stringify(payload))
}

function requestSnapshot() {
  postMessage({ type: 'get_hid_monitor_snapshot' })
}

function probeFeatures() {
  postMessage({ type: 'probe_hid_feature_reports' })
}

async function copyText(text: string, successKey: string) {
  try {
    await navigator.clipboard.writeText(text)
    toast?.show(t(successKey), 'success', 1800)
  } catch {
    toast?.show(t('hid_monitor.copy_failed'), 'error', 1800)
  }
}

function copySnapshot() {
  copyText(JSON.stringify(snapshot.value || {}, null, 2), 'hid_monitor.copy_snapshot_ok')
}

function copyReportHex() {
  copyText(snapshot.value?.rawInputReport?.hex || '', 'hid_monitor.copy_report_ok')
}
</script>
