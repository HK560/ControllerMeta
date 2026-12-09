<template>
  <div class="h-full w-full flex flex-col bg-(--cs-bg-primary) text-(--cs-text-primary) overflow-hidden">
    <!-- 顶部工具栏 -->
    <header class="relative z-30 px-4 py-2.5 border-b border-(--cs-border) bg-(--cs-bg-card) flex flex-wrap items-center justify-between gap-3 shrink-0">
      <div class="flex items-center gap-2.5 min-w-0">
        <span
          class="inline-block w-2.5 h-2.5 rounded-full shrink-0"
          :class="loading ? 'bg-(--cs-accent-orange) animate-pulse' : (report?.devices.length ? 'bg-(--cs-accent-green)' : 'bg-(--cs-text-secondary)/40')"
        />
        <h1 class="text-sm font-bold tracking-wide truncate">
          {{ $t('tools.items.device_info_dump.title') }}
        </h1>
        <span
          v-if="report"
          class="px-2 py-0.5 text-[10px] font-bold cs-mono rounded bg-(--cs-bg-primary) text-(--cs-text-secondary) border border-(--cs-border) shrink-0"
        >
          {{ report.summary.physicalDeviceCount }} {{ $t('tools.items.device_info_dump.devices_unit') }} · {{ report.scanDurationMs.toFixed(0) }}ms
        </span>
      </div>

      <div class="flex flex-wrap items-center gap-2 shrink-0">
        <div class="px-2.5 py-1 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60">
          <CsCheckbox
            v-model="includePhantomNodes"
            color="blue"
            :box-size="15"
            :font-size="12"
            @change="refreshDump"
          >
            {{ $t('tools.items.device_info_dump.include_phantom') }}
          </CsCheckbox>
        </div>

        <!-- 导出作用域切换：当未选中设备（如系统环境视图）时锁定并诚实回退到 all -->
        <RubberSegment
          :model-value="effectiveExportScope"
          :items="scopeOptions"
          :disabled="!selectedDevice"
          size="sm"
          :equal-slots="false"
          @update:model-value="val => (exportScope = val)"
        />

        <!-- 复制下拉操作按钮（复制文本 / 复制 JSON） -->
        <div ref="copyMenuRef" class="relative">
          <button
            type="button"
            :disabled="!report"
            aria-haspopup="menu"
            :aria-expanded="openMenu === 'copy'"
            @click="toggleMenu('copy')"
            class="px-2.5 py-1.5 text-xs font-medium rounded-lg border transition-colors flex items-center gap-1.5 disabled:opacity-40"
            :class="openMenu === 'copy'
              ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue)/10 text-(--cs-accent-blue)'
              : 'border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue)'"
          >
            <Check
              v-if="copiedKind === 'text' || copiedKind === 'json'"
              class="w-3.5 h-3.5 text-(--cs-accent-green)"
            />
            <Copy v-else class="w-3.5 h-3.5" />
            <span>{{ (copiedKind === 'text' || copiedKind === 'json') ? $t('tools.items.device_info_dump.copied') : $t('tools.items.device_info_dump.copy_menu') }}</span>
            <ChevronDown
              class="w-3.5 h-3.5 shrink-0 transition-transform opacity-70"
              :class="{ 'rotate-180 text-(--cs-accent-blue)': openMenu === 'copy' }"
            />
          </button>

          <Transition name="ds-dropdown">
            <div
              v-if="openMenu === 'copy'"
              role="menu"
              class="absolute right-0 top-full mt-1.5 z-50 min-w-44 rounded-xl border border-(--cs-border) bg-(--cs-bg-card) shadow-xl shadow-black/20 py-1 overflow-hidden"
            >
              <button
                type="button"
                role="menuitem"
                @click="handleCopyMenuAction('text')"
                class="w-full px-3 py-2 text-xs text-left flex items-center gap-2 text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors whitespace-nowrap"
              >
                <FileText class="w-3.5 h-3.5 shrink-0 text-(--cs-text-secondary)" />
                <span>{{ $t('tools.items.device_info_dump.copy_text') }}</span>
                <Check
                  v-if="copiedKind === 'text'"
                  class="w-3.5 h-3.5 text-(--cs-accent-green) shrink-0 ml-auto"
                />
              </button>
              <button
                type="button"
                role="menuitem"
                @click="handleCopyMenuAction('json')"
                class="w-full px-3 py-2 text-xs text-left flex items-center gap-2 text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors whitespace-nowrap"
              >
                <FileJson class="w-3.5 h-3.5 shrink-0 text-(--cs-text-secondary)" />
                <span>{{ $t('tools.items.device_info_dump.copy_json') }}</span>
                <Check
                  v-if="copiedKind === 'json'"
                  class="w-3.5 h-3.5 text-(--cs-accent-green) shrink-0 ml-auto"
                />
              </button>
            </div>
          </Transition>
        </div>

        <!-- 导出下拉操作按钮（.txt / .json） -->
        <div ref="exportMenuRef" class="relative">
          <button
            type="button"
            :disabled="!report"
            aria-haspopup="menu"
            :aria-expanded="openMenu === 'export'"
            @click="toggleMenu('export')"
            class="px-2.5 py-1.5 text-xs font-medium rounded-lg border transition-colors flex items-center gap-1.5 disabled:opacity-40"
            :class="openMenu === 'export'
              ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue)/10 text-(--cs-accent-blue)'
              : 'border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue)'"
          >
            <Download class="w-3.5 h-3.5" />
            <span>{{ $t('tools.items.device_info_dump.export_menu') }}</span>
            <ChevronDown
              class="w-3.5 h-3.5 shrink-0 transition-transform opacity-70"
              :class="{ 'rotate-180 text-(--cs-accent-blue)': openMenu === 'export' }"
            />
          </button>

          <Transition name="ds-dropdown">
            <div
              v-if="openMenu === 'export'"
              role="menu"
              class="absolute right-0 top-full mt-1.5 z-50 min-w-44 rounded-xl border border-(--cs-border) bg-(--cs-bg-card) shadow-xl shadow-black/20 py-1 overflow-hidden"
            >
              <button
                type="button"
                role="menuitem"
                @click="handleExportMenuAction('txt')"
                class="w-full px-3 py-2 text-xs text-left flex items-center gap-2 text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors whitespace-nowrap"
              >
                <FileText class="w-3.5 h-3.5 shrink-0 text-(--cs-text-secondary)" />
                <span>{{ $t('tools.items.device_info_dump.export_txt') }}</span>
              </button>
              <button
                type="button"
                role="menuitem"
                @click="handleExportMenuAction('json')"
                class="w-full px-3 py-2 text-xs text-left flex items-center gap-2 text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors whitespace-nowrap"
              >
                <FileJson class="w-3.5 h-3.5 shrink-0 text-(--cs-text-secondary)" />
                <span>{{ $t('tools.items.device_info_dump.export_json') }}</span>
              </button>
            </div>
          </Transition>
        </div>

        <button
          type="button"
          :disabled="loading"
          @click="refreshDump"
          class="px-3 py-1.5 text-xs font-medium rounded-lg bg-(--cs-accent-blue) text-white hover:opacity-90 transition-opacity flex items-center gap-1.5 disabled:opacity-50"
        >
          <RefreshCw class="w-3.5 h-3.5" :class="{ 'animate-spin': loading }" />
          <span>{{ $t('tools.items.device_info_dump.refresh') }}</span>
        </button>
      </div>
    </header>

    <!-- 主体双栏工作区 -->
    <div class="flex-1 min-h-0 flex overflow-hidden">
      <!-- 左侧设备列表与环境切换栏 -->
      <aside class="w-72 shrink-0 border-r border-(--cs-border) bg-(--cs-bg-card)/45 flex flex-col min-h-0">
        <div class="p-3 border-b border-(--cs-border)/70 space-y-2 shrink-0">
          <div class="relative">
            <Search class="w-3.5 h-3.5 text-(--cs-text-secondary) absolute left-2.5 top-1/2 -translate-y-1/2 pointer-events-none" />
            <input
              v-model="searchQuery"
              type="text"
              :placeholder="$t('tools.items.device_info_dump.search_placeholder')"
              class="w-full pl-8 pr-3 py-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-xs text-(--cs-text-primary) placeholder:text-(--cs-text-secondary)/60 focus:outline-none focus:border-(--cs-accent-blue)"
            />
          </div>
          <div class="flex items-center justify-between text-[10px] cs-mono text-(--cs-text-secondary) px-0.5">
            <span>HID {{ report?.summary.hidInterfaceCount ?? 0 }} · XI {{ report?.summary.xinputSlotCount ?? 0 }} · DI {{ report?.summary.directInputCount ?? 0 }}</span>
            <span>GI {{ report?.summary.gameInputCount ?? 0 }} · SI {{ report?.summary.steamInputCount ?? 0 }}</span>
          </div>
        </div>

        <div class="flex-1 overflow-y-auto p-2.5 space-y-2">
          <div
            v-if="filteredDevices.length === 0 && !loading"
            class="p-6 text-center text-xs text-(--cs-text-secondary)"
          >
            {{ $t('tools.items.device_info_dump.no_matching_devices') }}
          </div>

          <button
            v-for="dev in filteredDevices"
            :key="dev.key"
            type="button"
            @click="selectedTarget = dev.key"
            class="w-full text-left p-2.5 rounded-xl border transition-all space-y-1.5"
            :class="selectedTarget === dev.key
              ? 'bg-(--cs-accent-blue)/12 border-(--cs-accent-blue) shadow-sm'
              : 'bg-(--cs-bg-card) border-(--cs-border) hover:border-(--cs-accent-blue)/45 hover:bg-(--cs-bg-card-hover)/60'"
          >
            <div class="flex items-start justify-between gap-2">
              <span class="text-xs font-semibold text-(--cs-text-primary) line-clamp-2 leading-snug">
                {{ dev.displayName }}
              </span>
              <span
                v-if="hasDeviceAlerts(dev)"
                class="w-2 h-2 rounded-full bg-(--cs-accent-orange) shrink-0 mt-1"
              />
            </div>

            <div class="flex items-center justify-between gap-2 text-[11px] cs-mono text-(--cs-text-secondary)">
              <span>{{ dev.vidHex }}:{{ dev.pidHex }}</span>
              <span class="px-1.5 py-0.5 rounded bg-(--cs-bg-primary) border border-(--cs-border) text-[10px]">
                {{ dev.transport }}
              </span>
            </div>

            <div class="flex flex-wrap gap-1">
              <span
                v-for="api in dev.protocolCapabilities?.apiSupport ?? []"
                :key="api"
                class="px-1.5 py-0.5 rounded text-[9px] font-bold uppercase cs-mono bg-(--cs-bg-primary)/80 text-(--cs-text-secondary) border border-(--cs-border)/80"
              >
                {{ api }}
              </span>
              <span
                v-if="dev.protocolCapabilities?.hidProtocol && dev.protocolCapabilities.hidProtocol !== 'none' && dev.protocolCapabilities.hidProtocol !== 'generic'"
                class="px-1.5 py-0.5 rounded text-[9px] font-bold uppercase cs-mono bg-(--cs-accent-purple)/15 text-(--cs-accent-purple) border border-(--cs-accent-purple)/30"
              >
                {{ dev.protocolCapabilities.hidProtocol }}
              </span>
              <span
                v-if="dev.blockedRecords.length > 0"
                class="px-1.5 py-0.5 rounded text-[9px] font-bold uppercase bg-(--cs-accent-red)/15 text-(--cs-accent-red) border border-(--cs-accent-red)/30"
              >
                BLOCKED
              </span>
            </div>
          </button>
        </div>

        <div class="p-2.5 border-t border-(--cs-border)/70 shrink-0">
          <button
            type="button"
            @click="selectedTarget = '__env__'"
            class="w-full px-3 py-2 rounded-xl border text-xs font-medium flex items-center justify-between transition-colors"
            :class="selectedTarget === '__env__'
              ? 'bg-(--cs-accent-blue)/15 border-(--cs-accent-blue) text-(--cs-accent-blue)'
              : 'bg-(--cs-bg-card) border-(--cs-border) text-(--cs-text-primary) hover:border-(--cs-accent-blue)/50'"
          >
            <span class="flex items-center gap-2">
              <Cpu class="w-3.5 h-3.5" />
              <span>{{ $t('tools.items.device_info_dump.system_env_btn') }}</span>
            </span>
            <span v-if="report?.blockedDevices.length" class="px-1.5 py-0.5 rounded text-[10px] cs-mono bg-(--cs-accent-orange)/15 text-(--cs-accent-orange)">
              {{ report.blockedDevices.length }}
            </span>
          </button>
        </div>
      </aside>

      <!-- 右侧详情工作台 -->
      <main class="flex-1 min-w-0 flex flex-col overflow-hidden">
        <div
          v-if="errorMsg"
          class="m-4 rounded-lg border border-(--cs-accent-red)/40 bg-(--cs-accent-red)/10 px-4 py-2.5 text-xs text-(--cs-accent-red) shrink-0"
        >
          {{ errorMsg }}
        </div>

        <div
          v-if="loading && !report"
          class="flex-1 flex flex-col items-center justify-center gap-2 text-xs text-(--cs-text-secondary)"
        >
          <RefreshCw class="w-6 h-6 animate-spin text-(--cs-accent-blue)" />
          <span>{{ $t('tools.items.device_info_dump.loading') }}</span>
        </div>

        <SystemEnvironmentPanel
          v-else-if="selectedTarget === '__env__' && report"
          :environment="report.environment"
          :blocked-devices="report.blockedDevices"
          :unpaired-apis="report.unpairedApis"
        />

        <div
          v-else-if="!selectedDevice"
          class="flex-1 flex flex-col items-center justify-center p-8 text-center gap-2"
        >
          <Gamepad2 class="w-10 h-10 text-(--cs-text-secondary)/40" />
          <p class="text-sm font-semibold">{{ $t('tools.items.device_info_dump.empty_title') }}</p>
          <p class="text-xs text-(--cs-text-secondary) max-w-md">{{ $t('tools.items.device_info_dump.empty_desc') }}</p>
        </div>

        <!-- 选中物理设备详情工作台 -->
        <div v-else class="flex-1 min-h-0 flex flex-col overflow-hidden">
          <div class="p-4 pb-3 border-b border-(--cs-border) bg-(--cs-bg-card)/40 space-y-3 shrink-0">
            <div class="flex flex-wrap items-start justify-between gap-3">
              <div class="min-w-0">
                <div class="flex flex-wrap items-center gap-2">
                  <h2 class="text-base font-bold text-(--cs-text-primary) truncate">
                    {{ selectedDevice.displayName }}
                  </h2>
                  <span class="px-2 py-0.5 rounded text-[11px] font-bold cs-mono bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) border border-(--cs-accent-orange)/30">
                    {{ selectedDevice.vidHex }} : {{ selectedDevice.pidHex }}
                  </span>
                  <span class="px-2 py-0.5 rounded text-[11px] font-semibold bg-(--cs-bg-card) text-(--cs-text-primary) border border-(--cs-border)">
                    {{ selectedDevice.transport }}
                  </span>
                  <span
                    v-if="selectedDevice.usbInfo?.available && primaryInterruptEndpoint"
                    class="px-2 py-0.5 rounded text-[11px] font-bold cs-mono bg-(--cs-accent-green)/15 text-(--cs-accent-green) border border-(--cs-accent-green)/30"
                  >
                    {{ selectedDevice.usbInfo.speedName }} · {{ Math.round(primaryInterruptEndpoint.nominalPollingRateHz) }} Hz
                  </span>
                </div>
                <div class="mt-1 flex flex-wrap items-center gap-x-4 gap-y-1 text-[11px] text-(--cs-text-secondary) cs-mono select-text">
                  <span v-if="selectedDevice.manufacturer">{{ $t('tools.items.device_info_dump.mfr') }}: {{ selectedDevice.manufacturer }}</span>
                  <span v-if="selectedDevice.serialNumber">{{ $t('tools.items.device_info_dump.serial') }}: {{ selectedDevice.serialNumber }}</span>
                  <span>bcdDevice: {{ selectedDevice.bcdDeviceStr }}</span>
                  <CsTooltip
                    v-if="selectedDevice.containerId"
                    :text="copiedKind === 'container' ? $t('tools.items.device_info_dump.container_copied') : $t('tools.items.device_info_dump.copy_container_id')"
                    position="bottom"
                  >
                    <button
                      type="button"
                      @click="copyContainerId(selectedDevice.containerId)"
                      class="hover:text-(--cs-accent-blue) transition-colors"
                      :class="{ 'text-(--cs-accent-green)': copiedKind === 'container' }"
                    >
                      Container: {{ selectedDevice.containerId }}
                    </button>
                  </CsTooltip>
                </div>
              </div>

              <div class="flex flex-wrap items-center gap-1.5">
                <span
                  v-for="drv in selectedDevice.protocolCapabilities?.driverProtocols ?? []"
                  :key="`drv-${drv}`"
                  class="px-2 py-0.5 rounded text-[10px] font-bold uppercase cs-mono bg-(--cs-accent-blue)/15 text-(--cs-accent-blue) border border-(--cs-accent-blue)/30"
                >
                  DRV:{{ drv }}
                </span>
                <span
                  v-if="selectedDevice.protocolCapabilities?.hidProtocol && selectedDevice.protocolCapabilities.hidProtocol !== 'none'"
                  class="px-2 py-0.5 rounded text-[10px] font-bold uppercase cs-mono bg-(--cs-accent-purple)/15 text-(--cs-accent-purple) border border-(--cs-accent-purple)/30"
                >
                  HID:{{ selectedDevice.protocolCapabilities.hidProtocol }}
                </span>
              </div>
            </div>

            <RubberSegment
              v-model="activeTab"
              :items="detailTabs"
              size="sm"
              :equal-slots="false"
            />
          </div>

          <div class="flex-1 overflow-y-auto p-4 space-y-4">
            <DeviceOverviewSection
              v-if="activeTab === 'overview'"
              :device="selectedDevice"
            />

            <template v-else-if="activeTab === 'tree'">
              <section v-if="selectedDevice.notableDrivers.length > 0" class="cs-card space-y-2">
                <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
                  {{ $t('tools.items.device_info_dump.notable_drivers_title') }}
                </h3>
                <div class="flex flex-wrap gap-2">
                  <div
                    v-for="drv in selectedDevice.notableDrivers"
                    :key="drv.driver"
                    class="px-2.5 py-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 text-xs"
                  >
                    <span class="cs-mono font-bold text-(--cs-accent-orange)">{{ drv.driver }}</span>
                    <span class="text-(--cs-text-secondary) ml-1.5">
                      ({{ resolveDriverCategory(drv.category) }}) — {{ resolveDriverNote(drv) }}
                    </span>
                  </div>
                </div>
              </section>

              <section class="cs-card space-y-3">
                <div class="flex flex-wrap items-center justify-between gap-2">
                  <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
                    {{ $t('tools.items.device_info_dump.section_pnp_tree') }} ({{ resolvedNodeCount }})
                  </h3>
                  <div class="flex items-center gap-2">
                    <button
                      type="button"
                      @click="setAllTreeExpanded(true)"
                      class="px-2.5 py-1 rounded border border-(--cs-border) bg-(--cs-bg-primary)/60 text-[11px] hover:border-(--cs-accent-blue) transition-colors"
                    >
                      {{ $t('tools.items.device_info_dump.expand_all') }}
                    </button>
                    <button
                      type="button"
                      @click="setAllTreeExpanded(false)"
                      class="px-2.5 py-1 rounded border border-(--cs-border) bg-(--cs-bg-primary)/60 text-[11px] hover:border-(--cs-accent-blue) transition-colors"
                    >
                      {{ $t('tools.items.device_info_dump.collapse_all') }}
                    </button>
                  </div>
                </div>

                <div v-if="selectedDevice.deviceTree.length === 0" class="py-6 text-center text-xs text-(--cs-text-secondary)">
                  {{ $t('tools.items.device_info_dump.tree_empty') }}
                </div>

                <div v-else class="space-y-2.5">
                  <PnpTreeBranch
                    v-for="root in selectedDevice.deviceTree"
                    :key="root.instanceId"
                    :node="root"
                    :expand-epoch="treeExpandEpoch"
                    :default-children-open="treeDefaultOpen"
                  />
                </div>
              </section>
            </template>

            <HidCapsSection
              v-else-if="activeTab === 'hid'"
              :interfaces="selectedDevice.hidInterfaces"
            />

            <div v-else-if="activeTab === 'raw'" class="cs-card !p-0 overflow-hidden flex flex-col">
              <div class="px-4 py-2.5 border-b border-(--cs-border) flex items-center justify-between gap-2 text-xs">
                <span class="cs-mono text-(--cs-text-secondary)">
                  {{ effectiveExportScope === 'single' ? $t('tools.items.device_info_dump.raw_scope_single') : $t('tools.items.device_info_dump.raw_scope_all') }}
                </span>
                <button
                  type="button"
                  @click="handleCopyText"
                  class="px-2.5 py-1 rounded border border-(--cs-border) bg-(--cs-bg-primary)/60 hover:border-(--cs-accent-blue) text-[11px]"
                >
                  {{ copiedKind === 'text' ? $t('tools.items.device_info_dump.copied') : $t('tools.items.device_info_dump.copy_text') }}
                </button>
              </div>
              <pre class="p-4 text-[11px] leading-relaxed cs-mono whitespace-pre overflow-x-auto select-text">{{ formattedTextDump }}</pre>
            </div>
          </div>
        </div>
      </main>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { Check, ChevronDown, Copy, Cpu, Download, FileJson, FileText, Gamepad2, RefreshCw, Search } from 'lucide-vue-next'
import CsCheckbox from '../../../components/CsCheckbox.vue'
import CsTooltip from '../../../components/CsTooltip.vue'
import RubberSegment from '../../../components/RubberSegment.vue'
import type { ToolHostContext } from '../../types'
import { useToolIpc } from '../../useToolIpc'
import { getWebView2Bridge } from '../../webviewBridge'
import DeviceOverviewSection from './components/DeviceOverviewSection.vue'
import HidCapsSection from './components/HidCapsSection.vue'
import PnpTreeBranch from './components/PnpTreeBranch.vue'
import SystemEnvironmentPanel from './components/SystemEnvironmentPanel.vue'
import {
  buildExportFilename,
  copyTextToClipboard,
  countTreeNodes,
  downloadTextFile,
  filterDevices,
  formatDeviceDumpText,
} from './formatters'
import type { DeviceDumpReport, NotableDriverDump, PhysicalDeviceDump } from './types'

const props = defineProps<{
  context: ToolHostContext
}>()

const { t, te } = useI18n()
const ipc = useToolIpc(props.context.toolId, props.context.windowId)

const loading = ref(false)
const errorMsg = ref('')
const report = ref<DeviceDumpReport | null>(null)
const includePhantomNodes = ref(false)
const searchQuery = ref('')
const selectedTarget = ref<string>('')
const activeTab = ref<'overview' | 'tree' | 'hid' | 'raw'>('overview')
const exportScope = ref<'single' | 'all'>('all')
const copiedKind = ref<'' | 'text' | 'json' | 'container'>('')
const openMenu = ref<null | 'copy' | 'export'>(null)
const copyMenuRef = ref<HTMLElement | null>(null)
const exportMenuRef = ref<HTMLElement | null>(null)
const treeExpandEpoch = ref(0)
const treeDefaultOpen = ref(true)

let scanSeq = 0
let debounceTimer: ReturnType<typeof setTimeout> | null = null

const filteredDevices = computed(() => filterDevices(report.value?.devices ?? [], searchQuery.value))

const selectedDevice = computed<PhysicalDeviceDump | null>(() => {
  if (!report.value || selectedTarget.value === '__env__') return null
  return report.value.devices.find((d) => d.key === selectedTarget.value) ?? null
})

const effectiveExportScope = computed<'single' | 'all'>(() =>
  selectedDevice.value ? exportScope.value : 'all',
)

const scopeOptions = computed(() => [
  { value: 'single' as const, label: t('tools.items.device_info_dump.scope_current') },
  { value: 'all' as const, label: t('tools.items.device_info_dump.scope_all') },
])

const resolvedNodeCount = computed(() => {
  if (!selectedDevice.value) return 0
  return selectedDevice.value.pnpNodes.length || countTreeNodes(selectedDevice.value.deviceTree)
})

const primaryInterruptEndpoint = computed(() => {
  const eps = selectedDevice.value?.usbInfo?.endpoints ?? []
  return eps.find((ep) => ep.direction === 'IN' && ep.transferType === 'Interrupt' && ep.nominalPollingRateHz > 0) ?? null
})

const detailTabs = computed(() => [
  { value: 'overview' as const, label: t('tools.items.device_info_dump.tab_overview') },
  {
    value: 'tree' as const,
    label: `${t('tools.items.device_info_dump.tab_tree')} (${resolvedNodeCount.value})`,
  },
  {
    value: 'hid' as const,
    label: `${t('tools.items.device_info_dump.tab_hid')} (${selectedDevice.value?.hidInterfaces.length ?? 0})`,
  },
  { value: 'raw' as const, label: t('tools.items.device_info_dump.tab_raw') },
])

const formattedTextDump = computed(() => {
  if (!report.value) return ''
  return formatDeviceDumpText(report.value, {
    scope: effectiveExportScope.value,
    deviceKey: selectedDevice.value?.key,
  })
})

function hasDeviceAlerts(dev: PhysicalDeviceDump): boolean {
  return dev.blockedRecords.length > 0 || dev.diagnostics.some((d) => d.severity === 'warn' || d.severity === 'error')
}

function setAllTreeExpanded(expanded: boolean) {
  treeDefaultOpen.value = expanded
  treeExpandEpoch.value++
}

function resolveDriverCategory(category: string): string {
  const key = `tools.items.device_info_dump.notable_cat_${category}`
  return te(key) ? t(key) : category
}

function resolveDriverNote(drv: NotableDriverDump): string {
  const slug = drv.driver.toLowerCase().replace(/[^a-z0-9]+/g, '_')
  const key = `tools.items.device_info_dump.driver_note_${slug}`
  return te(key) ? t(key) : drv.note
}

function showCopiedFeedback(kind: 'text' | 'json' | 'container') {
  copiedKind.value = kind
  setTimeout(() => {
    if (copiedKind.value === kind) copiedKind.value = ''
  }, 1800)
}

async function handleCopyText() {
  if (!formattedTextDump.value) return
  if (await copyTextToClipboard(formattedTextDump.value)) {
    showCopiedFeedback('text')
  }
}

async function handleCopyJson() {
  if (!report.value) return
  const payload = effectiveExportScope.value === 'single' && selectedDevice.value ? selectedDevice.value : report.value
  if (await copyTextToClipboard(JSON.stringify(payload, null, 2))) {
    showCopiedFeedback('json')
  }
}

async function copyContainerId(containerId: string) {
  if (await copyTextToClipboard(containerId)) {
    showCopiedFeedback('container')
  }
}

function closeMenus() {
  openMenu.value = null
}

function toggleMenu(kind: 'copy' | 'export') {
  openMenu.value = openMenu.value === kind ? null : kind
}

function handleDocumentMouseDown(event: MouseEvent) {
  if (!openMenu.value) return
  const target = event.target as Node | null
  const inCopy = !!(target && copyMenuRef.value?.contains(target))
  const inExport = !!(target && exportMenuRef.value?.contains(target))
  if (!inCopy && !inExport) {
    closeMenus()
  }
}

function handleDocumentKeydown(event: KeyboardEvent) {
  if (event.key === 'Escape' && openMenu.value) {
    closeMenus()
  }
}

function handleCopyMenuAction(kind: 'text' | 'json') {
  closeMenus()
  if (kind === 'text') {
    void handleCopyText()
  } else {
    void handleCopyJson()
  }
}

function handleExportMenuAction(ext: 'txt' | 'json') {
  closeMenus()
  handleDownload(ext)
}

function handleDownload(ext: 'txt' | 'json') {
  if (!report.value) return
  const useSingle = effectiveExportScope.value === 'single' && !!selectedDevice.value
  const filename = buildExportFilename(
    useSingle ? 'single' : 'all',
    selectedDevice.value?.displayName ?? 'gamepad',
    ext,
  )
  if (ext === 'txt') {
    downloadTextFile(filename, formattedTextDump.value, 'text/plain;charset=utf-8')
  } else {
    const payload = useSingle ? selectedDevice.value : report.value
    downloadTextFile(filename, JSON.stringify(payload, null, 2), 'application/json;charset=utf-8')
  }
}

function reconcileSelection(data: DeviceDumpReport) {
  if (selectedTarget.value === '__env__') return
  if (selectedTarget.value && data.devices.some((d) => d.key === selectedTarget.value)) {
    return
  }
  const activeId = props.context.selectedDeviceId?.toLowerCase()
  if (activeId) {
    const matched = data.devices.find(
      (d) =>
        d.controllerMetaDevices.some((cm) => cm.id.toLowerCase() === activeId) ||
        d.hidInterfaces.some((h) => h.path.toLowerCase() === activeId),
    )
    if (matched) {
      selectedTarget.value = matched.key
      return
    }
  }
  selectedTarget.value = data.devices[0]?.key ?? '__env__'
}

async function refreshDump() {
  const seq = ++scanSeq
  loading.value = true
  errorMsg.value = ''
  try {
    if (!getWebView2Bridge()) {
      const { createMockDumpReport } = await import('./mockData')
      if (seq !== scanSeq) return
      const mock = createMockDumpReport()
      mock.includePhantomNodes = includePhantomNodes.value
      report.value = mock
      reconcileSelection(mock)
      return
    }
    const data = await ipc.request<DeviceDumpReport>(
      'dump_devices',
      {
        includePhantomNodes: includePhantomNodes.value,
        includeAllHidSiblings: true,
      },
      15000,
    )
    if (seq !== scanSeq) return
    report.value = data
    reconcileSelection(data)
  } catch (err) {
    if (seq !== scanSeq) return
    const msg = err instanceof Error ? err.message : String(err)
    if (msg !== 'superseded') {
      errorMsg.value = msg
    }
  } finally {
    if (seq === scanSeq) {
      loading.value = false
    }
  }
}

watch(
  () => props.context.devices.map((d) => `${d.id}:${d.connected}`).join('|'),
  () => {
    if (!report.value) return
    if (debounceTimer) clearTimeout(debounceTimer)
    debounceTimer = setTimeout(() => {
      debounceTimer = null
      refreshDump()
    }, 250)
  },
)

onUnmounted(() => {
  document.removeEventListener('mousedown', handleDocumentMouseDown)
  document.removeEventListener('keydown', handleDocumentKeydown)
  if (debounceTimer) {
    clearTimeout(debounceTimer)
    debounceTimer = null
  }
})

onMounted(() => {
  document.addEventListener('mousedown', handleDocumentMouseDown)
  document.addEventListener('keydown', handleDocumentKeydown)
  void refreshDump()
})
</script>

<style scoped>
.ds-dropdown-enter-active,
.ds-dropdown-leave-active {
  transition: opacity 0.15s ease, transform 0.15s ease;
}

.ds-dropdown-enter-from,
.ds-dropdown-leave-to {
  opacity: 0;
  transform: translateY(-6px) scale(0.97);
}
</style>
