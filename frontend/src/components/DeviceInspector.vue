<template>
    <div class="h-full flex flex-col text-xs overflow-hidden">
        <!-- Header -->
        <div class="flex items-center justify-between mb-2 shrink-0 relative">
            <h4 class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary) flex items-center gap-2">
                <!-- <div class="w-2 h-2 rounded-full transition-shadow duration-300"
                    :class="connected ? 'bg-(--cs-accent-green) shadow-[0_0_8px_rgba(34,197,94,0.6)]' : 'bg-(--cs-accent-red)'">
                </div> -->
                <span class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary)">{{
                    $t('device_inspector.title') }}</span>
                <!-- <span v-if="devices.length > 0" class="px-1.5 py-0.5 rounded-full bg-(--cs-bg-primary) border-(--cs-border) text-[10px] text-(--cs-text-secondary)">
            {{ devices.length }}
        </span> -->

            </h4>
            <div class="absolute right-0  flex items-center gap-1">
                <!-- Copy Debug Report button -->
                <button data-gp-focusable v-if="connected" @click="fetchAndCopyDebugReport"
                    class="p-1 hover:text-(--cs-accent-orange) transition-colors opacity-70 hover:opacity-100"
                    :disabled="isFetchingDebug"
                    :title="$t('device_inspector.copy_report')">
                    <Copy class="h-4 w-4" :class="{ 'animate-pulse': isFetchingDebug }" />
                </button>
                <!-- Block / Filter Device shortcut -->
                <CsTooltip v-if="connected && currentDevice" :text="$t('device_filter.quick_block_device')" position="bottom">
                    <button data-gp-focusable type="button" @click="openDeviceFilter"
                        class="p-1 hover:text-(--cs-accent-orange) transition-colors opacity-70 hover:opacity-100 cursor-pointer">
                        <ShieldBan class="h-4 w-4" />
                    </button>
                </CsTooltip>
                <!-- Customize Device Mapping button -->
                <button data-gp-focusable v-if="connected && currentDevice" @click="openCustomize"
                    class="p-1 hover:text-(--cs-accent-green) transition-colors opacity-70 hover:opacity-100"
                    :title="$t('device_custom.customize_btn')">
                    <Pencil class="h-4 w-4" />
                </button>
                <button data-gp-focusable @click="refreshInfo"
                    class="p-1 hover:text-(--cs-accent-blue) transition-colors opacity-70 hover:opacity-100"
                    :title="$t('common.reset')">
                    <RefreshCw class="h-4 w-4" />

                </button>
            </div>
        </div>

        <!-- Scrollable Content -->
        <div class="flex-1 overflow-hidden flex flex-col relative ">

            <div v-if="devices.length === 0"
                class="absolute inset-0 flex flex-col items-center justify-center opacity-50 z-10">
                <RefreshCw class="w-6 h-6 animate-spin mb-2" />
                <span>{{ $t('device_inspector.waiting') }}</span>
            </div>

            <div v-else class="flex flex-col h-full">

                <!-- Current Device Data -->
                <div class="flex-1 flex flex-col overflow-hidden">
                    <!-- Identity Section (Always Visible) -->
                    <div class="py-2 shrink-0">
                        <div class="flex items-start justify-between mb-2">
                            <div class="overflow-hidden mr-2">
                                <div class="font-bold truncate text-sm text-(--cs-text-primary)"
                                    :title="currentDevice.productName">{{ currentDevice.productName }}</div>
                            </div>
                            <!-- <div
                                class="shrink-0 px-2 py-0.5 rounded bg-(--cs-bg-card) border border-(--cs-border) text-(--cs-accent-blue) text-[10px]">
                                {{ currentDevice.protocol }}
                            </div> -->
                        </div>

                        <!-- IDs -->
                        <div class="grid grid-cols-2 gap-2 p-2 rounded bg-(--cs-bg-primary)/60 border border-(--cs-border)">
                            <div>
                                <div class="text-(--cs-text-secondary) text-[10px] uppercase">{{
                                    $t('device_inspector.vid') }}</div>
                                <div class="text-(--cs-accent-orange) font-bold font-mono">0x{{
                                    currentDevice.vid?.toString(16).toUpperCase().padStart(4, '0') }}</div>
                            </div>
                            <div>
                                <div class="text-(--cs-text-secondary) text-[10px] uppercase">{{
                                    $t('device_inspector.pid') }}</div>
                                <div class="text-(--cs-accent-orange) font-bold font-mono">0x{{
                                    currentDevice.pid?.toString(16).toUpperCase().padStart(4, '0') }}</div>
                            </div>
                        </div>

                        <!-- Data Source Selector -->
                        <div class="mt-1 p-2 rounded bg-(--cs-bg-primary)/60 border border-(--cs-border)">
                            <div class="text-(--cs-text-secondary) text-[10px] uppercase mb-1.5">{{
                                $t('device_inspector.data_source') }}</div>
                            <div class="flex gap-1">
                                <button v-for="opt in dataSourceOptions" :key="opt.value"
                                    @click="setDataSource(opt)"
                                    :disabled="opt.disabled || isDataSourceLocked"
                                    class="flex-1 px-2 py-1 rounded text-[10px] font-bold transition-all border"
                                    :class="currentDataSource === opt.value
                                        ? 'bg-(--cs-accent-blue)/15 border-(--cs-accent-blue)/50 text-(--cs-accent-blue)'
                                        : opt.unavailable
                                            ? 'bg-(--cs-accent-orange)/10 border-(--cs-accent-orange)/40 text-(--cs-accent-orange) hover:bg-(--cs-accent-orange)/15'
                                        : (opt.disabled || isDataSourceLocked)
                                            ? 'bg-(--cs-bg-primary)/50 border-(--cs-border)/40 text-(--cs-text-secondary)/40 cursor-not-allowed'
                                            : 'bg-(--cs-bg-primary)/60 border-(--cs-border) text-(--cs-text-secondary) hover:border-(--cs-accent-blue)/40 hover:text-(--cs-text-primary)'">
                                    {{ opt.label }}
                                </button>
                            </div>
                            <p v-if="isDataSourceLocked" class="mt-1.5 text-[10px] text-(--cs-text-secondary)">
                                {{ $t('device_inspector.data_source_locked') }}
                            </p>
                        </div>
                    </div>

                    <!-- Custom Tabs -->
                    <div
                        class="flex  gap-4 border-b border-(--cs-border) text-[11px] font-bold text-(--cs-text-secondary) shrink-0">
                        <button data-gp-focusable @click="activeTab = 'details'"
                            class="pb-2 border-b-2 transition-colors hover:text-(--cs-text-primary)"
                            :class="activeTab === 'details' ? 'border-(--cs-accent-blue) text-(--cs-text-primary)' : 'border-transparent'">
                            DETAILS
                        </button>
                        <button data-gp-focusable @click="setActiveTab('raw')"
                            class="pb-2 border-b-2 transition-colors hover:text-(--cs-text-primary)"
                            :class="activeTab === 'raw' ? 'border-(--cs-accent-blue) text-(--cs-text-primary)' : 'border-transparent'">
                            RAW
                        </button>
                    </div>

                    <!-- Tab Content -->
                    <div class="flex-1 flex flex-col overflow-hidden pt-2">

                        <!-- Tab: Details -->
                        <div v-if="activeTab === 'details'" class="space-y-4 overflow-y-auto flex-1 custom-scrollbar pr-1">
                            <!-- HID Specifics (Battery) -->
                            <div v-if="currentDevice.hidInfo && showBattery" class="space-y-2">
                                <div class="grid grid-cols-2 gap-x-4 gap-y-1 text-[11px]">
                                    <div class="flex justify-between items-center">
                                        <span class="text-(--cs-text-secondary)">{{ $t('battery.title') }}</span>
                                        <span class="text-(--cs-text-primary) cs-mono flex items-center gap-1 font-medium">
                                            <BatteryCharging v-if="globalState?.batteryCharging" class="h-3 w-3 text-(--cs-accent-green)" />
                                            <BatteryFull v-else-if="(globalState?.batteryPercent ?? 0) > 75" class="h-3 w-3 text-(--cs-accent-blue)" />
                                            <BatteryMedium v-else-if="(globalState?.batteryPercent ?? 0) > 20" class="h-3 w-3 text-(--cs-accent-blue)" />
                                            <BatteryLow v-else class="h-3 w-3 text-(--cs-accent-red)" />
                                            {{ globalState?.batteryPercent }}%
                                        </span>
                                    </div>
                                    <div class="flex justify-between items-center">
                                        <span class="text-(--cs-text-secondary)">{{ $t('battery.status') }}</span>
                                        <span class="cs-mono font-medium" :class="globalState?.batteryCharging ? 'text-(--cs-accent-green)' : 'text-(--cs-text-primary)'">
                                            {{ globalState?.batteryCharging ? ((globalState?.batteryPercent ?? 0) >= 100 ? $t('battery.full') : $t('battery.charging')) : $t('battery.discharging') }}
                                        </span>
                                    </div>
                                </div>
                            </div>

                            <!-- XInput Specifics -->
                            <div v-if="currentDevice.xinputInfo" class="space-y-2">
                                <div
                                    class="text-(--cs-text-secondary) text-[10px] uppercase border-b border-(--cs-border) pb-1">
                                    {{ $t('device_inspector.xinput_caps') }}</div>
                                <div class="grid grid-cols-2 gap-x-4 gap-y-1 text-[11px]">
                                    <div class="flex justify-between">
                                        <span class="text-(--cs-text-secondary)">{{
                                            $t('device_inspector.user_index') }}</span>
                                        <span class="text-(--cs-text-primary) cs-mono">{{
                                            currentDevice.xinputInfo.userIndex }}</span>
                                    </div>
                                    <div class="flex justify-between">
                                        <span class="text-(--cs-text-secondary)">{{ $t('device_inspector.subtype')
                                            }}</span>
                                        <span class="text-(--cs-text-primary)">{{ currentDevice.xinputInfo.subType
                                            }}</span>
                                    </div>
                                    <div class="flex justify-between">
                                        <span class="text-(--cs-text-secondary)">{{ $t('device_inspector.flags')
                                            }}</span>
                                        <span class="text-(--cs-text-primary) cs-mono">0x{{
                                            currentDevice.xinputInfo.flags?.toString(16).toUpperCase() }}</span>
                                    </div>
                                    <div class="flex justify-between">
                                        <span class="text-(--cs-text-secondary)">{{
                                            $t('device_inspector.vibration') }}</span>
                                        <span
                                            :class="currentDevice.xinputInfo.caps_vibration === 'true' ? 'text-(--cs-accent-green)' : 'text-(--cs-accent-red)'">
                                            {{ currentDevice.xinputInfo.caps_vibration === 'true' ?
                                                $t('device_inspector.supported') : $t('device_inspector.none') }}
                                        </span>
                                    </div>
                                </div>
                            </div>

                            <!-- DInput Specifics -->
                            <div v-if="currentDevice.dinputInfo" class="space-y-2">
                                <div
                                    class="text-(--cs-text-secondary) text-[10px] uppercase border-b border-(--cs-border) pb-1">
                                    {{ $t('device_inspector.dinput_guids') }}</div>
                                <div class="space-y-2 break-all text-[11px]">
                                    <div>
                                        <div class="text-(--cs-text-secondary) text-[10px]">{{
                                            $t('device_inspector.instance_guid') }}</div>
                                        <div class="text-(--cs-text-primary) opacity-80 select-all cs-mono">{{
                                            currentDevice.dinputInfo.instanceGuid }}</div>
                                    </div>
                                    <div>
                                        <div class="text-(--cs-text-secondary) text-[10px]">{{
                                            $t('device_inspector.product_guid') }}</div>
                                        <div class="text-(--cs-text-primary) opacity-80 select-all cs-mono">{{
                                            currentDevice.dinputInfo.productGuid }}</div>
                                    </div>
                                </div>
                            </div>

                            <!-- Steam Input（仅在 CM_STEAM_BUILD 构建且控制器被 Steam 识别时显示）-->
                            <div v-if="currentDevice.steamType" class="space-y-2">
                                <div
                                    class="text-(--cs-text-secondary) text-[10px] uppercase border-b border-(--cs-border) pb-1">
                                    {{ $t('device_inspector.steam_input') }}
                                </div>
                                <div class="flex items-center justify-between text-[11px]">
                                    <span class="text-(--cs-text-secondary)">
                                        {{ $t('device_inspector.steam_type') }}
                                    </span>
                                    <span class="text-(--cs-accent-purple) font-medium cs-mono">
                                        {{ currentDevice.steamType }}
                                    </span>
                                </div>
                            </div>

                            <!-- 底层协议能力（按 ContainerId 聚合驱动栈与 HID 私有协议） -->
                            <div v-if="currentDevice.protocolCapabilities" class="space-y-2">

                                <div class="space-y-1.5 text-[11px]">
                                    <div class="flex items-start justify-between gap-2">
                                        <span class="text-(--cs-text-secondary) shrink-0">
                                            {{ $t('device_inspector.driver_protocols') }}
                                        </span>
                                        <div class="flex flex-wrap justify-end gap-1">
                                            <span v-for="proto in currentDevice.protocolCapabilities.driverProtocols"
                                                :key="proto"
                                                class="px-1.5 py-0.5 rounded bg-(--cs-bg-primary)/70 border border-(--cs-border) text-(--cs-accent-blue) text-[10px] uppercase cs-mono">
                                                {{ proto }}
                                            </span>
                                            <span v-if="!currentDevice.protocolCapabilities.driverProtocols?.length"
                                                class="text-(--cs-text-secondary) cs-mono">
                                                {{ $t('device_inspector.none') }}
                                            </span>
                                        </div>
                                    </div>
                                    <div class="flex items-center justify-between gap-2">
                                        <span class="text-(--cs-text-secondary) shrink-0">
                                            {{ $t('device_inspector.hid_private_protocol') }}
                                        </span>
                                        <span class="text-(--cs-accent-orange) font-medium uppercase cs-mono">
                                            {{ currentDevice.protocolCapabilities.hidProtocol || 'none' }}
                                            <span v-if="currentDevice.protocolCapabilities.hidProtocolReason && currentDevice.protocolCapabilities.hidProtocolReason !== 'none'"
                                                class="text-(--cs-text-secondary) lowercase font-normal">
                                                ({{ currentDevice.protocolCapabilities.hidProtocolReason }})
                                            </span>
                                        </span>
                                    </div>
                                    <div class="flex items-start justify-between gap-2">
                                        <span class="text-(--cs-text-secondary) shrink-0">
                                            {{ $t('device_inspector.api_support') }}
                                        </span>
                                        <div class="flex flex-wrap justify-end gap-1">
                                            <span v-for="api in currentDevice.protocolCapabilities.apiSupport"
                                                :key="api"
                                                class="px-1.5 py-0.5 rounded bg-(--cs-bg-primary)/70 border border-(--cs-border) text-(--cs-text-primary) text-[10px] cs-mono">
                                                {{ api }}
                                            </span>
                                            <span v-if="!currentDevice.protocolCapabilities.apiSupport?.length"
                                                class="text-(--cs-text-secondary) cs-mono">
                                                {{ $t('device_inspector.none') }}
                                            </span>
                                        </div>
                                    </div>
                                </div>
                            </div>
                        </div>

                        <!-- Tab: Raw -->
                        <div v-if="activeTab === 'raw'" class="flex-1 flex flex-col overflow-hidden">
                            <div
                                class="bg-(--cs-bg-primary) rounded-lg border border-(--cs-border) flex-1 flex flex-col overflow-hidden relative">
                                <div v-if="isFetchingDebug"
                                    class="absolute inset-0 bg-(--cs-bg-primary)/30 flex items-center justify-center z-10 backdrop-blur-[1px]">
                                    <div class="flex flex-col items-center gap-2">
                                        <RefreshCw class="h-5 w-5 animate-spin text-(--cs-accent-blue)" />
                                        <span class="text-[9px] opacity-70 uppercase tracking-widest">Refreshing...</span>
                                    </div>
                                </div>
                                <div class="px-3 py-1 opacity-50 border-b border-(--cs-border) flex justify-between items-center shrink-0">
                                    <span class="text-[10px]"># {{ $t('device_inspector.raw_status') }}</span>
                                    <button data-gp-focusable @click="getDebugReport" class="hover:text-(--cs-accent-blue) transition-colors ">
                                        <RefreshCw class="h-3 w-3" :class="{ 'animate-spin': isFetchingDebug }" />
                                    </button>
                                </div>
                                <div class="flex-1 overflow-auto custom-scrollbar py-1 px-2 max-h-[150px]">
                                    <pre class="whitespace-pre font-mono text-[10px] leading-relaxed opacity-90 select-text">{{ rawDebugReport || 'No debug data available.' }}</pre>
                                </div>
                            </div>
                        </div>

                    </div>
                </div>
            </div>
        </div>
    </div>
</template>

<script setup>
import { ref, onMounted, onUnmounted, computed, inject, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { Copy, RefreshCw, Pencil, ShieldBan, BatteryCharging, BatteryFull, BatteryMedium, BatteryLow } from 'lucide-vue-next'
import CsTooltip from './CsTooltip.vue'
import { shouldShowBatteryIndicator } from '../utils/batteryPresentation'
import { APP_CONFIG } from '../config'

const { t } = useI18n()
const toast = inject('toast')
const confirm = inject('confirm', null)
const deviceCustom = inject('deviceCustom', null)

const activeTab = ref('details')
const devices = ref([])
const selectedDeviceIndex = ref(0)
const connected = ref(false)
const runningReportRate = ref(0)
const rawDebugReport = ref('')
const isFetchingDebug = ref(false)

// Pending debug report (populated on response, then immediately consumed)
let pendingDebugResolve = null
let detailRequestId = ''
let debugRequestId = ''
let debugTimeout = null

const currentDevice = computed(() => {
    return devices.value[selectedDeviceIndex.value] || null
})

const showBattery = computed(() => {
    return shouldShowBatteryIndicator({
        connected: !!globalState?.connected,
        batteryPercent: globalState?.batteryPercent,
        batteryCharging: globalState?.batteryCharging,
        layoutType: globalState?.layoutType,
        deviceName: currentDevice.value?.name || globalState?.deviceName,
        profileName: globalState?.profileName
    })
})

// ─── Data Source Selection ────────────────────────────
const globalState = inject('globalState', null)

const activeListDevice = computed(() => {
    return globalState?.devices?.find(d => d.id === globalState?.selectedDeviceId) || null
})

const isDataSourceLocked = computed(() => !!activeListDevice.value?.dataSourceLocked)

function openDeviceFilter() {
    if (!globalState) return
    globalState.deviceFilterFocusTarget = globalState.selectedDeviceId || activeListDevice.value?.id || ''
    globalState.deviceFilterFocusNonce = (globalState.deviceFilterFocusNonce || 0) + 1
    globalState.currentView = 'settings'
}

const currentDataSource = computed(() => {
    return activeListDevice.value?.dataSource || 'auto'
})

const steamInputUnavailable = computed(() => {
    const dev = activeListDevice.value
    const canRequestSteamInput = !!dev && (!!globalState?.isSteamBuild || !!globalState?.steamAvailable)
    return canRequestSteamInput && !dev?.steamInputSupported
})

const dataSourceOptions = computed(() => {
    const dev = activeListDevice.value
    const requestUnavailableSteamInput = steamInputUnavailable.value
    if (isDataSourceLocked.value) {
        return [{
            value: dev?.dataSource || 'auto',
            label: dev?.protocolLabel || dev?.protocol || 'HID',
            disabled: false,
        }]
    }

    return [
        { value: 'auto', label: t('device_inspector.data_source_auto'), disabled: false },
        ...(dev?.xinputSelectable ? [{
            value: 'xinput',
            label: "XINPUT",
            disabled: false,
        }] : []),
        { value: 'gameinput', label: "GINPUT", disabled: !(dev?.gameInputSupported) },
        {
            value: 'steaminput',
            label: "SINPUT",
            disabled: !(dev?.steamInputSupported || requestUnavailableSteamInput),
            unavailable: requestUnavailableSteamInput,
        },
    ]
})

async function showSteamInputEnableRequiredDialog() {
    if (confirm?.show) {
        await confirm.show({
            title: t('steam_input_warning.enable_required_title'),
            message: t('steam_input_warning.enable_required_message'),
            linkText: t('steam_input_warning.docs_link'),
            linkUrl: APP_CONFIG.official.steamInputDocsUrl,
            confirmText: t('dialog.confirm'),
            hideCancel: true,
            danger: true,
        })
        return
    }

    toast?.show(t('steam_input_warning.enable_required_message'), 'warning', 5000)
}

async function setDataSource(opt) {
    const source = typeof opt === 'string' ? opt : opt?.value
    if (isDataSourceLocked.value) {
        return
    }

    if (source === 'steaminput' && opt?.unavailable) {
        await showSteamInputEnableRequiredDialog()
        return
    }

    // 保存到 localStorage 供其他组件使用
    try {
        localStorage.setItem('data-source', source)
    } catch (e) {
        console.error('Failed to save data-source to localStorage:', e)
    }

    if (window.chrome?.webview) {
        window.chrome.webview.postMessage(JSON.stringify({
            type: 'set_device_data_source',
            source
        }))
    }
    if (source === 'gameinput') {
        toast?.show(t('mesage.gameinputisbeta'), 'warning', 2000)
    }
}

function formatDebugReport(r) {
    const lines = []
    const hex = (n, pad = 4) => '0x' + n.toString(16).toUpperCase().padStart(pad, '0')
    const bool = (v) => v ? 'YES' : 'NO'

    lines.push('=== ControllerMeta Debug Report ===')
    lines.push(`Generated: ${r.runtimeSnapshot?.reportTimestamp ?? new Date().toISOString()}`)
    lines.push('')

    if (r.protocolCapabilities) {
        const pc = r.protocolCapabilities
        lines.push('[Protocol Capabilities]')
        lines.push(`Active Protocol:    ${pc.activeProtocol || 'Unknown'}`)
        lines.push(`Driver / Bus:       ${pc.driverProtocols?.length ? pc.driverProtocols.join(', ') : '(none)'}`)
        lines.push(`HID Private Proto:  ${pc.hidProtocol || 'none'} (${pc.hidProtocolReason || 'none'})`)
        lines.push(`System APIs:        ${pc.apiSupport?.length ? pc.apiSupport.join(', ') : '(none)'}`)
        if (pc.containerId) {
            lines.push(`Container ID:       ${pc.containerId}`)
        }
        lines.push('')
    }

    if (r.rumbleDiagnostics) {
        lines.push('[Rumble Output Diagnostics]')
        lines.push(JSON.stringify(r.rumbleDiagnostics, null, 2))
        lines.push('')
    }
    // 非 HID 协议也可导出统一的输出诊断；不要求具有 HID 描述符。
    if (!r.hidCaps) return lines.join('\n')

    lines.push('[Device Identity]')
    lines.push(`VID: ${r.vid_hex}  PID: ${r.pid_hex}`)
    lines.push(`Matched Profile:    ${r.matchedProfile}`)
    lines.push(`Match Mode:         ${r.matchByAxisIndex ? 'Axis index-based' : 'Usage-based'}`)
    lines.push(`Hat Base:           ${r.hatBase}`)
    lines.push(`Device Path:        ${r.devicePath}`)
    lines.push('')

    lines.push('[Driver Identity]')
    lines.push(`Friendly Name:      ${r.driverFriendlyName || '(not available)'}`)
    lines.push(`Hardware ID:        ${r.driverHardwareId  || '(not available)'}`)
    lines.push(`Description:        ${r.driverDescription || '(not available)'}`)
    lines.push(`Container ID:       ${r.containerIdStr    || '(none)'}`)
    lines.push(`XInput IG Device:   ${bool(r.isXInputIG)}`)
    lines.push(`Switch Pro:         ${bool(r.isSwitchPro)}`)
    lines.push(`DS4:                ${bool(r.isDS4)}`)
    lines.push(`DS5:                ${bool(r.isDS5)}`)
    lines.push('')

    lines.push('[XInput Pairing Diagnostics]')
    const xi = r.xinputDiag || {}
    const slot = xi.pairedXInputSlot
    lines.push(`Paired Slot:        ${slot !== undefined && slot >= 0 ? slot : 'None (not paired)'}`)
    lines.push(`Trigger Source:     ${xi.triggerSource || 'unknown'}`)
    if (xi.triggerSource === 'hid_combined') {
        lines.push(`                    ⚠ Combined axis: simultaneous LT+RT cancel each other out.`)
        lines.push(`                      This is the Xbox 360 HID driver limitation.`)
    }
    lines.push(`Has XInput Triggers:${bool(xi.hasXInputTriggers)}`)
    lines.push(`XInput LT (raw):    ${xi.hasXInputTriggers ? xi.xinputTriggerLT : 'N/A'}`)
    lines.push(`XInput RT (raw):    ${xi.hasXInputTriggers ? xi.xinputTriggerRT : 'N/A'}`)
    lines.push(`Pairing Method:     ${xi.pairingMethod || 'None'}`)
    lines.push('')

    lines.push('[Runtime Snapshot]')
    const rt = r.runtimeSnapshot || {}
    lines.push(`Report Rate:        ${rt.reportRateHz ? rt.reportRateHz.toFixed(1) + ' Hz' : 'N/A'}`)
    lines.push(`Jitter:             ${rt.jitterMs     ? rt.jitterMs.toFixed(3)  + ' ms' : 'N/A'}`)
    lines.push(`Latency (est):      ${rt.latencyMs    ? rt.latencyMs.toFixed(3)  + ' ms' : 'N/A'}`)
    lines.push(`Timestamp Samples:  ${rt.timestampQueueSize ?? 'N/A'}`)
    lines.push(`Stick Buffer:       ${rt.stickBufferSize ?? 'N/A'} samples`)
    lines.push(`Trigger L / R:      ${rt.triggerL?.toFixed(3) ?? 'N/A'} / ${rt.triggerR?.toFixed(3) ?? 'N/A'}`)
    const btnStr = rt.buttonsHex ? rt.buttonsHex.padStart(8, '0') : 'N/A'
    lines.push(`Buttons:            ${btnStr}`)
    lines.push(`Direct Poll:        ${rt.directPollActive ? (rt.directPollHasRecentData ? 'Active (has data)' : 'Active (no recent data)') : 'Inactive'}`)
    lines.push(`HID Write Handle:   ${bool(rt.hidWriteHandleOpen)}`)
    lines.push(`SwitchPro Init:     ${bool(rt.switchProInitialized)}`)
    lines.push('')

    lines.push('[HID Capabilities]')
    const h = r.hidCaps
    lines.push(`Usage Page: ${hex(h.usagePage)}  Usage: ${hex(h.usage)}`)
    lines.push(`Input Report: ${h.inputReportByteLength}B  Output: ${h.outputReportByteLength}B  Feature: ${h.featureReportByteLength}B`)
    lines.push(`Button Groups: ${h.numberInputButtonCaps}  Value Groups: ${h.numberInputValueCaps}  Link Collections: ${h.numberLinkCollectionNodes}`)
    lines.push('')

    lines.push('[Value Caps (Axes/Values)]')
    for (let i = 0; i < r.valueCaps.length; i++) {
        const c = r.valueCaps[i]
        const usageStr = c.isRange ? `${hex(c.usageMin)}-${hex(c.usageMax)}` : hex(c.usageMin)
        const extra = c.reportId ? ` ReportID:${c.reportId}` : ''
        const lc = c.linkCollection != null ? ` LinkCol:${c.linkCollection}` : ''
        lines.push(`#${i}  Page:${hex(c.usagePage)} Usage:${usageStr}  LogMin:${c.logMin}  LogMax:${c.logMax}  Bits:${c.bitSize}  Count:${c.reportCount}${extra}${lc}`)
    }
    lines.push('')

    lines.push('[Button Caps]')
    for (let i = 0; i < r.buttonCaps.length; i++) {
        const c = r.buttonCaps[i]
        const extra = c.reportId ? ` ReportID:${c.reportId}` : ''
        const lc = c.linkCollection != null ? ` LinkCol:${c.linkCollection}` : ''
        lines.push(`#${i}  Page:${hex(c.usagePage)} Usage:${hex(c.usageMin)}-${hex(c.usageMax)}  Count:${c.count}${extra}${lc}`)
    }
    lines.push('')

    lines.push('[Profile Axis Mapping]')
    lines.push(`Mode: ${r.matchByAxisIndex ? 'Index' : 'Usage'}`)
    for (const am of r.profileAxes) {
        const src = r.matchByAxisIndex ? `Index:${am.usage}` : `Usage:${hex(am.usage)}`
        lines.push(`  ${src} → ${am.role}${am.inverted ? ' (inverted)' : ''}`)
    }
    lines.push('')

    lines.push('[Current Axis Snapshot]')
    for (let i = 0; i < r.currentAxes.length; i++) {
        const ax = r.currentAxes[i]
        lines.push(`#${i}  Page:${hex(ax.page)} Usage:${hex(ax.usage)}  Raw:${ax.raw}  Min:${ax.min}  Max:${ax.max}  Bits:${ax.bits}  Norm:${ax.norm.toFixed(4)}`)
    }
    lines.push('')

    lines.push('[Device Manager Nodes — Same Physical Device]')
    lines.push(`Container ID: ${r.containerIdStr || '(none)'}`)
    const dmNodes = r.relatedNodes || []
    if (dmNodes.length === 0) {
        lines.push('  (no nodes found — Container ID may be null or enumeration failed)')
    } else {
        lines.push(`  Total nodes: ${dmNodes.length}`)
        lines.push('')
        for (let i = 0; i < dmNodes.length; i++) {
            const n = dmNodes[i]
            const presenceTag = n.isPresent ? '' : ' [PHANTOM/OFFLINE]'
            lines.push(`  ── Node #${i + 1}${presenceTag} ──`)
            lines.push(`  Instance:    ${n.instanceId}`)
            lines.push(`  Name:        ${n.friendlyName || n.deviceDesc || '(none)'}`)
            if (n.friendlyName && n.deviceDesc && n.friendlyName !== n.deviceDesc)
                lines.push(`  Desc:        ${n.deviceDesc}`)
            lines.push(`  Class:       ${n.className || '?'}${n.classGuid ? '  ' + n.classGuid : ''}`)
            lines.push(`  Service:     ${n.service    || '(none)'}`)
            lines.push(`  Driver:      ${n.driver     || '(none)'}`)
            lines.push(`  Driver Ver:  ${n.driverVersion || '(not available)'}`)
            lines.push(`  Provider:    ${n.driverProvider || '(not available)'}`)
            lines.push(`  Driver INF:  ${n.driverInfPath || '(not available)'}`)
            if (n.locationInfo)
                lines.push(`  Location:    ${n.locationInfo}`)
            if (n.hardwareIds?.length)
                lines.push(`  HardwareIds: ${n.hardwareIds.join(' | ')}`)
            if (n.compatibleIds?.length)
                lines.push(`  Compatible:  ${n.compatibleIds.slice(0, 4).join(' | ')}`)
            lines.push(`  Status:      ${n.devNodeStatus}  Problem: ${n.problemCode} ${n.problemCode === 0 ? '(OK)' : '(ERROR)'}`)
            lines.push('')
        }
    }

    return lines.join('\n')
}

function handleMessage(event) {
    const data = typeof event.data === 'string' ? JSON.parse(event.data) : event.data

    if (data.type === 'device_detail') {
        if (data.deviceId !== globalState?.selectedDeviceId || data.requestId !== detailRequestId) return
        if (Array.isArray(data.data)) {
            devices.value = data.data
        } else {
            devices.value = [data.data]
        }
        selectedDeviceIndex.value = 0
        connected.value = devices.value.length > 0
    } else if (data.type === 'gamepad_data') {
        if (data.reportRate) runningReportRate.value = data.reportRate.toFixed(1)
    } else if (data.type === 'debug_report') {
        if (data.deviceId !== globalState?.selectedDeviceId || data.requestId !== debugRequestId) return
        if (pendingDebugResolve) {
            pendingDebugResolve(data.data)
            pendingDebugResolve = null
        }
    }
}

function refreshInfo() {
    const deviceId = globalState?.selectedDeviceId || ''
    if (window.chrome?.webview && !deviceId) return
    const requestId = crypto.randomUUID()
    detailRequestId = requestId
    if (window.chrome?.webview) {
        window.chrome.webview.postMessage(JSON.stringify({ type: 'get_device_detail', requestId }))
    } else {
        setTimeout(() => {
            if (detailRequestId !== requestId || (globalState?.selectedDeviceId || '') !== deviceId) return
            devices.value = [{
                productName: "Mock Controller (HID)",
                vid: 0x1234, pid: 0x5678,
                protocol: "HID",
                hidInfo: { usagePage: 1, usage: 5, inputReportByteLength: 64, outputReportByteLength: 32, featureReportByteLength: 0, numberInputButtonCaps: 12, numberInputValueCaps: 6 }
            }]
            connected.value = true
        }, 200)
    }
}

function openCustomize() {
    if (!currentDevice.value) return
    deviceCustom?.show({
        vid: currentDevice.value.vid,
        pid: currentDevice.value.pid,
        currentName: currentDevice.value.productName || '',
        currentLayout: '', // Will be loaded from user_devices.json in the dialog
    })
}

async function getDebugReport() {
    if (!window.chrome?.webview) {
        rawDebugReport.value = "Debug report only available in WebView2 environment."
        return rawDebugReport.value
    }

    if (isFetchingDebug.value) return null
    const requestId = crypto.randomUUID()
    debugRequestId = requestId
    isFetchingDebug.value = true
    try {
        const data = await new Promise((resolve, reject) => {
            pendingDebugResolve = resolve
            debugTimeout = setTimeout(() => reject(new Error('Timeout fetching debug report')), 5000)
            window.chrome.webview.postMessage(JSON.stringify({ type: 'get_debug_report', requestId }))
        })
        if (!data || debugRequestId !== requestId) return null
        const text = formatDebugReport(data)
        rawDebugReport.value = text
        return text
    } catch (e) {
        if (debugRequestId !== requestId) return null
        console.error(e)
        rawDebugReport.value = `Error fetching report: ${e.message}`
        return rawDebugReport.value
    } finally {
        if (debugRequestId === requestId) {
            clearTimeout(debugTimeout)
            debugTimeout = null
            pendingDebugResolve = null
            isFetchingDebug.value = false
        }
    }
}

async function fetchAndCopyDebugReport() {
    const text = await getDebugReport()
    if (!text) return
    try {
        await navigator.clipboard.writeText(text)
        toast?.show(t('device_inspector.copied'), 'success')
    } catch {
        toast?.show(t('device_inspector.copy_failed'), 'error')
    }
}

function setActiveTab(tab) {
    activeTab.value = tab
    if (tab === 'raw') {
        getDebugReport()
    }
}

function clearDeviceInfo() {
    detailRequestId = ''
    debugRequestId = ''
    clearTimeout(debugTimeout)
    debugTimeout = null
    pendingDebugResolve?.(null)
    pendingDebugResolve = null
    isFetchingDebug.value = false
    devices.value = []
    selectedDeviceIndex.value = 0
    rawDebugReport.value = ''
    runningReportRate.value = 0
}

// 原有两秒轮询仅作兜底；切换确认后立即请求，并清除旧设备详情和未完成的报告。
watch(() => `${globalState?.selectedDeviceId || ''}\0${activeListDevice.value?.dataSource || ''}\0${globalState?.rumbleSession || ''}`, () => {
    clearDeviceInfo()
    connected.value = globalState?.connected === true
    refreshInfo()
    if (activeTab.value === 'raw' && connected.value) getDebugReport()
}, { flush: 'post' })

onMounted(() => {
    if (window.chrome?.webview) {
        window.chrome.webview.addEventListener('message', handleMessage)
        refreshInfo()
        const interval = setInterval(refreshInfo, 2000)
        onUnmounted(() => clearInterval(interval))
    } else {
        refreshInfo()
    }
})

onUnmounted(() => {
    clearDeviceInfo()
    if (window.chrome?.webview) {
        window.chrome.webview.removeEventListener('message', handleMessage)
    }
})
</script>

<style scoped>
.custom-scrollbar::-webkit-scrollbar {
    width: 4px;
    height: 4px;
}

.custom-scrollbar::-webkit-scrollbar-track {
    background: transparent;
}

.custom-scrollbar::-webkit-scrollbar-thumb {
    background: var(--cs-border);
    border-radius: 4px;
}

.custom-scrollbar::-webkit-scrollbar-thumb:hover {
    background: var(--cs-text-secondary);
}

</style>
