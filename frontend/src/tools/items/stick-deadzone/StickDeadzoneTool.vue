<template>
  <div class="h-full w-full flex flex-col bg-(--cs-bg-primary) text-(--cs-text-primary) overflow-hidden">
    <!-- ─── 极简顶部栏 ─────────────────────────────────────────────── -->
    <header
      class="h-12 px-4 border-b border-(--cs-border) bg-(--cs-bg-card) flex items-center justify-between gap-3 shrink-0"
    >
      <div class="flex items-center gap-2 min-w-0">
        <span
          class="inline-block w-2 h-2 rounded-full shrink-0"
          :class="
            isHardwareConnected
              ? 'bg-(--cs-accent-green)'
              : isPreviewSimulation
                ? 'bg-(--cs-accent-orange)'
                : 'bg-(--cs-text-secondary)/40'
          "
        />
        <h1 class="text-sm font-bold tracking-wide truncate">
          {{ $t('tools.items.stick_deadzone.title') }}
        </h1>
        <span
          class="px-1.5 py-0.5 text-[10px] font-medium rounded border truncate max-w-[240px]"
          :class="
            isHardwareConnected
              ? 'bg-(--cs-bg-card-hover) text-(--cs-text-secondary) border-(--cs-border)'
              : isPreviewSimulation
                ? 'bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) border-(--cs-accent-orange)/30'
                : 'bg-(--cs-bg-primary) text-(--cs-text-secondary)/70 border-(--cs-border)/60'
          "
        >
          {{ activeDeviceLabel }}
        </span>
      </div>

      <div class="flex items-center gap-1.5 shrink-0">
        <!-- 左/右摇杆切换 -->
        <CsTooltip
          :text="
            isRunning
              ? $t('tools.items.stick_deadzone.stick_locked_tip')
              : $t('tools.items.stick_deadzone.stick_switch_tip')
          "
          position="bottom"
        >
          <div class="flex items-center p-0.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)">
            <button
              type="button"
              :disabled="isRunning"
              @click="setStick('left')"
              class="px-2 py-0.5 text-[11px] font-bold cs-mono rounded-md transition-colors cursor-pointer disabled:opacity-50 disabled:cursor-not-allowed"
              :class="
                settings.stick === 'left'
                  ? 'bg-(--cs-accent-blue) text-white'
                  : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
              "
            >
              LS
            </button>
            <button
              type="button"
              :disabled="isRunning"
              @click="setStick('right')"
              class="px-2 py-0.5 text-[11px] font-bold cs-mono rounded-md transition-colors cursor-pointer disabled:opacity-50 disabled:cursor-not-allowed"
              :class="
                settings.stick === 'right'
                  ? 'bg-(--cs-accent-blue) text-white'
                  : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
              "
            >
              RS
            </button>
          </div>
        </CsTooltip>

        <!-- 开始 / 继续 / 重新测试 -->
        <button
          v-if="snapshot.phase === 'idle' || snapshot.phase === 'completed'"
          type="button"
          :disabled="!canStartTest"
          @click="handleStart"
          class="px-3 py-1 text-xs font-semibold rounded-lg bg-(--cs-accent-blue) text-white hover:opacity-90 transition-opacity flex items-center gap-1.5 cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
        >
          <Play class="w-3.5 h-3.5" />
          <span>
            {{
              snapshot.phase === 'completed'
                ? $t('tools.items.stick_deadzone.retest')
                : $t('tools.items.stick_deadzone.start')
            }}
          </span>
        </button>

        <button
          v-else-if="snapshot.phase === 'paused_disconnected'"
          type="button"
          :disabled="!canStartTest"
          @click="handleResume"
          class="px-3 py-1 text-xs font-semibold rounded-lg bg-(--cs-accent-green) text-slate-950 hover:opacity-90 transition-opacity flex items-center gap-1.5 cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
        >
          <Play class="w-3.5 h-3.5" />
          <span>{{ $t('tools.items.stick_deadzone.resume') }}</span>
        </button>

        <!-- 撤销 -->
        <CsTooltip :text="$t('tools.items.stick_deadzone.undo_tip')" position="bottom">
          <button
            type="button"
            :disabled="snapshot.samples.length === 0"
            @click="handleUndo"
            class="p-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue) transition-colors cursor-pointer disabled:opacity-35 disabled:cursor-not-allowed"
            :aria-label="$t('tools.items.stick_deadzone.undo')"
          >
            <Undo2 class="w-3.5 h-3.5" />
          </button>
        </CsTooltip>

        <!-- 重置 -->
        <CsTooltip :text="$t('tools.items.stick_deadzone.reset_tip')" position="bottom">
          <button
            type="button"
            :disabled="snapshot.phase === 'idle' && snapshot.samples.length === 0"
            @click="handleReset"
            class="p-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-red) hover:text-(--cs-accent-red) transition-colors cursor-pointer disabled:opacity-35 disabled:cursor-not-allowed"
            :aria-label="$t('tools.items.stick_deadzone.reset')"
          >
            <RotateCcw class="w-3.5 h-3.5" />
          </button>
        </CsTooltip>

        <div class="h-4 w-px bg-(--cs-border) mx-0.5" />

        <!-- 复制 JSON -->
        <CsTooltip :text="$t('tools.items.stick_deadzone.copy_json_tip')" position="bottom">
          <button
            type="button"
            :disabled="snapshot.samples.length === 0"
            @click="handleCopyJson"
            class="p-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue) transition-colors cursor-pointer disabled:opacity-35 disabled:cursor-not-allowed"
            :aria-label="$t('tools.items.stick_deadzone.copy_json')"
          >
            <Check v-if="copiedJson" class="w-3.5 h-3.5 text-(--cs-accent-green)" />
            <Copy v-else class="w-3.5 h-3.5" />
          </button>
        </CsTooltip>

        <!-- 导出 PNG -->
        <CsTooltip :text="$t('tools.items.stick_deadzone.export_png_tip')" position="bottom">
          <button
            type="button"
            :disabled="snapshot.samples.length === 0 || exportingPng"
            @click="handleExportPng"
            class="p-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-card-hover) hover:border-(--cs-accent-blue) transition-colors cursor-pointer disabled:opacity-35 disabled:cursor-not-allowed"
            :aria-label="$t('tools.items.stick_deadzone.export_png')"
          >
            <Download class="w-3.5 h-3.5" />
          </button>
        </CsTooltip>
      </div>
    </header>

    <!-- ─── 主体：左单摇杆大视野画布 / 右极简指标与设置 ─────────────── -->
    <main class="flex-1 min-h-0 flex gap-4 p-4 overflow-hidden">
      <!-- 左侧：单行步骤条 + 单一摇杆画布 -->
      <section class="flex-1 min-w-0 flex flex-col gap-2.5 min-h-0">
        <!-- 极简单行步骤指示条（仅在回中长期卡滞时动态展开一行救援操作） -->
        <div class="relative rounded-lg border border-(--cs-border) bg-(--cs-bg-card) px-3 py-2 overflow-hidden shrink-0">
          <div class="flex items-center justify-between gap-3">
            <div class="flex items-center gap-2 min-w-0">
              <span class="w-2 h-2 rounded-full shrink-0" :class="stepDotClass" />
              <span class="text-xs font-medium truncate">{{ compactStepText }}</span>
            </div>
            <span class="text-[11px] cs-mono tabular-nums text-(--cs-text-secondary) shrink-0">
              {{ stepCounterText }}
            </span>
          </div>

          <!-- 回中卡滞即时干预条 -->
          <div
            v-if="isSettlingStalled"
            class="mt-1.5 pt-1.5 border-t border-(--cs-border)/60 flex items-center justify-between gap-2 text-[11px]"
          >
            <span class="text-(--cs-accent-orange) truncate">
              {{
                isLiveJitterOverTolerance
                  ? $t('tools.items.stick_deadzone.settling_stalled_hint', {
                      jitter: snapshot.liveJitterRadius.toFixed(3),
                      tol: settings.stabilityRadius.toFixed(3),
                    })
                  : $t('tools.items.stick_deadzone.settling_stalled_generic')
              }}
            </span>
            <div class="flex items-center gap-1.5 shrink-0">
              <CsTooltip
                v-if="recommendedStabilityRadius > settings.stabilityRadius"
                :text="
                  $t('tools.items.stick_deadzone.auto_fit_tolerance_tip', {
                    value: recommendedStabilityRadius.toFixed(3),
                  })
                "
                position="bottom"
              >
                <button
                  type="button"
                  @click="handleAutoFitStability"
                  class="px-2 py-0.5 text-[10px] font-semibold rounded border border-(--cs-accent-orange)/50 bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) hover:bg-(--cs-accent-orange)/25 transition-colors cursor-pointer cs-mono"
                >
                  {{ $t('tools.items.stick_deadzone.auto_fit_tolerance') }} → {{ recommendedStabilityRadius.toFixed(3) }}
                </button>
              </CsTooltip>
              <CsTooltip :text="$t('tools.items.stick_deadzone.force_record_tip')" position="bottom">
                <button
                  type="button"
                  @click="handleForceSettle"
                  class="px-2 py-0.5 text-[10px] font-semibold rounded border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:border-(--cs-accent-blue) transition-colors cursor-pointer"
                >
                  {{ $t('tools.items.stick_deadzone.force_record') }}
                </button>
              </CsTooltip>
            </div>
          </div>

          <!-- 底部 2px 细进度条 -->
          <div class="absolute left-0 right-0 bottom-0 h-[2px] bg-(--cs-border)/40">
            <div
              class="h-full transition-all duration-100"
              :class="progressBarColorClass"
              :style="{ width: `${Math.round(progressBarPercent)}%` }"
            />
          </div>
        </div>

        <!-- 居中大画布 -->
        <div class="flex-1 min-h-0 flex items-center justify-center">
          <StickDeadzoneCanvas
            ref="canvasCompRef"
            :directions="directions"
            :snapshot="snapshot"
            :samples="snapshot.samples"
            :summary="summary"
            :outer-threshold="settings.outerThreshold"
            :show-trail="settings.showTrail"
            :show-axial-box="settings.showAxialBox"
            :highlighted-direction-index="hoveredDirectionIndex"
            :preview-drag-enabled="isPreviewSimulation"
            @sim-point="handleSimPoint"
          />
        </div>
      </section>

      <!-- 右侧：精简结果、核心参数与方向小格 -->
      <aside class="w-[280px] shrink-0 flex flex-col gap-3 min-h-0 overflow-y-auto pr-0.5">
        <!-- 核心结果卡片（仅 2 个主值 + 3 个关键参考） -->
        <section class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card) p-3 space-y-2.5 shrink-0">
          <div class="grid grid-cols-2 gap-2">
            <CsTooltip :text="$t('tools.items.stick_deadzone.metric_rmax_tip')" position="left">
              <div class="w-full rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 px-2.5 py-2">
                <div class="text-[10px] font-semibold text-(--cs-text-secondary)">
                  {{ $t('tools.items.stick_deadzone.metric_rmax') }}
                </div>
                <div class="mt-0.5 text-lg font-black cs-mono tabular-nums text-(--cs-accent-blue)">
                  {{ formatDecimal(summary.rMax, 4) }}
                </div>
                <div class="text-[10px] cs-mono tabular-nums text-(--cs-text-secondary)">
                  {{ formatPercent(summary.rMax) }}
                </div>
              </div>
            </CsTooltip>

            <CsTooltip :text="$t('tools.items.stick_deadzone.metric_rrec_tip')" position="left">
              <div class="w-full rounded-lg border border-(--cs-accent-green)/30 bg-(--cs-accent-green)/8 px-2.5 py-2">
                <div class="text-[10px] font-semibold text-(--cs-text-secondary)">
                  {{ $t('tools.items.stick_deadzone.metric_rrec') }}
                </div>
                <div class="mt-0.5 text-lg font-black cs-mono tabular-nums text-(--cs-accent-green)">
                  {{ formatDecimal(summary.rRecommended, 4) }}
                </div>
                <div class="text-[10px] cs-mono tabular-nums text-(--cs-text-secondary)">
                  {{ formatPercent(summary.rRecommended) }}
                </div>
              </div>
            </CsTooltip>
          </div>

          <div class="space-y-1 pt-1.5 border-t border-(--cs-border)/60 text-[11px]">
            <div class="flex items-center justify-between">
              <span class="text-(--cs-text-secondary)">{{ $t('tools.items.stick_deadzone.metric_ravg') }}</span>
              <span class="cs-mono tabular-nums font-medium">{{ formatDecimal(summary.rAvg, 4) }}</span>
            </div>
            <div class="flex items-center justify-between">
              <CsTooltip :text="$t('tools.items.stick_deadzone.metric_centroid_tip')" position="left">
                <span class="text-(--cs-text-secondary) cursor-help">
                  {{ $t('tools.items.stick_deadzone.metric_centroid') }}
                </span>
              </CsTooltip>
              <span class="cs-mono tabular-nums font-medium">{{ formatDecimal(summary.centroid.offset, 4) }}</span>
            </div>
            <div class="flex items-center justify-between">
              <CsTooltip :text="$t('tools.items.stick_deadzone.metric_axial_tip')" position="left">
                <span class="text-(--cs-text-secondary) cursor-help">
                  {{ $t('tools.items.stick_deadzone.metric_axial') }}
                </span>
              </CsTooltip>
              <span class="cs-mono tabular-nums text-[10px]">
                ±{{ formatDecimal(summary.axialX, 3) }} / ±{{ formatDecimal(summary.axialY, 3) }}
              </span>
            </div>
          </div>
        </section>

        <!-- 常用设置（只露 3 项，高级参数默认折叠） -->
        <section class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card) p-3 space-y-2.5 text-xs shrink-0">
          <!-- 方向点数 -->
          <div class="flex items-center justify-between gap-2">
            <span class="text-(--cs-text-secondary)">
              {{ $t('tools.items.stick_deadzone.setting_directions') }}
            </span>
            <div class="flex items-center gap-1">
              <button
                v-for="cnt in DIRECTION_OPTIONS"
                :key="cnt"
                type="button"
                :disabled="isRunning"
                @click="patchSettings({ directionCount: cnt })"
                class="px-2 py-0.5 text-[11px] font-semibold cs-mono rounded-md border transition-colors cursor-pointer disabled:opacity-45 disabled:cursor-not-allowed"
                :class="
                  settings.directionCount === cnt
                    ? 'bg-(--cs-accent-blue) text-white border-(--cs-accent-blue)'
                    : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
                "
              >
                {{ cnt }}
              </button>
            </div>
          </div>

          <!-- 每方向次数 -->
          <div class="flex items-center justify-between gap-2">
            <span class="text-(--cs-text-secondary)">
              {{ $t('tools.items.stick_deadzone.setting_repeats') }}
            </span>
            <div class="flex items-center gap-1.5">
              <button
                type="button"
                :disabled="isRunning || settings.repeatsPerDirection <= 1"
                @click="patchSettings({ repeatsPerDirection: settings.repeatsPerDirection - 1 })"
                class="w-6 h-6 rounded-md border border-(--cs-border) bg-(--cs-bg-primary) flex items-center justify-center hover:border-(--cs-accent-blue) cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
                :aria-label="$t('tools.items.stick_deadzone.decrease_repeats')"
              >
                <Minus class="w-3 h-3" />
              </button>
              <span class="w-6 text-center cs-mono font-bold tabular-nums">
                {{ settings.repeatsPerDirection }}
              </span>
              <button
                type="button"
                :disabled="isRunning || settings.repeatsPerDirection >= 10"
                @click="patchSettings({ repeatsPerDirection: settings.repeatsPerDirection + 1 })"
                class="w-6 h-6 rounded-md border border-(--cs-border) bg-(--cs-bg-primary) flex items-center justify-center hover:border-(--cs-accent-blue) cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
                :aria-label="$t('tools.items.stick_deadzone.increase_repeats')"
              >
                <Plus class="w-3 h-3" />
              </button>
            </div>
          </div>

          <!-- 推荐安全余量 -->
          <div class="flex items-center justify-between gap-2">
            <CsTooltip :text="$t('tools.items.stick_deadzone.setting_margin_tip')" position="left">
              <span class="text-(--cs-text-secondary) cursor-help">
                {{ $t('tools.items.stick_deadzone.setting_margin') }}
              </span>
            </CsTooltip>
            <div class="flex items-center gap-1">
              <button
                v-for="m in MARGIN_OPTIONS"
                :key="m"
                type="button"
                @click="patchSettings({ safetyMargin: m })"
                class="px-1.5 py-0.5 text-[10px] font-semibold cs-mono rounded border transition-colors cursor-pointer"
                :class="
                  Math.abs(settings.safetyMargin - m) < 0.0005
                    ? 'bg-(--cs-accent-green) text-slate-950 border-(--cs-accent-green)'
                    : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
                "
              >
                +{{ Number((m * 100).toFixed(1)) }}%
              </button>
            </div>
          </div>

          <!-- 折叠高级设置（默认收起，减少主界面复杂度） -->
          <div class="pt-1.5 border-t border-(--cs-border)/60">
            <button
              type="button"
              @click="advancedExpanded = !advancedExpanded"
              class="w-full flex items-center justify-between text-[11px] text-(--cs-text-secondary) hover:text-(--cs-text-primary) transition-colors cursor-pointer"
            >
              <span class="inline-flex items-center gap-1.5 font-medium">
                <SlidersHorizontal class="w-3 h-3" />
                {{ $t('tools.items.stick_deadzone.advanced_settings') }}
              </span>
              <span class="inline-flex items-center gap-1.5">
                <span
                  class="px-1.5 py-0.2 text-[10px] cs-mono tabular-nums rounded border"
                  :class="
                    isLiveJitterOverTolerance
                      ? 'border-(--cs-accent-orange)/45 bg-(--cs-accent-orange)/15 text-(--cs-accent-orange)'
                      : 'border-(--cs-border)/70 bg-(--cs-bg-primary) text-(--cs-text-secondary)'
                  "
                >
                  ±{{ settings.stabilityRadius.toFixed(3) }}
                </span>
                <ChevronDown
                  class="w-3.5 h-3.5 transition-transform duration-150"
                  :class="advancedExpanded ? 'rotate-180' : ''"
                />
              </span>
            </button>

            <div v-if="advancedExpanded" class="mt-2.5 space-y-2.5 text-[11px]">
              <div class="flex items-center justify-between gap-2">
                <CsTooltip :text="$t('tools.items.stick_deadzone.setting_sequence_tip')" position="left">
                  <span class="text-(--cs-text-secondary) cursor-help">
                    {{ $t('tools.items.stick_deadzone.setting_sequence') }}
                  </span>
                </CsTooltip>
                <div class="w-32">
                  <CsSelect
                    :model-value="settings.sequenceMode"
                    :options="sequenceOptions"
                    :disabled="isRunning"
                    size="sm"
                    @update:model-value="patchSettings({ sequenceMode: $event as SequenceMode })"
                  />
                </div>
              </div>

              <div class="flex items-center justify-between gap-2">
                <CsTooltip :text="$t('tools.items.stick_deadzone.setting_outer_tip')" position="left">
                  <span class="text-(--cs-text-secondary) cursor-help">
                    {{ $t('tools.items.stick_deadzone.setting_outer') }}
                  </span>
                </CsTooltip>
                <div class="flex items-center gap-1">
                  <button
                    v-for="th in OUTER_OPTIONS"
                    :key="th"
                    type="button"
                    @click="patchSettings({ outerThreshold: th })"
                    class="px-1.5 py-0.5 text-[10px] font-semibold cs-mono rounded border transition-colors cursor-pointer"
                    :class="
                      Math.abs(settings.outerThreshold - th) < 0.001
                        ? 'bg-(--cs-accent-blue) text-white border-(--cs-accent-blue)'
                        : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary)'
                    "
                  >
                    {{ Math.round(th * 100) }}%
                  </button>
                </div>
              </div>

              <div class="flex items-center justify-between gap-2">
                <CsTooltip :text="$t('tools.items.stick_deadzone.setting_settle_tip')" position="left">
                  <span class="text-(--cs-text-secondary) cursor-help">
                    {{ $t('tools.items.stick_deadzone.setting_settle') }}
                  </span>
                </CsTooltip>
                <div class="flex items-center gap-1">
                  <button
                    v-for="ms in SETTLE_OPTIONS"
                    :key="ms"
                    type="button"
                    @click="patchSettings({ settleDurationMs: ms })"
                    class="px-1.5 py-0.5 text-[10px] font-semibold cs-mono rounded border transition-colors cursor-pointer"
                    :class="
                      settings.settleDurationMs === ms
                        ? 'bg-(--cs-accent-blue) text-white border-(--cs-accent-blue)'
                        : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary)'
                    "
                  >
                    {{ ms }}ms
                  </button>
                </div>
              </div>

              <!-- 静止抖动容差：预设 + 精细滑块 + 实时抖动一键适配 -->
              <div class="space-y-1.5 pt-0.5">
                <div class="flex items-center justify-between gap-2">
                  <CsTooltip :text="$t('tools.items.stick_deadzone.setting_stability_tip')" position="left">
                    <span class="text-(--cs-text-secondary) cursor-help">
                      {{ $t('tools.items.stick_deadzone.setting_stability') }}
                    </span>
                  </CsTooltip>
                  <span class="cs-mono tabular-nums font-semibold text-[10px] text-(--cs-text-primary)">
                    {{ settings.stabilityRadius.toFixed(3) }}
                  </span>
                </div>

                <div class="flex items-center gap-1">
                  <button
                    v-for="sr in STABILITY_OPTIONS"
                    :key="sr"
                    type="button"
                    @click="patchSettings({ stabilityRadius: sr })"
                    class="flex-1 py-0.5 text-[10px] font-semibold cs-mono rounded border transition-colors cursor-pointer"
                    :class="
                      Math.abs(settings.stabilityRadius - sr) < 0.0002
                        ? 'bg-(--cs-accent-blue) text-white border-(--cs-accent-blue)'
                        : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
                    "
                  >
                    {{ sr.toFixed(3) }}
                  </button>
                </div>

                <input
                  type="range"
                  min="0.002"
                  max="0.100"
                  step="0.001"
                  :value="settings.stabilityRadius"
                  @input="patchSettings({ stabilityRadius: Number(($event.target as HTMLInputElement).value) })"
                  class="w-full h-1.5 accent-(--cs-accent-blue) cursor-pointer"
                />

                <div
                  v-if="snapshot.liveJitterRadius > 0"
                  class="flex items-center justify-between gap-2 text-[10px]"
                >
                  <span
                    class="cs-mono tabular-nums"
                    :class="
                      isLiveJitterOverTolerance
                        ? 'text-(--cs-accent-orange) font-medium'
                        : 'text-(--cs-text-secondary)'
                    "
                  >
                    {{ $t('tools.items.stick_deadzone.live_jitter_label') }}: {{ snapshot.liveJitterRadius.toFixed(3) }}
                  </span>
                  <CsTooltip
                    :text="
                      $t('tools.items.stick_deadzone.auto_fit_tolerance_tip', {
                        value: recommendedStabilityRadius.toFixed(3),
                      })
                    "
                    position="left"
                  >
                    <button
                      type="button"
                      @click="handleAutoFitStability"
                      class="px-1.5 py-0.5 rounded border text-[10px] font-medium transition-colors cursor-pointer cs-mono"
                      :class="
                        isLiveJitterOverTolerance
                          ? 'border-(--cs-accent-orange)/50 bg-(--cs-accent-orange)/15 text-(--cs-accent-orange) hover:bg-(--cs-accent-orange)/25'
                          : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary) hover:text-(--cs-text-primary)'
                      "
                    >
                      {{ $t('tools.items.stick_deadzone.auto_fit_tolerance') }} ({{ recommendedStabilityRadius.toFixed(3) }})
                    </button>
                  </CsTooltip>
                </div>
              </div>

              <!-- 毛刺容忍 -->
              <div class="flex items-center justify-between gap-2">
                <CsTooltip :text="$t('tools.items.stick_deadzone.setting_spike_tolerance_tip')" position="left">
                  <span class="text-(--cs-text-secondary) cursor-help">
                    {{ $t('tools.items.stick_deadzone.setting_spike_tolerance') }}
                  </span>
                </CsTooltip>
                <div class="flex items-center gap-1">
                  <button
                    v-for="sp in SPIKE_TOLERANCE_OPTIONS"
                    :key="sp"
                    type="button"
                    @click="patchSettings({ settleSpikeTolerance: sp })"
                    class="px-1.5 py-0.5 text-[10px] font-semibold cs-mono rounded border transition-colors cursor-pointer"
                    :class="
                      Math.abs(settings.settleSpikeTolerance - sp) < 0.001
                        ? 'bg-(--cs-accent-blue) text-white border-(--cs-accent-blue)'
                        : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary)'
                    "
                  >
                    {{ Math.round(sp * 100) }}%
                  </button>
                </div>
              </div>

              <!-- 超时自动过检 -->
              <div class="flex items-center justify-between gap-2">
                <CsTooltip :text="$t('tools.items.stick_deadzone.setting_settle_timeout_tip')" position="left">
                  <span class="text-(--cs-text-secondary) cursor-help">
                    {{ $t('tools.items.stick_deadzone.setting_settle_timeout') }}
                  </span>
                </CsTooltip>
                <div class="flex items-center gap-1">
                  <button
                    v-for="to in SETTLE_TIMEOUT_OPTIONS"
                    :key="to"
                    type="button"
                    @click="patchSettings({ settleTimeoutMs: to })"
                    class="px-1.5 py-0.5 text-[10px] font-semibold cs-mono rounded border transition-colors cursor-pointer"
                    :class="
                      settings.settleTimeoutMs === to
                        ? 'bg-(--cs-accent-blue) text-white border-(--cs-accent-blue)'
                        : 'border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-secondary)'
                    "
                  >
                    {{ to === 0 ? $t('tools.items.stick_deadzone.settle_timeout_off') : `${Number((to / 1000).toFixed(1))}s` }}
                  </button>
                </div>
              </div>

              <div class="flex items-center justify-between pt-1">
                <span class="text-(--cs-text-secondary)">
                  {{ $t('tools.items.stick_deadzone.setting_show_axial') }}
                </span>
                <SquishSwitch
                  :model-value="settings.showAxialBox"
                  size="sm"
                  @update:model-value="patchSettings({ showAxialBox: Boolean($event) })"
                />
              </div>

              <div class="flex items-center justify-between">
                <span class="text-(--cs-text-secondary)">
                  {{ $t('tools.items.stick_deadzone.setting_show_trail') }}
                </span>
                <SquishSwitch
                  :model-value="settings.showTrail"
                  size="sm"
                  @update:model-value="patchSettings({ showTrail: Boolean($event) })"
                />
              </div>
            </div>
          </div>
        </section>

        <!-- 紧凑分方向进度网格（悬停高亮对应落点） -->
        <section class="rounded-xl border border-(--cs-border) bg-(--cs-bg-card) p-2.5 flex-1 min-h-0 flex flex-col">
          <div class="flex items-center justify-between text-[10px] font-semibold text-(--cs-text-secondary) mb-2 px-0.5 shrink-0">
            <span>{{ $t('tools.items.stick_deadzone.direction_table_title') }}</span>
            <span class="cs-mono">{{ snapshot.samples.length }}/{{ snapshot.totalSteps }}</span>
          </div>

          <div class="grid grid-cols-2 gap-1.5 overflow-y-auto pr-0.5">
            <div
              v-for="row in summary.directions"
              :key="row.directionIndex"
              class="px-2 py-1.5 rounded-lg border text-[11px] flex items-center justify-between gap-1 transition-colors"
              :class="
                snapshot.currentStep?.directionIndex === row.directionIndex
                  ? 'border-(--cs-accent-blue)/60 bg-(--cs-accent-blue)/12'
                  : hoveredDirectionIndex === row.directionIndex
                    ? 'border-(--cs-border) bg-(--cs-bg-card-hover)'
                    : 'border-(--cs-border)/60 bg-(--cs-bg-primary)/45 hover:bg-(--cs-bg-card-hover)/60'
              "
              @mouseenter="hoveredDirectionIndex = row.directionIndex"
              @mouseleave="hoveredDirectionIndex = null"
            >
              <span class="flex items-center gap-1.5 min-w-0">
                <span
                  class="w-2 h-2 rounded-full shrink-0"
                  :style="{ backgroundColor: directions[row.directionIndex]?.color }"
                />
                <span class="truncate font-medium">
                  {{ $t(`tools.items.stick_deadzone.${directions[row.directionIndex]?.labelKey}`) }}
                </span>
              </span>
              <span
                class="cs-mono tabular-nums text-[10px] shrink-0"
                :class="
                  row.completedCount >= row.targetCount
                    ? 'text-(--cs-accent-green) font-semibold'
                    : 'text-(--cs-text-secondary)'
                "
              >
                {{
                  row.completedCount >= row.targetCount
                    ? row.rMax.toFixed(3)
                    : `${row.completedCount}/${row.targetCount}`
                }}
              </span>
            </div>
          </div>
        </section>
      </aside>
    </main>
  </div>
</template>

<script setup lang="ts">
import { computed, onMounted, onUnmounted, reactive, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import {
  Check,
  ChevronDown,
  Copy,
  Download,
  Minus,
  Play,
  Plus,
  RotateCcw,
  SlidersHorizontal,
  Undo2,
} from 'lucide-vue-next'
import CsSelect from '../../../components/CsSelect.vue'
import CsTooltip from '../../../components/CsTooltip.vue'
import SquishSwitch from '../../../components/SquishSwitch.vue'
import { isWebView2 } from '../../../utils/themeManager'
import type { ToolHostContext } from '../../types'
import StickDeadzoneCanvas from './components/StickDeadzoneCanvas.vue'
import { createDeadzoneSession } from './engine.ts'
import {
  buildDeadzoneReportJson,
  copyDeadzoneReportJson,
  downloadDeadzoneReportPng,
} from './exportReport.ts'
import {
  computeDeadzoneSummary,
  computeRecommendedStabilityRadius,
  generateDirections,
  loadDeadzoneSettings,
  normalizeSettings,
  saveDeadzoneSettings,
} from './math.ts'
import type {
  DeadzoneSessionSnapshot,
  DeadzoneSettings,
  DirectionCount,
  Point2D,
  SequenceMode,
  StickSide,
} from './types.ts'

const props = defineProps<{
  context: ToolHostContext
}>()

const { t } = useI18n()

const DIRECTION_OPTIONS: readonly DirectionCount[] = [4, 8, 12]
const OUTER_OPTIONS: readonly number[] = [0.8, 0.85, 0.9, 0.95]
const SETTLE_OPTIONS: readonly number[] = [200, 400, 600, 800]
const MARGIN_OPTIONS: readonly number[] = [0, 0.005, 0.01, 0.02]
const STABILITY_OPTIONS: readonly number[] = [0.006, 0.012, 0.025, 0.05]
const SPIKE_TOLERANCE_OPTIONS: readonly number[] = [0, 0.05, 0.1, 0.2]
const SETTLE_TIMEOUT_OPTIONS: readonly number[] = [0, 1500, 2500, 4000]

const settings = reactive<DeadzoneSettings>(loadDeadzoneSettings())
const session = createDeadzoneSession(settings)
const snapshot = ref<DeadzoneSessionSnapshot>(session.getSnapshot())

const canvasCompRef = ref<InstanceType<typeof StickDeadzoneCanvas> | null>(null)
const advancedExpanded = ref(false)
const hoveredDirectionIndex = ref<number | null>(null)
const copiedJson = ref(false)
const exportingPng = ref(false)

let copyTimer: ReturnType<typeof setTimeout> | null = null
let tickRafId = 0
let lastBatchTimestampMs = 0

const inWebView2 = isWebView2()

const isHardwareConnected = computed(() => {
  const latest = props.context.latestGamepadData
  if (latest && typeof latest.connected === 'boolean') {
    return latest.connected
  }
  return props.context.devices.some((d) => d.connected)
})

const isPreviewSimulation = computed(() => !inWebView2 && !isHardwareConnected.value)
const canStartTest = computed(() => isHardwareConnected.value || isPreviewSimulation.value)

const activeDeviceMeta = computed(() => {
  const latest = props.context.latestGamepadData
  const selected =
    props.context.devices.find((d) => d.id === props.context.selectedDeviceId) ??
    props.context.devices.find((d) => d.connected)
  return {
    id: latest?.deviceId ?? selected?.id ?? (isPreviewSimulation.value ? 'preview-sim' : ''),
    name:
      latest?.customName ||
      latest?.deviceName ||
      selected?.name ||
      (isPreviewSimulation.value ? t('tools.items.stick_deadzone.preview_device_name') : ''),
    dataSource: latest?.dataSource ?? selected?.dataSource ?? 'auto',
  }
})

const activeDeviceLabel = computed(() => {
  if (isHardwareConnected.value) {
    return activeDeviceMeta.value.name || t('tools.items.stick_deadzone.connected_fallback')
  }
  if (isPreviewSimulation.value) {
    return t('tools.items.stick_deadzone.preview_mode_badge')
  }
  return t('tools.items.stick_deadzone.no_device_badge')
})

const isRunning = computed(
  () =>
    snapshot.value.phase === 'pull_out' ||
    snapshot.value.phase === 'hold_outer' ||
    snapshot.value.phase === 'wait_release' ||
    snapshot.value.phase === 'settling',
)

const recommendedStabilityRadius = computed(() =>
  computeRecommendedStabilityRadius(snapshot.value.liveJitterRadius),
)

const isLiveJitterOverTolerance = computed(
  () => snapshot.value.liveJitterRadius > settings.stabilityRadius,
)

const isSettlingStalled = computed(
  () =>
    snapshot.value.phase === 'settling' &&
    snapshot.value.settlingElapsedMs >= Math.max(1500, settings.settleDurationMs * 3),
)

const directions = computed(() => generateDirections(settings.directionCount))

const summary = computed(() =>
  computeDeadzoneSummary(snapshot.value.samples, {
    directionCount: settings.directionCount,
    repeatsPerDirection: settings.repeatsPerDirection,
    safetyMargin: settings.safetyMargin,
  }),
)

const sequenceOptions = computed(() => [
  { label: t('tools.items.stick_deadzone.seq_round_robin'), value: 'round-robin' },
  { label: t('tools.items.stick_deadzone.seq_per_direction'), value: 'per-direction' },
])

const currentDirectionSpec = computed(() => {
  const step = snapshot.value.currentStep
  if (!step) return null
  return directions.value[step.directionIndex] ?? null
})

const compactStepText = computed(() => {
  const phase = snapshot.value.phase
  if (phase === 'idle') {
    return canStartTest.value
      ? t('tools.items.stick_deadzone.phase_idle_title')
      : t('tools.items.stick_deadzone.phase_no_device_title')
  }
  if (phase === 'completed') {
    return t('tools.items.stick_deadzone.phase_completed_desc', {
      rmax: summary.value.rMax.toFixed(4),
      rrec: summary.value.rRecommended.toFixed(4),
    })
  }
  if (phase === 'paused_disconnected') {
    return t('tools.items.stick_deadzone.phase_paused_title')
  }

  const dir = currentDirectionSpec.value
  const dirName = dir ? t(`tools.items.stick_deadzone.${dir.labelKey}`) : ''
  const clock = dir?.clockLabel ?? ''
  const stepNum = snapshot.value.currentStepIndex + 1
  const total = snapshot.value.totalSteps

  if (phase === 'pull_out') {
    return t('tools.items.stick_deadzone.phase_pull_title', {
      step: stepNum,
      total,
      direction: dirName,
      clock,
    })
  }
  if (phase === 'hold_outer') {
    return t('tools.items.stick_deadzone.phase_hold_title', { direction: dirName })
  }
  if (phase === 'wait_release') {
    return t('tools.items.stick_deadzone.phase_release_title')
  }
  return t('tools.items.stick_deadzone.phase_settling_title')
})

const stepCounterText = computed(() => {
  const snap = snapshot.value
  if (snap.phase === 'hold_outer') return `${Math.round(snap.holdProgress * 100)}%`
  if (snap.phase === 'settling') return `${Math.round(snap.settleProgress * 100)}%`
  return `${snap.samples.length} / ${snap.totalSteps}`
})

const stepDotClass = computed(() => {
  if (isSettlingStalled.value) return 'bg-(--cs-accent-orange) animate-pulse'
  switch (snapshot.value.phase) {
    case 'wait_release':
      return 'bg-(--cs-accent-orange) animate-pulse'
    case 'hold_outer':
    case 'settling':
      return 'bg-(--cs-accent-green) animate-pulse'
    case 'completed':
      return 'bg-(--cs-accent-green)'
    case 'paused_disconnected':
      return 'bg-(--cs-accent-red)'
    case 'pull_out':
      return 'bg-(--cs-accent-blue)'
    default:
      return 'bg-(--cs-text-secondary)/50'
  }
})

const progressBarPercent = computed(() => {
  const snap = snapshot.value
  if (snap.phase === 'hold_outer') return snap.holdProgress * 100
  if (snap.phase === 'settling') return snap.settleProgress * 100
  if (snap.totalSteps <= 0) return 0
  return (snap.samples.length / snap.totalSteps) * 100
})

const progressBarColorClass = computed(() => {
  if (isSettlingStalled.value) return 'bg-(--cs-accent-orange)'
  const phase = snapshot.value.phase
  if (phase === 'hold_outer' || phase === 'settling' || phase === 'completed') {
    return 'bg-(--cs-accent-green)'
  }
  if (phase === 'wait_release') return 'bg-(--cs-accent-orange)'
  if (phase === 'paused_disconnected') return 'bg-(--cs-accent-red)'
  return 'bg-(--cs-accent-blue)'
})

function syncSnapshot() {
  snapshot.value = session.getSnapshot()
}

function patchSettings(partial: Partial<DeadzoneSettings>) {
  const merged = normalizeSettings({ ...settings, ...partial })
  Object.assign(settings, merged)
  saveDeadzoneSettings(merged)
  session.updateSettings(merged)
  syncSnapshot()
}

function setStick(side: StickSide) {
  if (isRunning.value || settings.stick === side) return
  canvasCompRef.value?.clearTrail()
  canvasCompRef.value?.resetViewMode()
  patchSettings({ stick: side })
}

function handleStart() {
  if (!canStartTest.value) return
  canvasCompRef.value?.clearTrail()
  canvasCompRef.value?.resetViewMode()
  session.start()
  syncSnapshot()
}

function handleResume() {
  if (!canStartTest.value) return
  session.resume()
  syncSnapshot()
}

function handleUndo() {
  if (session.undoLast()) {
    canvasCompRef.value?.clearTrail()
    syncSnapshot()
  }
}

function handleReset() {
  canvasCompRef.value?.clearTrail()
  canvasCompRef.value?.resetViewMode()
  session.reset()
  syncSnapshot()
}

function handleAutoFitStability() {
  patchSettings({ stabilityRadius: recommendedStabilityRadius.value })
}

function handleForceSettle() {
  if (session.forceSettle(performance.now())) {
    syncSnapshot()
  }
}

async function handleCopyJson() {
  if (snapshot.value.samples.length === 0) return
  const report = buildDeadzoneReportJson({
    device: activeDeviceMeta.value,
    settings: { ...settings },
    summary: summary.value,
    samples: snapshot.value.samples,
  })
  const ok = await copyDeadzoneReportJson(report)
  if (ok) {
    copiedJson.value = true
    if (copyTimer) clearTimeout(copyTimer)
    copyTimer = setTimeout(() => {
      copiedJson.value = false
    }, 1800)
  }
}

async function handleExportPng() {
  if (snapshot.value.samples.length === 0 || exportingPng.value) return
  exportingPng.value = true
  try {
    await downloadDeadzoneReportPng({
      device: activeDeviceMeta.value,
      settings: { ...settings },
      summary: summary.value,
      samples: snapshot.value.samples,
      directions: directions.value,
      labels: {
        title: t('tools.items.stick_deadzone.title'),
        stickLabel:
          settings.stick === 'left'
            ? t('tools.items.stick_deadzone.stick_left')
            : t('tools.items.stick_deadzone.stick_right'),
        rMaxLabel: t('tools.items.stick_deadzone.metric_rmax'),
        rRecLabel: t('tools.items.stick_deadzone.metric_rrec'),
        rAvgLabel: t('tools.items.stick_deadzone.metric_ravg'),
        rP95Label: t('tools.items.stick_deadzone.metric_rp95'),
        centroidLabel: t('tools.items.stick_deadzone.metric_centroid'),
        spreadLabel: t('tools.items.stick_deadzone.metric_spread'),
        axialLabel: t('tools.items.stick_deadzone.metric_axial'),
        hullLegend: t('tools.items.stick_deadzone.legend_hull'),
        axialLegend: t('tools.items.stick_deadzone.legend_axial'),
        centroidLegend: t('tools.items.stick_deadzone.legend_centroid'),
      },
    })
  } finally {
    exportingPng.value = false
  }
}

watch(isHardwareConnected, (connected) => {
  if (!connected) {
    session.setConnected(false)
    syncSnapshot()
  }
})

// 消费后端高频 gamepad_stream 批次
watch(
  () => props.context.latestGamepadData,
  (data) => {
    if (!data) return
    if (data.connected === false) {
      session.setConnected(false)
      syncSnapshot()
      return
    }
    if (data.inputPending) return

    const batch = settings.stick === 'left' ? data.leftStick : data.rightStick
    if (!batch || batch.length === 0) return

    const rawNow = performance.now()
    const n = batch.length
    const spreadMs = Math.min(8, n)
    const startMs = Math.max(lastBatchTimestampMs, n > 1 ? rawNow - spreadMs : rawNow)
    const endMs = Math.max(startMs, rawNow)
    const timed = batch.map((p, idx) => ({
      x: p.x,
      y: p.y,
      t: n > 1 ? startMs + (idx / (n - 1)) * (endMs - startMs) : endMs,
    }))
    lastBatchTimestampMs = endMs

    canvasCompRef.value?.pushTrailPoints(batch)
    session.pushBatch(timed)
    syncSnapshot()
  },
)

function handleSimPoint(pt: Point2D) {
  if (!isPreviewSimulation.value) return
  const nowMs = Math.max(lastBatchTimestampMs, performance.now())
  lastBatchTimestampMs = nowMs
  canvasCompRef.value?.pushTrailPoints([pt])
  session.pushSample({ x: pt.x, y: pt.y, t: nowMs })
  syncSnapshot()
}

function startTickLoop() {
  const step = () => {
    const phase = snapshot.value.phase
    if (phase === 'hold_outer' || phase === 'settling') {
      session.tick(performance.now())
      syncSnapshot()
    }
    tickRafId = requestAnimationFrame(step)
  }
  tickRafId = requestAnimationFrame(step)
}

function formatDecimal(val: number, digits: number): string {
  return summary.value.sampleCount > 0 ? val.toFixed(digits) : '—'
}

function formatPercent(val: number): string {
  return summary.value.sampleCount > 0 ? `${(val * 100).toFixed(2)}%` : '—'
}

onMounted(() => {
  startTickLoop()
})

onUnmounted(() => {
  if (tickRafId) cancelAnimationFrame(tickRafId)
  if (copyTimer) clearTimeout(copyTimer)
})
</script>
