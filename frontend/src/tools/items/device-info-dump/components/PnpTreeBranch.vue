<template>
  <div class="select-text">
    <div
      class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/55 transition-colors"
      :class="{
        'border-(--cs-accent-red)/55 bg-(--cs-accent-red)/5': node.problemCode !== 0,
        'border-(--cs-accent-blue)/45': node.inContainer && node.problemCode === 0,
      }"
    >
      <div class="px-3 py-2 flex items-start gap-2">
        <button
          v-if="hasChildren"
          type="button"
          @click="childrenOpen = !childrenOpen"
          class="mt-0.5 p-0.5 rounded hover:bg-(--cs-bg-card-hover) text-(--cs-text-secondary) shrink-0"
        >
          <ChevronDown
            class="w-3.5 h-3.5 transition-transform"
            :class="{ '-rotate-90': !childrenOpen }"
          />
        </button>
        <span v-else class="w-4.5 shrink-0 inline-flex justify-center mt-1 text-(--cs-text-secondary)/40">
          •
        </span>

        <div class="flex-1 min-w-0">
          <div class="flex flex-wrap items-center gap-1.5">
            <button
              type="button"
              @click="detailsOpen = !detailsOpen"
              class="text-xs font-semibold text-(--cs-text-primary) hover:text-(--cs-accent-blue) transition-colors text-left truncate max-w-full"
            >
              {{ displayLabel }}
            </button>

            <span
              v-if="node.service"
              class="px-1.5 py-0.5 rounded text-[10px] font-bold cs-mono bg-(--cs-accent-blue)/15 text-(--cs-accent-blue) border border-(--cs-accent-blue)/30"
            >
              {{ node.service }}
            </span>

            <span
              v-for="uf in node.upperFilters"
              :key="`uf-${uf}`"
              class="px-1.5 py-0.5 rounded text-[10px] font-bold cs-mono bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) border border-(--cs-accent-orange)/30"
            >
              ↑ {{ uf }}
            </span>

            <span
              v-for="lf in node.lowerFilters"
              :key="`lf-${lf}`"
              class="px-1.5 py-0.5 rounded text-[10px] font-bold cs-mono bg-(--cs-accent-purple)/15 text-(--cs-accent-purple) border border-(--cs-accent-purple)/30"
            >
              ↓ {{ lf }}
            </span>

            <span
              v-if="node.className"
              class="px-1.5 py-0.5 rounded text-[10px] cs-mono bg-(--cs-bg-card) text-(--cs-text-secondary) border border-(--cs-border)"
            >
              {{ node.className }}
            </span>

            <span
              v-if="node.inContainer"
              class="px-1.5 py-0.5 rounded text-[10px] font-bold uppercase bg-(--cs-accent-green)/15 text-(--cs-accent-green) border border-(--cs-accent-green)/30"
            >
              {{ $t('tools.items.device_info_dump.tree_in_container') }}
            </span>

            <span
              v-if="!node.isPresent"
              class="px-1.5 py-0.5 rounded text-[10px] font-bold uppercase bg-(--cs-text-secondary)/15 text-(--cs-text-secondary) border border-(--cs-border)"
            >
              {{ $t('tools.items.device_info_dump.tree_phantom') }}
            </span>

            <span
              v-else-if="node.isStarted === false && node.problemCode === 0"
              class="px-1.5 py-0.5 rounded text-[10px] font-bold uppercase bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) border border-(--cs-accent-orange)/30"
            >
              {{ $t('tools.items.device_info_dump.tree_not_started') }}
            </span>

            <span
              v-if="node.problemCode !== 0"
              class="px-1.5 py-0.5 rounded text-[10px] font-bold cs-mono bg-(--cs-accent-red)/15 text-(--cs-accent-red) border border-(--cs-accent-red)/30"
            >
              ERR {{ node.problemCode }}: {{ node.problemName }}
            </span>
          </div>

          <div class="mt-0.5 flex flex-wrap items-center gap-x-3 gap-y-0.5 text-[11px] cs-mono text-(--cs-text-secondary)">
            <span class="break-all">{{ node.instanceId }}</span>
            <span v-if="node.driverVersion" class="text-(--cs-text-primary)/80">
              v{{ node.driverVersion }}
            </span>
            <span v-if="node.driverInfPath" class="text-(--cs-text-secondary)">
              {{ node.driverInfPath }}
            </span>
          </div>
        </div>

        <CsTooltip :text="$t('tools.items.device_info_dump.tree_toggle_details')" position="left">
          <button
            type="button"
            @click="detailsOpen = !detailsOpen"
            class="px-2 py-0.5 text-[10px] font-semibold rounded border border-(--cs-border) bg-(--cs-bg-card) hover:border-(--cs-accent-blue) text-(--cs-text-secondary) hover:text-(--cs-text-primary) shrink-0 transition-colors"
          >
            {{ detailsOpen ? $t('tools.items.device_info_dump.hide') : $t('tools.items.device_info_dump.inspect') }}
          </button>
        </CsTooltip>
      </div>

      <!-- 节点完整 PnP 属性展开区 -->
      <div
        v-if="detailsOpen"
        class="border-t border-(--cs-border)/70 px-3.5 py-2.5 bg-(--cs-bg-card)/60 grid grid-cols-1 md:grid-cols-2 gap-x-6 gap-y-1.5 text-[11px]"
      >
        <div v-if="node.busReportedDeviceDesc" class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_bus_desc') }}</span>
          <span class="cs-mono text-right break-all">{{ node.busReportedDeviceDesc }}</span>
        </div>
        <div v-if="node.manufacturer" class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_manufacturer') }}</span>
          <span class="cs-mono text-right break-all">{{ node.manufacturer }}</span>
        </div>
        <div class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_enumerator') }}</span>
          <span class="cs-mono text-right">{{ node.enumerator || '-' }}</span>
        </div>
        <div class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_class_guid') }}</span>
          <span class="cs-mono text-right break-all">{{ node.classGuid || '-' }}</span>
        </div>
        <div class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_driver_provider') }}</span>
          <span class="cs-mono text-right">{{ node.driverProvider || '-' }}</span>
        </div>
        <div class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_driver_date_ver') }}</span>
          <span class="cs-mono text-right">{{ [node.driverVersion, node.driverDate].filter(Boolean).join(' / ') || '-' }}</span>
        </div>
        <div class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_inf') }}</span>
          <span class="cs-mono text-right break-all">
            {{ node.driverInfPath || '-' }}{{ node.driverInfSection ? ` (${node.driverInfSection})` : '' }}
          </span>
        </div>
        <div v-if="node.locationInfo" class="flex justify-between gap-2">
          <span class="text-(--cs-text-secondary) shrink-0">{{ $t('tools.items.device_info_dump.node_location') }}</span>
          <span class="cs-mono text-right break-all">{{ node.locationInfo }}</span>
        </div>
        <div class="md:col-span-2 flex flex-col gap-0.5 pt-1 border-t border-(--cs-border)/40">
          <span class="text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.node_status_flags') }} ({{ node.statusHex }})</span>
          <span class="cs-mono text-[10px] text-(--cs-text-primary)/85 break-all">
            {{ node.statusFlags?.length ? node.statusFlags.join(' | ') : '-' }}
          </span>
        </div>
        <div v-if="node.hardwareIds?.length" class="md:col-span-2 flex flex-col gap-0.5">
          <span class="text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.node_hw_ids') }}</span>
          <div class="cs-mono text-[10px] text-(--cs-text-primary)/85 space-y-0.5 break-all">
            <div v-for="id in node.hardwareIds" :key="id">{{ id }}</div>
          </div>
        </div>
        <div v-if="node.compatibleIds?.length" class="md:col-span-2 flex flex-col gap-0.5">
          <span class="text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.node_compat_ids') }}</span>
          <div class="cs-mono text-[10px] text-(--cs-text-secondary) space-y-0.5 break-all">
            <div v-for="id in node.compatibleIds" :key="id">{{ id }}</div>
          </div>
        </div>
        <div v-if="node.locationPaths?.length" class="md:col-span-2 flex flex-col gap-0.5">
          <span class="text-(--cs-text-secondary)">{{ $t('tools.items.device_info_dump.node_location_paths') }}</span>
          <div class="cs-mono text-[10px] text-(--cs-text-secondary) space-y-0.5 break-all">
            <div v-for="lp in node.locationPaths" :key="lp">{{ lp }}</div>
          </div>
        </div>
      </div>
    </div>

    <div
      v-if="hasChildren && childrenOpen"
      class="mt-1.5 ml-3 pl-3 border-l border-(--cs-border) space-y-1.5"
    >
      <PnpTreeBranch
        v-for="child in node.children"
        :key="child.instanceId"
        :node="child"
        :expand-epoch="expandEpoch"
        :default-children-open="defaultChildrenOpen"
      />
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import { ChevronDown } from 'lucide-vue-next'
import CsTooltip from '../../../../components/CsTooltip.vue'
import type { PnpNodeDump } from '../types'

defineOptions({ name: 'PnpTreeBranch' })

const props = withDefaults(defineProps<{
  node: PnpNodeDump
  expandEpoch?: number
  defaultChildrenOpen?: boolean
}>(), {
  expandEpoch: 0,
  defaultChildrenOpen: true,
})

const childrenOpen = ref(props.defaultChildrenOpen)
const detailsOpen = ref(false)

const hasChildren = computed(() => (props.node.children?.length ?? 0) > 0)
const displayLabel = computed(() =>
  props.node.friendlyName ||
  props.node.busReportedDeviceDesc ||
  props.node.deviceDesc ||
  props.node.instanceId ||
  '(unnamed)',
)

watch(
  () => props.expandEpoch,
  () => {
    childrenOpen.value = props.defaultChildrenOpen
  },
)
</script>
