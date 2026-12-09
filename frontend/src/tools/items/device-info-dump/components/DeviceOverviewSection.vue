<template>
  <div class="space-y-4">
    <!-- 诊断提示列表 -->
    <section v-if="device.diagnostics.length > 0" class="space-y-2">
      <div
        v-for="(hint, idx) in device.diagnostics"
        :key="idx"
        class="rounded-xl border px-3.5 py-2.5 text-xs flex items-start gap-2.5 select-text"
        :class="hintCardClass(hint.severity)"
      >
        <AlertTriangle v-if="hint.severity !== 'info'" class="w-4 h-4 shrink-0 mt-0.5" />
        <Info v-else class="w-4 h-4 shrink-0 mt-0.5" />
        <div class="flex-1 min-w-0">
          <div class="font-semibold">{{ formatDiagnosticTitle(hint) }}</div>
          <div class="text-[11px] opacity-85 mt-0.5 cs-mono break-all">
            {{ formatDiagnosticDetail(hint) }}
          </div>
        </div>
      </div>
    </section>

    <!-- USB 总线与端点信息 -->
    <section class="cs-card space-y-3">
      <div class="flex items-center justify-between gap-2">
        <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
          {{ $t('tools.items.device_info_dump.section_usb') }}
        </h3>
        <span v-if="device.usbInfo?.available" class="text-[11px] cs-mono text-(--cs-text-secondary)">
          Port #{{ device.usbInfo.portNumber }} · Addr {{ device.usbInfo.deviceAddress }} · USB {{ device.usbInfo.bcdUsbStr }}
        </span>
      </div>

      <div v-if="!device.usbInfo?.available" class="text-xs text-(--cs-text-secondary) cs-mono">
        {{ $t('tools.items.device_info_dump.usb_unavailable') }} ({{ device.usbInfo?.reason || 'non_usb' }})
      </div>

      <template v-else>
        <div class="grid grid-cols-2 sm:grid-cols-4 gap-3 text-xs select-text">
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.usb_speed') }}</div>
            <div class="cs-mono font-semibold mt-0.5">{{ device.usbInfo.speedName }}</div>
          </div>
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.usb_class') }}</div>
            <div class="cs-mono font-semibold mt-0.5">
              {{ formatHex(device.usbInfo.deviceClass, 2) }} / {{ formatHex(device.usbInfo.deviceSubClass, 2) }} / {{ formatHex(device.usbInfo.deviceProtocol, 2) }}
            </div>
          </div>
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.usb_ep0') }}</div>
            <div class="cs-mono font-semibold mt-0.5">{{ device.usbInfo.maxPacketSize0 }} B</div>
          </div>
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.usb_config') }}</div>
            <div class="cs-mono font-semibold mt-0.5">
              {{ device.usbInfo.currentConfigurationValue }} / {{ device.usbInfo.numConfigurations }}
            </div>
          </div>
        </div>

        <div v-if="device.usbInfo.endpoints?.length" class="overflow-x-auto rounded-lg border border-(--cs-border)">
          <table class="w-full text-left border-collapse text-[11px] cs-mono select-text">
            <thead class="bg-(--cs-bg-primary)/70 text-(--cs-text-secondary)">
              <tr>
                <th class="px-3 py-1.5">EP</th>
                <th class="px-3 py-1.5">{{ $t('tools.items.device_info_dump.col_dir') }}</th>
                <th class="px-3 py-1.5">{{ $t('tools.items.device_info_dump.col_transfer') }}</th>
                <th class="px-3 py-1.5">{{ $t('tools.items.device_info_dump.col_max_packet') }}</th>
                <th class="px-3 py-1.5">bInterval</th>
                <th class="px-3 py-1.5">{{ $t('tools.items.device_info_dump.col_polling') }}</th>
              </tr>
            </thead>
            <tbody class="divide-y divide-(--cs-border)/50">
              <tr v-for="ep in device.usbInfo.endpoints" :key="ep.endpointAddress">
                <td class="px-3 py-1.5 font-semibold">{{ ep.endpointAddressHex }}</td>
                <td class="px-3 py-1.5">{{ ep.direction }}</td>
                <td class="px-3 py-1.5">{{ ep.transferType }}</td>
                <td class="px-3 py-1.5">{{ ep.maxPacketSize }} B</td>
                <td class="px-3 py-1.5">{{ ep.bInterval }}</td>
                <td class="px-3 py-1.5 text-(--cs-accent-green)">
                  {{ ep.nominalPollingRateHz > 0 ? `${ep.pollingIntervalMs}ms (~${Math.round(ep.nominalPollingRateHz)} Hz)` : '-' }}
                </td>
              </tr>
            </tbody>
          </table>
        </div>
      </template>
    </section>

    <!-- ControllerMeta 识别与运行时状态 -->
    <section class="cs-card space-y-3">
      <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
        {{ $t('tools.items.device_info_dump.section_cm_runtime') }}
      </h3>
      <div v-if="device.controllerMetaDevices.length === 0" class="text-xs text-(--cs-text-secondary)">
        {{ $t('tools.items.device_info_dump.cm_not_managed') }}
      </div>
      <div v-else class="space-y-2.5">
        <div
          v-for="cm in device.controllerMetaDevices"
          :key="cm.id"
          class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50 p-3 grid grid-cols-2 sm:grid-cols-4 gap-3 text-xs select-text"
        >
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.cm_protocol_source') }}</div>
            <div class="cs-mono font-semibold mt-0.5">{{ cm.protocol }} / {{ cm.dataSource }}</div>
          </div>
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.cm_profile_layout') }}</div>
            <div class="cs-mono font-semibold mt-0.5 truncate">{{ cm.matchedProfile || cm.layoutType }}</div>
          </div>
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.cm_rate_jitter') }}</div>
            <div class="cs-mono font-semibold mt-0.5">
              {{ cm.reportRateHz ? `${cm.reportRateHz.toFixed(1)} Hz` : 'N/A' }} · {{ cm.jitterMs ? `${cm.jitterMs.toFixed(3)} ms` : 'N/A' }}
            </div>
          </div>
          <div>
            <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.cm_features') }}</div>
            <div class="cs-mono text-[11px] mt-0.5">
              IMU={{ cm.hasIMU ? 'Y' : 'N' }} · Rumble={{ cm.hasNativeRumble ? 'Y' : 'N' }} · Trig={{ cm.hasAdaptiveTriggers ? 'Y' : 'N' }}
            </div>
          </div>
        </div>
      </div>
    </section>

    <!-- 高层输入协议明细：XInput / DirectInput / GameInput / SteamInput -->
    <div class="grid grid-cols-1 lg:grid-cols-2 gap-4">
      <section class="cs-card space-y-2.5">
        <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-green)">
          XInput ({{ device.xinputSlots.length }})
        </h3>
        <div v-if="device.xinputSlots.length === 0" class="text-xs text-(--cs-text-secondary)">
          {{ $t('tools.items.device_info_dump.api_none') }}
        </div>
        <div
          v-for="xi in device.xinputSlots"
          :key="xi.userIndex"
          class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50 p-3 space-y-1 text-[11px] cs-mono select-text"
        >
          <div class="font-bold text-(--cs-text-primary)">{{ $t('tools.items.device_info_dump.api_slot') }} #{{ xi.userIndex }} · {{ xi.subTypeName }}</div>
          <div>Flags: {{ xi.flagsHex }} [{{ xi.flagNames.join(', ') || '-' }}]</div>
          <div>
            ButtonsMask: {{ xi.supportedButtonsHex }}
            · {{ $t('tools.items.device_info_dump.api_vibration') }}: {{ xi.supportsVibration ? $t('tools.items.device_info_dump.status_yes') : $t('tools.items.device_info_dump.status_no') }}
          </div>
          <div v-if="xi.batteryQueryAvailable">{{ $t('tools.items.device_info_dump.api_battery') }}: {{ xi.batteryType }} / {{ xi.batteryLevel }}</div>
        </div>
      </section>

      <section class="cs-card space-y-2.5">
        <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-orange)">
          DirectInput 8 ({{ device.directInputDevices.length }})
        </h3>
        <div v-if="device.directInputDevices.length === 0" class="text-xs text-(--cs-text-secondary)">
          {{ $t('tools.items.device_info_dump.api_none') }}
        </div>
        <div
          v-for="di in device.directInputDevices"
          :key="di.instanceGuid"
          class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50 p-3 space-y-1 text-[11px] cs-mono select-text"
        >
          <div class="font-bold text-(--cs-text-primary)">{{ di.productName }} ({{ di.devTypeName }})</div>
          <div>
            Axes={{ di.axes }} · Buttons={{ di.buttons }} · POVs={{ di.povs }}
            · XInputIG={{ di.isXInputIG ? $t('tools.items.device_info_dump.status_yes') : $t('tools.items.device_info_dump.status_no') }}
          </div>
          <div>Flags: {{ di.capsFlagsHex }} [{{ di.capsFlagNames.join(', ') }}]</div>
          <div class="break-all text-(--cs-text-secondary)">InstGUID: {{ di.instanceGuid }}</div>
          <div class="break-all text-(--cs-text-secondary)">ProdGUID: {{ di.productGuid }}</div>
        </div>
      </section>

      <section class="cs-card space-y-2.5">
        <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
          GameInput ({{ device.gameInputDevices.length }})
        </h3>
        <div v-if="device.gameInputDevices.length === 0" class="text-xs text-(--cs-text-secondary)">
          {{ $t('tools.items.device_info_dump.api_none') }}
        </div>
        <div
          v-for="gi in device.gameInputDevices"
          :key="gi.id"
          class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50 p-3 space-y-1 text-[11px] cs-mono select-text"
        >
          <div class="font-bold text-(--cs-text-primary)">{{ gi.displayName }}</div>
          <div>Inputs ({{ gi.supportedInputHex }}): {{ gi.supportedInputNames.join(', ') || '-' }}</div>
          <div>
            {{ $t('tools.items.device_info_dump.api_rumble') }}: {{ gi.supportedRumbleNames.join(', ') || $t('tools.items.device_info_dump.status_none') }}
            · {{ $t('tools.items.device_info_dump.api_motion') }}: {{ gi.hasMotion ? $t('tools.items.device_info_dump.status_yes') : $t('tools.items.device_info_dump.status_no') }}
          </div>
          <div v-if="gi.pnpPath" class="break-all text-(--cs-text-secondary)">PnP: {{ gi.pnpPath }}</div>
        </div>
      </section>

      <section class="cs-card space-y-2.5">
        <h3 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-purple)">
          Steam Input ({{ device.steamInputDevices.length }})
        </h3>
        <div v-if="device.steamInputDevices.length === 0" class="text-xs text-(--cs-text-secondary)">
          {{ $t('tools.items.device_info_dump.api_none') }}
        </div>
        <div
          v-for="si in device.steamInputDevices"
          :key="si.handleStr || si.handleHex"
          class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50 p-3 space-y-1 text-[11px] cs-mono select-text"
        >
          <div class="font-bold text-(--cs-text-primary)">{{ si.typeName }} (typeId={{ si.typeId }})</div>
          <div>
            Handle: {{ si.handleHex }}
            · {{ $t('tools.items.device_info_dump.api_slot') }}: {{ si.gamepadIndex >= 0 ? si.gamepadIndex : $t('tools.items.device_info_dump.status_none') }}
            · {{ $t('tools.items.device_info_dump.api_motion') }}: {{ si.hasMotion ? $t('tools.items.device_info_dump.status_yes') : $t('tools.items.device_info_dump.status_no') }}
          </div>
        </div>
      </section>
    </div>
  </div>
</template>

<script setup lang="ts">
import { useI18n } from 'vue-i18n'
import { AlertTriangle, Info } from 'lucide-vue-next'
import { formatHex } from '../formatters'
import type { DiagnosticHintDump, PhysicalDeviceDump } from '../types'

defineProps<{
  device: PhysicalDeviceDump
}>()

const { t, te } = useI18n()

function hintCardClass(severity: DiagnosticHintDump['severity']): string {
  if (severity === 'error') {
    return 'border-(--cs-accent-red)/45 bg-(--cs-accent-red)/10 text-(--cs-accent-red)'
  }
  if (severity === 'warn') {
    return 'border-(--cs-accent-orange)/45 bg-(--cs-accent-orange)/10 text-(--cs-accent-orange)'
  }
  return 'border-(--cs-accent-blue)/40 bg-(--cs-accent-blue)/10 text-(--cs-accent-blue)'
}

function formatDiagnosticTitle(hint: DiagnosticHintDump): string {
  const key = `tools.items.device_info_dump.diag_${hint.code}`
  return te(key) ? t(key, hint.params) : hint.code
}

function formatDiagnosticDetail(hint: DiagnosticHintDump): string {
  return Object.entries(hint.params ?? {})
    .map(([k, v]) => `${k}: ${v}`)
    .join('  |  ')
}
</script>
