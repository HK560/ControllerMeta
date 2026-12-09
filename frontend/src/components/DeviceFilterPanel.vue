<template>
  <div
    id="device-filter-panel"
    ref="panelRef"
    class="cs-card flex flex-col gap-4 transition-all duration-300"
    :class="panelHighlighted ? 'ring-2 ring-(--cs-accent-blue)/60' : ''"
  >
    <!-- Header -->
    <div class="flex items-start justify-between gap-4">
      <div class="min-w-0">
        <div class="flex items-center gap-2 flex-wrap">
          <h3 class="text-base font-semibold text-(--cs-text-primary)">
            {{ $t('device_filter.title') }}
          </h3>
          <span
            v-if="blockedDevices.length > 0"
            class="inline-flex items-center gap-1 rounded-full border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/10 px-2 py-0.5 text-[10px] font-semibold text-(--cs-accent-red) cs-mono"
          >
            {{ $t('device_filter.blocked_count_pill', { count: blockedDevices.length }) }}
          </span>
        </div>
        <p class="text-xs text-(--cs-text-secondary) mt-0.5 leading-relaxed">
          {{ $t('device_filter.desc') }}
        </p>
      </div>
      <button
        type="button"
        data-gp-focusable
        :disabled="isRefreshing"
        class="inline-flex items-center gap-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 px-2.5 py-1.5 text-xs font-medium text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) hover:border-(--cs-accent-blue)/40 transition-colors shrink-0 disabled:opacity-60 cursor-pointer"
        @click="triggerRefresh"
      >
        <RefreshCw class="h-3.5 w-3.5" :class="{ 'animate-spin': isRefreshing }" />
        {{ $t('device_filter.refresh') }}
      </button>
    </div>

    <!-- Detected Active Devices -->
    <div class="flex flex-col gap-2">
      <div class="flex items-center justify-between gap-2">
        <span class="text-xs font-semibold text-(--cs-text-secondary) uppercase tracking-wider">
          {{ $t('device_filter.active_devices') }}
        </span>
        <span class="text-[11px] cs-mono text-(--cs-text-secondary)">
          {{ activeDevices.length }}
        </span>
      </div>

      <div v-if="activeDevices.length === 0" class="text-xs text-(--cs-text-secondary) py-1">
        {{ $t('device_filter.no_active_devices') }}
      </div>

      <div v-else class="flex flex-col gap-2">
        <div
          v-for="dev in activeDevices"
          :key="deviceKey(dev)"
          class="flex flex-col gap-2.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/55 px-3 py-2.5 transition-colors"
          :class="isPickerOpen(dev) ? 'border-(--cs-accent-blue)/45 bg-(--cs-bg-primary)/75' : ''"
        >
          <div class="flex items-center justify-between gap-3">
            <div class="min-w-0 flex-1">
              <div class="flex items-center gap-1.5 flex-wrap">
                <span class="text-sm font-medium text-(--cs-text-primary) truncate">{{ dev.name }}</span>
                <span
                  class="rounded border px-1.5 py-0.5 text-[10px] font-bold uppercase cs-mono"
                  :class="getProtocolBadgeClass(dev.protocol)"
                >
                  {{ dev.protocol }}
                </span>
                <span
                  v-if="isDeviceInUse(dev)"
                  class="rounded border border-(--cs-accent-blue)/35 bg-(--cs-accent-blue)/12 px-1.5 py-0.5 text-[10px] font-semibold text-(--cs-accent-blue)"
                >
                  {{ $t('device_filter.in_use_badge') }}
                </span>
                <span
                  v-if="dev.treeInfo?.vendorId"
                  class="rounded border border-(--cs-border) bg-(--cs-bg-card) px-1.5 py-0.5 text-[10px] cs-mono text-(--cs-text-secondary)"
                >
                  {{ formatVidPid(dev.treeInfo.vendorId, dev.treeInfo.productId) }}
                </span>
                <span
                  v-if="dev.treeInfo?.service"
                  class="rounded border px-1.5 py-0.5 text-[10px] cs-mono"
                  :class="isKnownVirtualDriverService(dev.treeInfo.service)
                    ? 'border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/12 text-(--cs-accent-orange)'
                    : 'border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary)'"
                >
                  {{ dev.treeInfo.service }}
                </span>
                <span
                  v-if="hasVirtualDriver(dev)"
                  class="rounded border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/12 px-1.5 py-0.5 text-[10px] font-medium text-(--cs-accent-orange)"
                >
                  {{ $t('device_filter.virtual_driver_badge') }}
                </span>
              </div>
              <div v-if="dev.treeInfo?.instanceId" class="mt-0.5 max-w-full">
                <CsTooltip :text="$t('device_filter.copy_id_tooltip', { value: dev.treeInfo.instanceId })" position="bottom">
                  <button
                    type="button"
                    data-gp-focusable
                    class="block max-w-full text-left text-[11px] cs-mono text-(--cs-text-secondary)/85 hover:text-(--cs-text-primary) truncate transition-colors cursor-pointer"
                    @click="copyIdentifier(dev.treeInfo.instanceId)"
                  >
                    {{ dev.treeInfo.instanceId }}
                  </button>
                </CsTooltip>
              </div>
            </div>

            <button
              type="button"
              data-gp-focusable
              class="rounded-lg border px-2.5 py-1 text-xs font-medium transition-colors shrink-0 cursor-pointer"
              :class="isPickerOpen(dev)
                ? 'border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary)'
                : 'border-(--cs-accent-orange)/30 bg-(--cs-accent-orange)/12 text-(--cs-accent-orange) hover:bg-(--cs-accent-orange)/20'"
              @click="togglePicker(dev)"
            >
              {{ isPickerOpen(dev) ? $t('device_filter.cancel') : $t('device_filter.block_btn') }}
            </button>
          </div>

          <!-- Inline Granularity Picker (Progressive Disclosure) -->
          <div v-if="isPickerOpen(dev)" class="flex flex-col gap-2 pt-2.5 border-t border-(--cs-border)">
            <div class="text-xs font-medium text-(--cs-text-primary)">
              {{ $t('device_filter.choose_granularity', { name: dev.name }) }}
            </div>

            <!-- Primary / Recommended Options -->
            <div class="flex flex-col gap-1.5">
              <!-- 1. VID:PID (HID / GameInput) -->
              <div
                v-if="dev.treeInfo?.vendorId"
                class="flex flex-col gap-2 rounded-lg border border-(--cs-accent-blue)/25 bg-(--cs-bg-card) px-2.5 py-2"
              >
                <div class="flex items-center justify-between gap-3">
                  <div class="min-w-0">
                    <div class="flex items-center gap-1.5 flex-wrap">
                      <span class="text-xs font-medium text-(--cs-text-primary)">
                        {{ $t('device_filter.mode_vid_pid') }} ·
                        <span class="cs-mono">{{ formatVidPid(dev.treeInfo.vendorId, dev.treeInfo.productId) }}</span>
                      </span>
                      <span class="rounded border border-(--cs-accent-blue)/30 bg-(--cs-accent-blue)/12 px-1.5 py-px text-[10px] font-semibold text-(--cs-accent-blue)">
                        {{ $t('device_filter.recommended_badge') }}
                      </span>
                    </div>
                    <div class="text-[11px] text-(--cs-text-secondary) mt-0.5">
                      {{ $t('device_filter.mode_vid_pid_desc') }}
                    </div>
                    <div v-if="dev.treeInfo.usagePage" class="mt-1.5">
                      <CsCheckbox
                        v-model="matchUsageOnly"
                        :box-size="15"
                        :font-size="11"
                        :label="$t('device_filter.match_usage_only', { page: formatHex4(dev.treeInfo.usagePage), usage: formatHex4(dev.treeInfo.usage) })"
                      />
                    </div>
                    <div
                      v-if="countImpactForDeviceRule(dev, 'vid_pid') > 1"
                      class="mt-1 inline-flex items-center gap-1 text-[11px] text-(--cs-accent-orange)"
                    >
                      <TriangleAlert class="h-3 w-3 shrink-0" />
                      {{ $t('device_filter.impact_warning', { count: countImpactForDeviceRule(dev, 'vid_pid') }) }}
                    </div>
                  </div>
                  <button
                    type="button"
                    data-gp-focusable
                    class="rounded-md border border-(--cs-accent-blue)/35 bg-(--cs-accent-blue)/15 px-2.5 py-1 text-xs font-medium text-(--cs-accent-blue) hover:bg-(--cs-accent-blue)/25 transition-colors shrink-0 cursor-pointer"
                    @click="requestBlockAction(buildDeviceRule(dev, 'vid_pid'), 'vid_pid', false, isDeviceInUse(dev))"
                  >
                    {{ $t('device_filter.block_btn') }}
                  </button>
                </div>
                <div
                  v-if="isConfirmingAction('vid_pid')"
                  class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-orange)"
                >
                  <span>{{ pendingConfirm?.message }}</span>
                  <div class="flex items-center gap-1.5 shrink-0">
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                      @click="cancelPendingConfirm"
                    >
                      {{ $t('device_filter.cancel') }}
                    </button>
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                      @click="executePendingConfirm"
                    >
                      {{ $t('device_filter.confirm_block') }}
                    </button>
                  </div>
                </div>
              </div>

              <!-- 2. Container ID (Physical device) -->
              <div
                v-if="dev.treeInfo?.containerId"
                class="flex flex-col gap-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) px-2.5 py-2"
              >
                <div class="flex items-center justify-between gap-3">
                  <div class="min-w-0">
                    <div class="text-xs font-medium text-(--cs-text-primary)">
                      {{ $t('device_filter.mode_container') }}
                    </div>
                    <div class="text-[11px] text-(--cs-text-secondary) mt-0.5">
                      {{ $t('device_filter.mode_container_desc') }}
                    </div>
                  </div>
                  <button
                    type="button"
                    data-gp-focusable
                    class="rounded-md border border-(--cs-border) bg-(--cs-bg-primary)/70 px-2.5 py-1 text-xs font-medium text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue)/40 transition-colors shrink-0 cursor-pointer"
                    @click="requestBlockAction(buildDeviceRule(dev, 'container'), 'container', false, isDeviceInUse(dev))"
                  >
                    {{ $t('device_filter.block_btn') }}
                  </button>
                </div>
                <div
                  v-if="isConfirmingAction('container')"
                  class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-orange)"
                >
                  <span>{{ pendingConfirm?.message }}</span>
                  <div class="flex items-center gap-1.5 shrink-0">
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                      @click="cancelPendingConfirm"
                    >
                      {{ $t('device_filter.cancel') }}
                    </button>
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                      @click="executePendingConfirm"
                    >
                      {{ $t('device_filter.confirm_block') }}
                    </button>
                  </div>
                </div>
              </div>

              <!-- 3. Known Virtual / Filter Driver Services (surfaced prominently when detected) -->
              <div
                v-for="svc in getClassifiedServices(dev).virtualServices"
                :key="'vsvc_' + svc"
                class="flex flex-col gap-2 rounded-lg border border-(--cs-accent-orange)/30 bg-(--cs-bg-card) px-2.5 py-2"
              >
                <div class="flex items-center justify-between gap-3">
                  <div class="min-w-0">
                    <div class="flex items-center gap-1.5 flex-wrap">
                      <span class="text-xs font-medium text-(--cs-text-primary)">
                        {{ $t('device_filter.mode_service', { service: svc }) }}
                      </span>
                      <span class="rounded border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/12 px-1.5 py-px text-[10px] font-medium text-(--cs-accent-orange)">
                        {{ $t('device_filter.virtual_driver_badge') }}
                      </span>
                    </div>
                    <div class="text-[11px] text-(--cs-text-secondary) mt-0.5">
                      {{ $t('device_filter.mode_service_desc') }}
                    </div>
                    <div
                      v-if="countImpactForService(svc) > 1"
                      class="mt-1 inline-flex items-center gap-1 text-[11px] text-(--cs-accent-orange)"
                    >
                      <TriangleAlert class="h-3 w-3 shrink-0" />
                      {{ $t('device_filter.impact_warning', { count: countImpactForService(svc) }) }}
                    </div>
                  </div>
                  <button
                    type="button"
                    data-gp-focusable
                    class="rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/15 px-2.5 py-1 text-xs font-medium text-(--cs-accent-orange) hover:bg-(--cs-accent-orange)/25 transition-colors shrink-0 cursor-pointer"
                    @click="requestBlockAction(buildServiceRule(dev, svc), 'svc_' + svc, false, isDeviceInUse(dev) || countImpactForService(svc) > 1)"
                  >
                    {{ $t('device_filter.block_btn') }}
                  </button>
                </div>
                <div
                  v-if="isConfirmingAction('svc_' + svc)"
                  class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-orange)"
                >
                  <span>{{ pendingConfirm?.message }}</span>
                  <div class="flex items-center gap-1.5 shrink-0">
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                      @click="cancelPendingConfirm"
                    >
                      {{ $t('device_filter.cancel') }}
                    </button>
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                      @click="executePendingConfirm"
                    >
                      {{ $t('device_filter.confirm_block') }}
                    </button>
                  </div>
                </div>
              </div>

              <!-- 4. Protocol-specific Primary Option for XInput / SteamInput (no VID/PID or ContainerId) -->
              <div
                v-if="isLogicalProtocolOnly(dev)"
                class="flex flex-col gap-2 rounded-lg border border-(--cs-accent-blue)/25 bg-(--cs-bg-card) px-2.5 py-2"
              >
                <div class="flex items-center justify-between gap-3">
                  <div class="min-w-0">
                    <div class="text-xs font-medium text-(--cs-text-primary)">
                      {{
                        dev.protocol === 'XInput'
                          ? $t('device_filter.mode_xinput_slot', { id: dev.treeInfo?.instanceId || dev.id })
                          : $t('device_filter.mode_steam_type', { id: dev.treeInfo?.instanceId || dev.id })
                      }}
                    </div>
                    <div class="text-[11px] text-(--cs-text-secondary) mt-0.5 leading-relaxed">
                      {{
                        dev.protocol === 'XInput'
                          ? $t('device_filter.mode_xinput_slot_desc')
                          : $t('device_filter.mode_steam_type_desc')
                      }}
                    </div>
                  </div>
                  <button
                    type="button"
                    data-gp-focusable
                    class="rounded-md border border-(--cs-accent-blue)/35 bg-(--cs-accent-blue)/15 px-2.5 py-1 text-xs font-medium text-(--cs-accent-blue) hover:bg-(--cs-accent-blue)/25 transition-colors shrink-0 cursor-pointer"
                    @click="requestBlockAction(buildDeviceRule(dev, 'instance'), 'instance', false, isDeviceInUse(dev))"
                  >
                    {{ $t('device_filter.block_btn') }}
                  </button>
                </div>
                <div
                  v-if="isConfirmingAction('instance')"
                  class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-orange)"
                >
                  <span>{{ pendingConfirm?.message }}</span>
                  <div class="flex items-center gap-1.5 shrink-0">
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                      @click="cancelPendingConfirm"
                    >
                      {{ $t('device_filter.cancel') }}
                    </button>
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                      @click="executePendingConfirm"
                    >
                      {{ $t('device_filter.confirm_block') }}
                    </button>
                  </div>
                </div>
              </div>
            </div>

            <!-- Collapsible Advanced / Driver-Level Options -->
            <div v-if="hasAdvancedOptions(dev)" class="flex flex-col gap-1.5">
              <button
                type="button"
                data-gp-focusable
                class="inline-flex items-center gap-1.5 self-start text-[11px] font-medium text-(--cs-text-secondary) hover:text-(--cs-text-primary) transition-colors py-0.5 cursor-pointer"
                @click="showAdvancedOptions = !showAdvancedOptions"
              >
                <ChevronRight
                  class="h-3.5 w-3.5 transition-transform"
                  :class="showAdvancedOptions ? 'rotate-90' : ''"
                />
                {{ showAdvancedOptions ? $t('device_filter.advanced_toggle_hide') : $t('device_filter.advanced_toggle_show') }}
              </button>

              <div v-if="showAdvancedOptions" class="flex flex-col gap-1.5 pl-1">
                <!-- Instance ID (for HID / GameInput) -->
                <div
                  v-if="!isLogicalProtocolOnly(dev) && dev.treeInfo?.instanceId"
                  class="flex flex-col gap-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) px-2.5 py-2"
                >
                  <div class="flex items-center justify-between gap-3">
                    <div class="min-w-0">
                      <div class="text-xs font-medium text-(--cs-text-primary)">
                        {{ $t('device_filter.mode_instance') }}
                      </div>
                      <div class="text-[11px] text-(--cs-text-secondary) mt-0.5">
                        {{ $t('device_filter.mode_instance_desc') }}
                      </div>
                    </div>
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded-md border border-(--cs-border) bg-(--cs-bg-primary)/70 px-2.5 py-1 text-xs font-medium text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors shrink-0 cursor-pointer"
                      @click="requestBlockAction(buildDeviceRule(dev, 'instance'), 'instance', false, isDeviceInUse(dev))"
                    >
                      {{ $t('device_filter.block_btn') }}
                    </button>
                  </div>
                  <div
                    v-if="isConfirmingAction('instance')"
                    class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-orange)"
                  >
                    <span>{{ pendingConfirm?.message }}</span>
                    <div class="flex items-center gap-1.5 shrink-0">
                      <button
                        type="button"
                        data-gp-focusable
                        class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                        @click="cancelPendingConfirm"
                      >
                        {{ $t('device_filter.cancel') }}
                      </button>
                      <button
                        type="button"
                        data-gp-focusable
                        class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                        @click="executePendingConfirm"
                      >
                        {{ $t('device_filter.confirm_block') }}
                      </button>
                    </div>
                  </div>
                </div>

                <!-- Non-system / Third-party Services -->
                <div
                  v-for="svc in getClassifiedServices(dev).otherServices"
                  :key="'osvc_' + svc"
                  class="flex flex-col gap-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) px-2.5 py-2"
                >
                  <div class="flex items-center justify-between gap-3">
                    <div class="min-w-0">
                      <div class="text-xs font-medium text-(--cs-text-primary)">
                        {{ $t('device_filter.mode_service', { service: svc }) }}
                      </div>
                      <div class="text-[11px] text-(--cs-text-secondary) mt-0.5">
                        {{ $t('device_filter.mode_service_desc') }}
                      </div>
                      <div
                        v-if="countImpactForService(svc) > 1"
                        class="mt-1 inline-flex items-center gap-1 text-[11px] text-(--cs-accent-orange)"
                      >
                        <TriangleAlert class="h-3 w-3 shrink-0" />
                        {{ $t('device_filter.impact_warning', { count: countImpactForService(svc) }) }}
                      </div>
                    </div>
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded-md border border-(--cs-border) bg-(--cs-bg-primary)/70 px-2.5 py-1 text-xs font-medium text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors shrink-0 cursor-pointer"
                      @click="requestBlockAction(buildServiceRule(dev, svc), 'osvc_' + svc, false, isDeviceInUse(dev) || countImpactForService(svc) > 1)"
                    >
                      {{ $t('device_filter.block_btn') }}
                    </button>
                  </div>
                  <div
                    v-if="isConfirmingAction('osvc_' + svc)"
                    class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-orange)"
                  >
                    <span>{{ pendingConfirm?.message }}</span>
                    <div class="flex items-center gap-1.5 shrink-0">
                      <button
                        type="button"
                        data-gp-focusable
                        class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                        @click="cancelPendingConfirm"
                      >
                        {{ $t('device_filter.cancel') }}
                      </button>
                      <button
                        type="button"
                        data-gp-focusable
                        class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                        @click="executePendingConfirm"
                      >
                        {{ $t('device_filter.confirm_block') }}
                      </button>
                    </div>
                  </div>
                </div>

                <!-- Non-high-risk Ancestors -->
                <div
                  v-for="anc in getClassifiedAncestors(dev).normalAncestors"
                  :key="'anc_' + anc.instanceId"
                  class="flex flex-col gap-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) px-2.5 py-2"
                >
                  <div class="flex items-center justify-between gap-3">
                    <div class="min-w-0 flex-1">
                      <div class="text-xs font-medium text-(--cs-text-primary) truncate">
                        {{ $t('device_filter.mode_ancestor') }} · {{ anc.description || anc.service || anc.instanceId }}
                      </div>
                      <CsTooltip :text="anc.instanceId" position="bottom">
                        <div class="text-[11px] cs-mono text-(--cs-text-secondary) truncate mt-0.5">
                          {{ $t('device_filter.mode_ancestor_desc', { id: anc.instanceId }) }}
                        </div>
                      </CsTooltip>
                      <div
                        v-if="countImpactForAncestor(anc.instanceId) > 1"
                        class="mt-1 inline-flex items-center gap-1 text-[11px] text-(--cs-accent-orange)"
                      >
                        <TriangleAlert class="h-3 w-3 shrink-0" />
                        {{ $t('device_filter.impact_warning', { count: countImpactForAncestor(anc.instanceId) }) }}
                      </div>
                    </div>
                    <button
                      type="button"
                      data-gp-focusable
                      class="rounded-md border border-(--cs-border) bg-(--cs-bg-primary)/70 px-2.5 py-1 text-xs font-medium text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors shrink-0 cursor-pointer"
                      @click="requestBlockAction(buildAncestorRule(dev, anc), 'anc_' + anc.instanceId, false, isDeviceInUse(dev) || countImpactForAncestor(anc.instanceId) > 1)"
                    >
                      {{ $t('device_filter.block_btn') }}
                    </button>
                  </div>
                  <div
                    v-if="isConfirmingAction('anc_' + anc.instanceId)"
                    class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-orange)/35 bg-(--cs-accent-orange)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-orange)"
                  >
                    <span>{{ pendingConfirm?.message }}</span>
                    <div class="flex items-center gap-1.5 shrink-0">
                      <button
                        type="button"
                        data-gp-focusable
                        class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                        @click="cancelPendingConfirm"
                      >
                        {{ $t('device_filter.cancel') }}
                      </button>
                      <button
                        type="button"
                        data-gp-focusable
                        class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                        @click="executePendingConfirm"
                      >
                        {{ $t('device_filter.confirm_block') }}
                      </button>
                    </div>
                  </div>
                </div>

                <!-- High-Risk System Generic Services & Bus Ancestors (hidden behind secondary warning toggle) -->
                <div v-if="hasSystemRiskOptions(dev)" class="flex flex-col gap-1.5 pt-1">
                  <button
                    type="button"
                    data-gp-focusable
                    class="inline-flex items-center gap-1.5 self-start text-[11px] font-medium text-(--cs-accent-red)/85 hover:text-(--cs-accent-red) transition-colors cursor-pointer"
                    @click="showSystemRiskOptions = !showSystemRiskOptions"
                  >
                    <TriangleAlert class="h-3 w-3 shrink-0" />
                    {{ showSystemRiskOptions ? $t('device_filter.hide_system_drivers') : $t('device_filter.show_system_drivers') }}
                  </button>

                  <template v-if="showSystemRiskOptions">
                    <div
                      v-for="svc in getClassifiedServices(dev).systemServices"
                      :key="'syssvc_' + svc"
                      class="flex flex-col gap-2 rounded-lg border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/5 px-2.5 py-2"
                    >
                      <div class="flex items-center justify-between gap-3">
                        <div class="min-w-0">
                          <div class="flex items-center gap-1.5 flex-wrap">
                            <span class="text-xs font-medium text-(--cs-text-primary)">
                              {{ $t('device_filter.mode_service', { service: svc }) }}
                            </span>
                            <span class="rounded border border-(--cs-accent-red)/35 bg-(--cs-accent-red)/12 px-1.5 py-px text-[10px] font-semibold text-(--cs-accent-red)">
                              {{ $t('device_filter.high_risk_badge') }}
                            </span>
                          </div>
                          <div class="text-[11px] text-(--cs-accent-red)/85 mt-0.5">
                            {{ $t('device_filter.system_driver_warning') }}
                          </div>
                          <div
                            v-if="countImpactForService(svc) > 0"
                            class="mt-0.5 text-[11px] font-medium text-(--cs-accent-orange)"
                          >
                            {{ $t('device_filter.impact_warning', { count: countImpactForService(svc) }) }}
                          </div>
                        </div>
                        <button
                          type="button"
                          data-gp-focusable
                          class="rounded-md border border-(--cs-accent-red)/35 bg-(--cs-accent-red)/12 px-2.5 py-1 text-xs font-medium text-(--cs-accent-red) hover:bg-(--cs-accent-red)/20 transition-colors shrink-0 cursor-pointer"
                          @click="requestBlockAction(buildServiceRule(dev, svc), 'syssvc_' + svc, true, true)"
                        >
                          {{ $t('device_filter.block_btn') }}
                        </button>
                      </div>
                      <div
                        v-if="isConfirmingAction('syssvc_' + svc)"
                        class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-red)/40 bg-(--cs-accent-red)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-red)"
                      >
                        <span>{{ pendingConfirm?.message }}</span>
                        <div class="flex items-center gap-1.5 shrink-0">
                          <button
                            type="button"
                            data-gp-focusable
                            class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                            @click="cancelPendingConfirm"
                          >
                            {{ $t('device_filter.cancel') }}
                          </button>
                          <button
                            type="button"
                            data-gp-focusable
                            class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                            @click="executePendingConfirm"
                          >
                            {{ $t('device_filter.confirm_block') }}
                          </button>
                        </div>
                      </div>
                    </div>

                    <div
                      v-for="anc in getClassifiedAncestors(dev).highRiskAncestors"
                      :key="'sysanc_' + anc.instanceId"
                      class="flex flex-col gap-2 rounded-lg border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/5 px-2.5 py-2"
                    >
                      <div class="flex items-center justify-between gap-3">
                        <div class="min-w-0 flex-1">
                          <div class="flex items-center gap-1.5 flex-wrap">
                            <span class="text-xs font-medium text-(--cs-text-primary) truncate">
                              {{ $t('device_filter.mode_ancestor') }} · {{ anc.description || anc.service || anc.instanceId }}
                            </span>
                            <span class="rounded border border-(--cs-accent-red)/35 bg-(--cs-accent-red)/12 px-1.5 py-px text-[10px] font-semibold text-(--cs-accent-red)">
                              {{ $t('device_filter.high_risk_badge') }}
                            </span>
                          </div>
                          <CsTooltip :text="anc.instanceId" position="bottom">
                            <div class="text-[11px] cs-mono text-(--cs-text-secondary) truncate mt-0.5">
                              {{ $t('device_filter.mode_ancestor_desc', { id: anc.instanceId }) }}
                            </div>
                          </CsTooltip>
                          <div class="text-[11px] text-(--cs-accent-red)/85 mt-0.5">
                            {{ $t('device_filter.system_driver_warning') }}
                          </div>
                        </div>
                        <button
                          type="button"
                          data-gp-focusable
                          class="rounded-md border border-(--cs-accent-red)/35 bg-(--cs-accent-red)/12 px-2.5 py-1 text-xs font-medium text-(--cs-accent-red) hover:bg-(--cs-accent-red)/20 transition-colors shrink-0 cursor-pointer"
                          @click="requestBlockAction(buildAncestorRule(dev, anc), 'sysanc_' + anc.instanceId, true, true)"
                        >
                          {{ $t('device_filter.block_btn') }}
                        </button>
                      </div>
                      <div
                        v-if="isConfirmingAction('sysanc_' + anc.instanceId)"
                        class="flex items-center justify-between gap-2 rounded-md border border-(--cs-accent-red)/40 bg-(--cs-accent-red)/10 px-2.5 py-1.5 text-[11px] text-(--cs-accent-red)"
                      >
                        <span>{{ pendingConfirm?.message }}</span>
                        <div class="flex items-center gap-1.5 shrink-0">
                          <button
                            type="button"
                            data-gp-focusable
                            class="rounded px-2 py-0.5 text-[11px] font-medium border border-(--cs-border) bg-(--cs-bg-card) text-(--cs-text-secondary) hover:text-(--cs-text-primary) cursor-pointer"
                            @click="cancelPendingConfirm"
                          >
                            {{ $t('device_filter.cancel') }}
                          </button>
                          <button
                            type="button"
                            data-gp-focusable
                            class="rounded px-2 py-0.5 text-[11px] font-semibold bg-(--cs-accent-red) text-white hover:opacity-90 cursor-pointer"
                            @click="executePendingConfirm"
                          >
                            {{ $t('device_filter.confirm_block') }}
                          </button>
                        </div>
                      </div>
                    </div>
                  </template>
                </div>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>

    <!-- Currently Blocked Devices -->
    <div v-if="blockedDevices.length > 0" class="flex flex-col gap-2 pt-3 border-t border-(--cs-border)">
      <div class="flex items-center justify-between gap-2">
        <span class="text-xs font-semibold text-(--cs-text-secondary) uppercase tracking-wider">
          {{ $t('device_filter.blocked_devices') }}
        </span>
        <span class="text-[11px] cs-mono text-(--cs-accent-red)">
          {{ blockedDevices.length }}
        </span>
      </div>
      <div class="flex flex-col gap-1.5">
        <div
          v-for="dev in blockedDevices"
          :key="blockedDeviceKey(dev)"
          class="flex items-center justify-between gap-3 rounded-lg border border-(--cs-accent-red)/25 bg-(--cs-accent-red)/8 px-3 py-2"
        >
          <div class="min-w-0 flex-1">
            <div class="flex items-center gap-1.5 flex-wrap">
              <span class="text-xs font-medium text-(--cs-text-primary) truncate">{{ dev.name }}</span>
              <span
                class="rounded border px-1.5 py-0.5 text-[10px] font-bold uppercase cs-mono"
                :class="getProtocolBadgeClass(dev.protocol)"
              >
                {{ dev.protocol }}
              </span>
              <span
                v-if="dev.treeInfo?.vendorId"
                class="rounded border border-(--cs-border) bg-(--cs-bg-card) px-1.5 py-0.5 text-[10px] cs-mono text-(--cs-text-secondary)"
              >
                {{ formatVidPid(dev.treeInfo.vendorId, dev.treeInfo.productId) }}
              </span>
              <span
                v-if="dev.blockReason === 'container_linked'"
                class="rounded border border-(--cs-accent-purple)/35 bg-(--cs-accent-purple)/12 px-1.5 py-0.5 text-[10px] font-medium text-(--cs-accent-purple)"
              >
                {{ $t('device_filter.linked_container_badge') }}
              </span>
              <span
                v-else-if="dev.blockReason === 'xinput_linked'"
                class="rounded border border-(--cs-accent-green)/35 bg-(--cs-accent-green)/12 px-1.5 py-0.5 text-[10px] font-medium text-(--cs-accent-green)"
              >
                {{ $t('device_filter.linked_xinput_badge') }}
              </span>
            </div>
            <div v-if="findRuleById(dev.matchedRuleId)" class="mt-0.5 flex items-center gap-1 text-[11px] text-(--cs-text-secondary)">
              <span>{{ $t('device_filter.matched_rule_prefix') }}</span>
              <button
                type="button"
                data-gp-focusable
                class="truncate font-medium text-(--cs-accent-blue) hover:underline cursor-pointer"
                @click="locateRule(dev.matchedRuleId)"
              >
                {{ findRuleById(dev.matchedRuleId)?.label }}
              </button>
            </div>
          </div>
          <div class="flex items-center gap-1.5 shrink-0">
            <CsTooltip v-if="findRuleById(dev.matchedRuleId)" :text="$t('device_filter.locate_rule_tooltip')" position="top">
              <button
                type="button"
                data-gp-focusable
                class="rounded-md border border-(--cs-border) bg-(--cs-bg-card) p-1.5 text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-accent-blue) transition-colors cursor-pointer"
                @click="locateRule(dev.matchedRuleId)"
              >
                <Crosshair class="h-3.5 w-3.5" />
              </button>
            </CsTooltip>
            <CsTooltip v-if="canUnblockRule(dev.matchedRuleId)" :text="$t('device_filter.unblock_tooltip')" position="top">
              <button
                type="button"
                data-gp-focusable
                class="inline-flex items-center gap-1 rounded-md border border-(--cs-accent-green)/35 bg-(--cs-bg-card) px-2 py-1 text-xs font-medium text-(--cs-text-primary) hover:bg-(--cs-accent-green)/15 hover:text-(--cs-accent-green) transition-colors cursor-pointer"
                @click="unblockByRuleId(dev.matchedRuleId)"
              >
                <ShieldCheck class="h-3.5 w-3.5 text-(--cs-accent-green)" />
                {{ $t('device_filter.unblock_btn') }}
              </button>
            </CsTooltip>
          </div>
        </div>
      </div>
    </div>

    <!-- Configured Rules -->
    <div class="flex flex-col gap-2 pt-3 border-t border-(--cs-border)">
      <div class="flex items-center justify-between gap-2">
        <span class="text-xs font-semibold text-(--cs-text-secondary) uppercase tracking-wider">
          {{ $t('device_filter.rules_title') }}
        </span>
        <span class="text-[11px] cs-mono text-(--cs-text-secondary)">
          {{ rules.length }}
        </span>
      </div>
      <div v-if="rules.length === 0" class="text-xs text-(--cs-text-secondary) py-1">
        {{ $t('device_filter.no_rules') }}
      </div>
      <div v-else class="flex flex-col gap-2">
        <div
          v-for="rule in rules"
          :key="rule.id"
          :ref="(el) => setRuleRowRef(rule.id, el)"
          class="flex items-center justify-between gap-3 rounded-lg border px-3 py-2 transition-all duration-200"
          :class="[
            highlightedRuleId === rule.id
              ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue)/10 ring-1 ring-(--cs-accent-blue)/40'
              : 'border-(--cs-border) bg-(--cs-bg-primary)/55',
            !rule.enabled ? 'opacity-60' : '',
          ]"
        >
          <div class="min-w-0 flex-1">
            <div class="flex items-center gap-1.5 flex-wrap">
              <span class="rounded border border-(--cs-accent-blue)/30 bg-(--cs-accent-blue)/12 px-1.5 py-0.5 text-[10px] font-medium text-(--cs-accent-blue)">
                {{ ruleBadge(rule.mode) }}
              </span>

              <!-- Inline Rename Input -->
              <template v-if="editingRuleId === rule.id">
                <input
                  ref="renameInputRef"
                  v-model="editingRuleLabel"
                  type="text"
                  maxlength="80"
                  class="min-w-[140px] max-w-[260px] rounded border border-(--cs-accent-blue) bg-(--cs-bg-card) px-2 py-0.5 text-xs text-(--cs-text-primary) outline-none"
                  @keydown.enter.prevent="commitRenameRule(rule)"
                  @keydown.escape.prevent="cancelRenameRule"
                />
                <button
                  type="button"
                  data-gp-focusable
                  class="rounded p-1 text-(--cs-accent-green) hover:bg-(--cs-accent-green)/15 transition-colors cursor-pointer"
                  @click="commitRenameRule(rule)"
                >
                  <Check class="h-3.5 w-3.5" />
                </button>
                <button
                  type="button"
                  data-gp-focusable
                  class="rounded p-1 text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer"
                  @click="cancelRenameRule"
                >
                  <X class="h-3.5 w-3.5" />
                </button>
              </template>
              <template v-else>
                <span class="text-xs font-medium text-(--cs-text-primary) truncate">{{ rule.label }}</span>
              </template>

              <span
                v-if="rule.enabled && countRuleMatches(rule.id) > 0"
                class="rounded border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/12 px-1.5 py-px text-[10px] font-semibold text-(--cs-accent-red) cs-mono"
              >
                {{ $t('device_filter.hitting_badge', { count: countRuleMatches(rule.id) }) }}
              </span>
              <span
                v-else-if="!rule.enabled"
                class="rounded border border-(--cs-border) bg-(--cs-bg-card) px-1.5 py-px text-[10px] font-medium text-(--cs-text-secondary)"
              >
                {{ $t('device_filter.disabled_badge') }}
              </span>
            </div>

            <div class="mt-0.5 max-w-full">
              <CsTooltip :text="$t('device_filter.copy_id_tooltip', { value: describeRuleTarget(rule) })" position="bottom">
                <button
                  type="button"
                  data-gp-focusable
                  class="block max-w-full text-left text-[11px] cs-mono text-(--cs-text-secondary) hover:text-(--cs-text-primary) truncate transition-colors cursor-pointer"
                  @click="copyIdentifier(describeRuleTarget(rule))"
                >
                  {{ describeRuleTarget(rule) }}
                </button>
              </CsTooltip>
            </div>
          </div>

          <div class="flex items-center gap-2 shrink-0">
            <CsTooltip :text="$t('device_filter.rename_rule_tooltip')" position="top">
              <button
                type="button"
                data-gp-focusable
                class="rounded-md p-1.5 text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors cursor-pointer"
                @click="startRenameRule(rule)"
              >
                <Pencil class="h-3.5 w-3.5" />
              </button>
            </CsTooltip>
            <SquishSwitch
              data-gp-focusable
              :model-value="rule.enabled"
              @update:model-value="(val: boolean) => toggleRule(rule.id, val)"
            />
            <CsTooltip :text="$t('device_filter.delete_rule_tooltip')" position="top">
              <button
                type="button"
                data-gp-focusable
                class="rounded-md p-1.5 text-(--cs-text-secondary) hover:bg-(--cs-accent-red)/15 hover:text-(--cs-accent-red) transition-colors cursor-pointer"
                @click="removeRule(rule.id)"
              >
                <Trash2 class="h-3.5 w-3.5" />
              </button>
            </CsTooltip>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, inject, watch, nextTick, onMounted, onBeforeUnmount } from 'vue'
import { useI18n } from 'vue-i18n'
import {
  ShieldCheck,
  RefreshCw,
  Trash2,
  ChevronRight,
  TriangleAlert,
  Pencil,
  Check,
  X,
  Crosshair,
} from 'lucide-vue-next'
import SquishSwitch from './SquishSwitch.vue'
import CsCheckbox from './CsCheckbox.vue'
import CsTooltip from './CsTooltip.vue'
import { state as globalState } from '../composables/useAppState'
import {
  formatHex4,
  formatVidPid,
  describeRuleTarget,
  getProtocolBadgeClass,
  isKnownVirtualDriverService,
  classifyDeviceServices,
  classifyDeviceAncestors,
  estimateAffectedActiveDevices,
  countRuleBlockedMatches,
  type ActiveFilterDevice,
  type BlockedFilterDevice,
  type DeviceFilterRule,
  type DeviceTreeNodeInfo,
} from '../utils/deviceFilter'

const { t } = useI18n()
const toast = inject<any>('toast', null)

const panelRef = ref<HTMLElement | null>(null)
const panelHighlighted = ref(false)
const rules = ref<DeviceFilterRule[]>([])
const activeDevices = ref<ActiveFilterDevice[]>([])
const blockedDevices = ref<BlockedFilterDevice[]>([])
const selectedDeviceId = ref('')

const openPickerKey = ref('')
const matchUsageOnly = ref(false)
const showAdvancedOptions = ref(false)
const showSystemRiskOptions = ref(false)
const isRefreshing = ref(false)

const pendingConfirm = ref<{
  actionKey: string
  message: string
  rule: DeviceFilterRule
} | null>(null)

const editingRuleId = ref('')
const editingRuleLabel = ref('')
const renameInputRef = ref<HTMLInputElement[] | HTMLInputElement | null>(null)
const highlightedRuleId = ref('')
const ruleRowRefs = new Map<string, HTMLElement>()

let refreshTimer: ReturnType<typeof setTimeout> | null = null
let highlightRuleTimer: ReturnType<typeof setTimeout> | null = null
let panelHighlightTimer: ReturnType<typeof setTimeout> | null = null
let lastStateReceiveAt = 0
let lastToggledEnabled = true

function setRuleRowRef(ruleId: string, el: any) {
  if (el && el instanceof HTMLElement) {
    ruleRowRefs.set(ruleId, el)
  } else {
    ruleRowRefs.delete(ruleId)
  }
}

function deviceKey(dev: ActiveFilterDevice): string {
  return `${dev.protocol}:${dev.id}`
}

function blockedDeviceKey(dev: BlockedFilterDevice): string {
  return `${dev.protocol}:${dev.treeInfo?.instanceId || dev.treeInfo?.containerId || dev.name}:${dev.matchedRuleId}`
}

function isDeviceInUse(dev: ActiveFilterDevice): boolean {
  const activeId = selectedDeviceId.value || globalState.selectedDeviceId
  return Boolean(activeId) && dev.id === activeId
}

function isPickerOpen(dev: ActiveFilterDevice): boolean {
  return openPickerKey.value === deviceKey(dev)
}

function togglePicker(dev: ActiveFilterDevice) {
  const key = deviceKey(dev)
  pendingConfirm.value = null
  if (openPickerKey.value === key) {
    openPickerKey.value = ''
  } else {
    openPickerKey.value = key
    matchUsageOnly.value = false
    showAdvancedOptions.value = false
    showSystemRiskOptions.value = false
  }
}

function isLogicalProtocolOnly(dev: ActiveFilterDevice): boolean {
  return (dev.protocol === 'XInput' || dev.protocol === 'SteamInput') && !dev.treeInfo?.vendorId && !dev.treeInfo?.containerId
}

function getClassifiedServices(dev: ActiveFilterDevice) {
  return classifyDeviceServices(dev.treeInfo)
}

function getClassifiedAncestors(dev: ActiveFilterDevice) {
  return classifyDeviceAncestors(dev.treeInfo)
}

function hasVirtualDriver(dev: ActiveFilterDevice): boolean {
  return getClassifiedServices(dev).virtualServices.length > 0
}

function hasSystemRiskOptions(dev: ActiveFilterDevice): boolean {
  const services = getClassifiedServices(dev)
  const ancestors = getClassifiedAncestors(dev)
  return services.systemServices.length > 0 || ancestors.highRiskAncestors.length > 0
}

function hasAdvancedOptions(dev: ActiveFilterDevice): boolean {
  if (isLogicalProtocolOnly(dev)) return false
  const services = getClassifiedServices(dev)
  const ancestors = getClassifiedAncestors(dev)
  return Boolean(dev.treeInfo?.instanceId) ||
    services.otherServices.length > 0 ||
    ancestors.normalAncestors.length > 0 ||
    hasSystemRiskOptions(dev)
}

function countImpactForDeviceRule(dev: ActiveFilterDevice, mode: 'vid_pid' | 'container' | 'instance'): number {
  const rule = buildDeviceRule(dev, mode)
  return estimateAffectedActiveDevices(rule, activeDevices.value).length
}

function countImpactForService(service: string): number {
  return estimateAffectedActiveDevices({ mode: 'service', service }, activeDevices.value).length
}

function countImpactForAncestor(ancestorInstanceId: string): number {
  return estimateAffectedActiveDevices({ mode: 'ancestor', ancestorInstanceId }, activeDevices.value).length
}

function countRuleMatches(ruleId: string): number {
  return countRuleBlockedMatches(ruleId, blockedDevices.value)
}

function findRuleById(ruleId: string | undefined): DeviceFilterRule | undefined {
  if (!ruleId) return undefined
  return rules.value.find((r) => r.id === ruleId)
}

function canUnblockRule(matchedRuleId: string | undefined): boolean {
  return Boolean(matchedRuleId) && !matchedRuleId!.startsWith('container_linked:')
}

function postIpc(payload: Record<string, unknown>) {
  if ((window as any).chrome?.webview) {
    ;(window as any).chrome.webview.postMessage(JSON.stringify(payload))
  }
}

function requestState() {
  postIpc({ type: 'get_device_filter_state' })
}

function triggerRefresh() {
  if (isRefreshing.value) return
  isRefreshing.value = true
  requestState()
  if (refreshTimer) clearTimeout(refreshTimer)
  refreshTimer = setTimeout(() => {
    isRefreshing.value = false
    refreshTimer = null
  }, 500)
}

function buildDeviceRule(dev: ActiveFilterDevice, mode: 'vid_pid' | 'container' | 'instance'): DeviceFilterRule {
  const tree = dev.treeInfo || {}
  const useUsage = mode === 'vid_pid' && Boolean(matchUsageOnly.value && tree.usagePage)
  let id = `${mode}_${Date.now()}`
  if (mode === 'vid_pid') {
    id = useUsage
      ? `vid_pid_${formatHex4(tree.vendorId)}_${formatHex4(tree.productId)}_${formatHex4(tree.usagePage)}_${formatHex4(tree.usage)}`
      : `vid_pid_${formatHex4(tree.vendorId)}_${formatHex4(tree.productId)}`
  } else if (mode === 'container' && tree.containerId) {
    id = `container_${tree.containerId.toLowerCase()}`
  } else if (mode === 'instance') {
    id = `instance_${(tree.instanceId || dev.id || '').toLowerCase()}`
  }

  return {
    id,
    mode,
    label: dev.name,
    vendorId: tree.vendorId || 0,
    productId: tree.productId || 0,
    matchUsage: useUsage,
    usagePage: tree.usagePage || 0,
    usage: tree.usage || 0,
    instanceId: mode === 'instance' ? (tree.instanceId || dev.id || '') : '',
    containerId: mode === 'container' ? (tree.containerId || '') : '',
    service: '',
    ancestorInstanceId: '',
    enabled: true,
  }
}

function buildServiceRule(dev: ActiveFilterDevice, service: string): DeviceFilterRule {
  return {
    id: `service_${service.toLowerCase()}`,
    mode: 'service',
    label: `${dev.name} (${service})`,
    vendorId: 0,
    productId: 0,
    matchUsage: false,
    usagePage: 0,
    usage: 0,
    instanceId: '',
    containerId: '',
    service,
    ancestorInstanceId: '',
    enabled: true,
  }
}

function buildAncestorRule(dev: ActiveFilterDevice, anc: DeviceTreeNodeInfo): DeviceFilterRule {
  return {
    id: `ancestor_${(anc.instanceId || '').toLowerCase()}`,
    mode: 'ancestor',
    label: anc.description || anc.service || dev.name,
    vendorId: 0,
    productId: 0,
    matchUsage: false,
    usagePage: 0,
    usage: 0,
    instanceId: '',
    containerId: '',
    service: '',
    ancestorInstanceId: anc.instanceId,
    enabled: true,
  }
}

function isConfirmingAction(actionKey: string): boolean {
  return pendingConfirm.value?.actionKey === actionKey
}

function requestBlockAction(
  rule: DeviceFilterRule,
  actionKey: string,
  isHighRisk: boolean,
  needsConfirm: boolean,
) {
  if (!needsConfirm && !isHighRisk) {
    submitAddRule(rule)
    return
  }
  const affectedCount = estimateAffectedActiveDevices(rule, activeDevices.value).length
  const message = isHighRisk
    ? t('device_filter.system_driver_warning')
    : affectedCount > 1
      ? t('device_filter.impact_warning', { count: affectedCount })
      : t('device_filter.in_use_confirm_warning')

  pendingConfirm.value = { actionKey, message, rule }
}

function cancelPendingConfirm() {
  pendingConfirm.value = null
}

function executePendingConfirm() {
  if (!pendingConfirm.value) return
  const rule = pendingConfirm.value.rule
  pendingConfirm.value = null
  submitAddRule(rule)
}

function submitAddRule(rule: DeviceFilterRule) {
  postIpc({ type: 'add_device_filter_rule', rule })
  openPickerKey.value = ''
  pendingConfirm.value = null
}

function removeRule(id: string) {
  postIpc({ type: 'remove_device_filter_rule', id })
}

function toggleRule(id: string, enabled: boolean) {
  lastToggledEnabled = enabled
  postIpc({ type: 'toggle_device_filter_rule', id, enabled })
}

function unblockByRuleId(matchedRuleId: string) {
  const existing = findRuleById(matchedRuleId)
  if (existing && existing.enabled) {
    toggleRule(existing.id, false)
  } else {
    removeRule(matchedRuleId)
  }
}

function locateRule(ruleId: string) {
  highlightedRuleId.value = ruleId
  const el = ruleRowRefs.get(ruleId)
  if (el) {
    el.scrollIntoView({ behavior: 'smooth', block: 'center' })
  }
  if (highlightRuleTimer) clearTimeout(highlightRuleTimer)
  highlightRuleTimer = setTimeout(() => {
    highlightedRuleId.value = ''
    highlightRuleTimer = null
  }, 2200)
}

function startRenameRule(rule: DeviceFilterRule) {
  editingRuleId.value = rule.id
  editingRuleLabel.value = rule.label
  nextTick(() => {
    const inputEl = Array.isArray(renameInputRef.value) ? renameInputRef.value[0] : renameInputRef.value
    inputEl?.focus()
    inputEl?.select()
  })
}

function cancelRenameRule() {
  editingRuleId.value = ''
  editingRuleLabel.value = ''
}

function commitRenameRule(rule: DeviceFilterRule) {
  const trimmed = editingRuleLabel.value.trim()
  cancelRenameRule()
  if (!trimmed || trimmed === rule.label) return
  postIpc({ type: 'update_device_filter_rule', id: rule.id, label: trimmed })
}

async function copyIdentifier(value: string) {
  if (!value) return
  try {
    await navigator.clipboard.writeText(value)
    toast?.show(t('device_filter.copied_toast'), 'info', 1800)
  } catch {
    // 剪贴板不可用时静默忽略
  }
}

function ruleBadge(mode: string): string {
  return t(`device_filter.rule_badge_${mode}`)
}

function applyDeepLinkFocus() {
  const targetId = globalState.deviceFilterFocusTarget
  if (!targetId && globalState.deviceFilterFocusNonce === 0) return

  nextTick(() => {
    panelRef.value?.scrollIntoView({ behavior: 'smooth', block: 'center' })
    panelHighlighted.value = true
    if (panelHighlightTimer) clearTimeout(panelHighlightTimer)
    panelHighlightTimer = setTimeout(() => {
      panelHighlighted.value = false
      panelHighlightTimer = null
    }, 1800)

    if (targetId) {
      const matched = activeDevices.value.find((dev) => dev.id === targetId)
      if (matched) {
        openPickerKey.value = deviceKey(matched)
        matchUsageOnly.value = false
        showAdvancedOptions.value = false
        showSystemRiskOptions.value = false
        globalState.deviceFilterFocusTarget = ''
      }
    }
  })
}

function handleMessage(event: any) {
  try {
    const data = typeof event.data === 'string' ? JSON.parse(event.data) : event.data
    if (data && data.type === 'device_filter_state') {
      lastStateReceiveAt = Date.now()
      rules.value = Array.isArray(data.rules) ? data.rules : []
      activeDevices.value = Array.isArray(data.activeDevices) ? data.activeDevices : []
      blockedDevices.value = Array.isArray(data.blockedDevices) ? data.blockedDevices : []
      if (typeof data.selectedDeviceId === 'string') {
        selectedDeviceId.value = data.selectedDeviceId
      }

      // 若之前带了跳转目标设备，数据就绪后自动展开对应设备的选择器
      if (globalState.deviceFilterFocusTarget) {
        applyDeepLinkFocus()
      }

      if (data.mutationResult === 'added') {
        toast?.show(t('device_filter.added_toast'), 'info', 2200)
      } else if (data.mutationResult === 'updated') {
        toast?.show(t('device_filter.updated_toast'), 'info', 2200)
      } else if (data.mutationResult === 'removed') {
        toast?.show(t('device_filter.removed_toast'), 'info', 2200)
      } else if (data.mutationResult === 'toggled') {
        toast?.show(
          lastToggledEnabled ? t('device_filter.enabled_toast') : t('device_filter.disabled_toast'),
          'info',
          2200,
        )
      } else if (data.mutationResult === 'renamed') {
        toast?.show(t('device_filter.renamed_toast'), 'info', 1800)
      }
    } else if (data && data.type === 'device_list') {
      // 刚收到 mutation 响应的 150ms 内不重复发起冗余查询
      if (Date.now() - lastStateReceiveAt > 150) {
        requestState()
      }
    }
  } catch {
    // 忽略非 JSON 消息
  }
}

watch(
  () => globalState.deviceFilterFocusNonce,
  (nonce) => {
    if (nonce > 0) {
      applyDeepLinkFocus()
    }
  },
)

onMounted(() => {
  if ((window as any).chrome?.webview) {
    ;(window as any).chrome.webview.addEventListener('message', handleMessage)
  }
  requestState()
  if (globalState.deviceFilterFocusNonce > 0) {
    applyDeepLinkFocus()
  }
})

onBeforeUnmount(() => {
  if ((window as any).chrome?.webview) {
    ;(window as any).chrome.webview.removeEventListener('message', handleMessage)
  }
  if (refreshTimer) clearTimeout(refreshTimer)
  if (highlightRuleTimer) clearTimeout(highlightRuleTimer)
  if (panelHighlightTimer) clearTimeout(panelHighlightTimer)
})
</script>
