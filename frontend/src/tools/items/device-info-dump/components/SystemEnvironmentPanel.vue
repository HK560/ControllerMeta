<template>
  <div class="flex-1 overflow-y-auto p-4 space-y-4">
    <section class="cs-card space-y-3">
      <h2 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
        {{ $t('tools.items.device_info_dump.env_runtime_title') }}
      </h2>
      <div class="grid grid-cols-2 md:grid-cols-3 gap-3 text-xs select-text">
        <div>
          <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.env_os') }}</div>
          <div class="cs-mono font-semibold mt-0.5">
            {{ formatWindowsVersion(environment) }}
          </div>
        </div>
        <div>
          <div class="text-[10px] uppercase text-(--cs-text-secondary)">XInput DLL</div>
          <div class="cs-mono font-semibold mt-0.5">
            {{ environment.xinput?.available
              ? `${environment.xinput.loadedDll} (${environment.xinput.dllVersion || '-'})`
              : $t('tools.items.device_info_dump.status_unavailable') }}
          </div>
        </div>
        <div>
          <div class="text-[10px] uppercase text-(--cs-text-secondary)">DirectInput 8</div>
          <div class="cs-mono font-semibold mt-0.5">
            {{ environment.directInput?.available
              ? `${$t('tools.items.device_info_dump.status_available')} (${environment.directInput.attachedCount})`
              : $t('tools.items.device_info_dump.status_unavailable') }}
          </div>
        </div>
        <div>
          <div class="text-[10px] uppercase text-(--cs-text-secondary)">GameInput</div>
          <div class="cs-mono font-semibold mt-0.5">
            {{ environment.gameInput?.runtimeUnsupported
              ? $t('tools.items.device_info_dump.status_unsupported')
              : `${$t('tools.items.device_info_dump.status_ready')} (${environment.gameInput?.deviceCount ?? 0})` }}
          </div>
        </div>
        <div>
          <div class="text-[10px] uppercase text-(--cs-text-secondary)">Steam Input</div>
          <div class="cs-mono font-semibold mt-0.5">
            Build={{ environment.steam?.isSteamBuild ? $t('tools.items.device_info_dump.status_yes') : $t('tools.items.device_info_dump.status_no') }}
            ·
            {{ environment.steam?.isAvailable ? $t('tools.items.device_info_dump.status_available') : $t('tools.items.device_info_dump.status_unavailable') }}
            ({{ environment.steam?.controllerCount ?? 0 }})
          </div>
        </div>
        <div>
          <div class="text-[10px] uppercase text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.env_cm_mode') }}</div>
          <div class="cs-mono font-semibold mt-0.5">
            Unified={{ environment.controllerMeta?.unifiedRecognitionEnabled ? 'ON' : 'OFF' }}
            · DirectHID={{ environment.controllerMeta?.directHidMode ? 'ON' : 'OFF' }}
          </div>
        </div>
      </div>
    </section>

    <section v-if="environment.loadedModules?.entries.length" class="cs-card space-y-2.5">
      <h2 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
        {{ $t('tools.items.device_info_dump.env_loaded_dlls') }}
      </h2>
      <div class="overflow-x-auto rounded-lg border border-(--cs-border)">
        <table class="w-full text-left border-collapse text-[11px] cs-mono select-text">
          <thead class="bg-(--cs-bg-primary)/70 text-(--cs-text-secondary)">
            <tr>
              <th class="px-3 py-1.5">{{ $t('tools.items.device_info_dump.col_module') }}</th>
              <th class="px-3 py-1.5">{{ $t('tools.items.device_info_dump.col_version') }}</th>
              <th class="px-3 py-1.5">{{ $t('tools.items.device_info_dump.col_path') }}</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-(--cs-border)/50">
            <tr v-for="m in environment.loadedModules.entries" :key="m.path">
              <td class="px-3 py-1.5 font-semibold">{{ m.name }}</td>
              <td class="px-3 py-1.5">{{ m.version || '-' }}</td>
              <td class="px-3 py-1.5 break-all text-(--cs-text-secondary)">{{ m.path }}</td>
            </tr>
          </tbody>
        </table>
      </div>
    </section>

    <section v-if="environment.gameInputServices?.entries.length" class="cs-card space-y-2.5">
      <h2 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-blue)">
        {{ $t('tools.items.device_info_dump.env_gi_services') }}
      </h2>
      <div class="space-y-2 text-xs cs-mono select-text">
        <div
          v-for="svc in environment.gameInputServices.entries"
          :key="svc.name"
          class="p-2.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50 flex flex-wrap items-center justify-between gap-2"
        >
          <div>
            <span class="font-bold">{{ svc.name }}</span>
            <span class="text-(--cs-text-secondary) ml-2">{{ svc.displayName }}</span>
            <div v-if="svc.binaryPath" class="text-[10px] text-(--cs-text-secondary) mt-0.5 break-all">{{ svc.binaryPath }}</div>
          </div>
          <span
            class="px-2 py-0.5 rounded text-[10px] font-bold uppercase"
            :class="svc.stateName === 'running' ? 'bg-(--cs-accent-green)/15 text-(--cs-accent-green)' : 'bg-(--cs-accent-orange)/15 text-(--cs-accent-orange)'"
          >
            {{ svc.stateName }} (PID {{ svc.processId }})
          </span>
        </div>
      </div>
    </section>

    <section
      v-if="blockedDevices.length || unpairedApis.xinput.length || unpairedApis.steamInput.length"
      class="cs-card space-y-3"
    >
      <h2 class="text-xs font-bold uppercase tracking-wider text-(--cs-accent-orange)">
        {{ $t('tools.items.device_info_dump.env_blocked_unpaired') }}
      </h2>
      <div class="space-y-2 text-xs cs-mono select-text">
        <div
          v-for="(blk, idx) in blockedDevices"
          :key="`blk-${idx}`"
          class="p-2.5 rounded-lg border border-(--cs-accent-red)/40 bg-(--cs-accent-red)/5"
        >
          [BLOCKED {{ blk.protocol }}] {{ blk.displayName }} ({{ formatHex(blk.vendorId) }}:{{ formatHex(blk.productId) }}) · reason={{ blk.blockReason }} · rule={{ blk.matchedRuleId }}
        </div>
        <div
          v-for="xi in unpairedApis.xinput"
          :key="`uxi-${xi.userIndex}`"
          class="p-2.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50"
        >
          [UNPAIRED XInput #{{ xi.userIndex }}] {{ xi.subTypeName }} · Flags={{ xi.flagsHex }} [{{ xi.flagNames.join(', ') }}]
        </div>
        <div
          v-for="si in unpairedApis.steamInput"
          :key="si.handleStr || si.handleHex"
          class="p-2.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/50"
        >
          [UNPAIRED SteamInput] {{ si.typeName }} (typeId={{ si.typeId }}) · Handle={{ si.handleHex }} · {{ $t('tools.items.device_info_dump.api_slot') }}={{ si.gamepadIndex >= 0 ? si.gamepadIndex : $t('tools.items.device_info_dump.status_none') }}
        </div>
      </div>
    </section>
  </div>
</template>

<script setup lang="ts">
import { formatHex, formatWindowsVersion } from '../formatters'
import type { BlockedRecordDump, DumpEnvironment, SteamInputDeviceDump, XInputSlotDump } from '../types'

defineProps<{
  environment: DumpEnvironment
  blockedDevices: BlockedRecordDump[]
  unpairedApis: {
    xinput: XInputSlotDump[]
    steamInput: SteamInputDeviceDump[]
  }
}>()
</script>
