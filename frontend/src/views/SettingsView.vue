<template>
  <div data-guide="settings-overview" class="h-full flex flex-col p-6 gap-6 max-w-4xl mx-auto">
    <!-- Page title -->
    <h1 class="text-2xl font-bold flex items-center gap-2">
      <Settings class="h-8 w-8 text-(--cs-accent-blue)" />

      {{ $t('settings') }}
    </h1>

    <div class="flex flex-col gap-10 pb-8">
      <!-- ── Appearance Category ────────────────────────────────── -->
      <section class="flex flex-col gap-4">
        <h2 class="text-sm font-bold text-(--cs-text-secondary) uppercase tracking-wider flex items-center gap-2 px-1">
          <Palette class="h-4 w-4" />

          {{ $t('settings_cat_appearance') }}
        </h2>

        <div class="flex flex-col gap-4">
          <div data-guide="settings-language" class="cs-card flex items-center justify-between">
            <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('language') }}</h3>
            <RubberSegment
              :items="languageOptions"
              :model-value="$i18n.locale"
              size="md"
              @change="(val) => setLocale(val)"
            />
          </div>

          <div data-guide="settings-theme" class="cs-card flex items-center justify-between">
            <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_theme') }}</h3>
            <RubberSegment
              :items="themeOptions"
              :model-value="baseTheme"
              size="md"
              @change="(val) => setTheme(val)"
            />
          </div>

          <div class="cs-card flex items-center justify-between">
            <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('ui_scale.title') }}</h3>
            <div class="flex items-center">
              <CsSelect v-model="uiScale" @change="setUiScale" :options="[
                { label: $t('ui_scale.85'), value: '85' },
                { label: $t('ui_scale.100'), value: '100' },
                { label: $t('ui_scale.125'), value: '125' },
                { label: $t('ui_scale.150'), value: '150' }
              ]" class="w-32" />
            </div>
          </div>


          <div class="cs-card flex flex-col gap-5">
            <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('theme.bg_title') }}</h3>
            <div class="flex items-start gap-4">
              <div
                class="relative w-32 h-20 rounded-lg border-2 border-dashed border-(--cs-border) overflow-hidden shrink-0 flex items-center justify-center bg-(--cs-bg-primary) cursor-pointer hover:border-(--cs-accent-blue) transition-colors group"
                @click="triggerUpload">
                <img v-if="bgImage" :src="bgImage" class="absolute inset-0 w-full h-full object-cover" />
                <div v-else
                  class="flex flex-col items-center gap-1 text-(--cs-text-secondary) group-hover:text-(--cs-accent-blue) transition-colors">
                  <Image class="h-6 w-6" />

                  <span class="text-[10px]">{{ $t('theme.bg_upload') }}</span>
                </div>
                <div v-if="bgImage"
                  class="absolute inset-0 bg-black/50 opacity-0 group-hover:opacity-100 transition-opacity flex items-center justify-center">
                  <span class="text-white text-xs">{{ $t('theme.bg_change') }}</span>
                </div>
              </div>
              <div class="flex flex-col gap-2 flex-1">
                <button @click="triggerUpload"
                  class="px-3 py-1.5 text-sm rounded-lg bg-(--cs-accent-blue)/15 text-(--cs-accent-blue) border border-(--cs-accent-blue)/30 hover:bg-(--cs-accent-blue)/25 transition-colors w-fit">
                  {{ bgImage ? $t('theme.bg_change') : $t('theme.bg_upload') }}
                </button>
                <button v-if="bgImage" @click="removeBg"
                  class="px-3 py-1.5 text-sm rounded-lg bg-(--cs-accent-red)/10 text-(--cs-accent-red) border border-(--cs-accent-red)/25 hover:bg-(--cs-accent-red)/20 transition-colors w-fit">
                  {{ $t('theme.bg_remove') }}
                </button>
                <p class="text-xs text-(--cs-text-secondary) mt-1">{{ $t('theme.bg_hint') }}</p>
              </div>
            </div>
            <input ref="fileInput" type="file" accept="image/*" class="hidden" @change="onFileChange" />
            <div class="flex flex-col gap-2">
              <label class="text-sm text-(--cs-text-secondary)">{{ $t('theme.bg_fit') }}</label>
              <RubberSegment
                :items="fitOptions"
                :model-value="bgFit"
                full-width
                size="md"
                @change="(val) => setBgFit(val)"
              />
            </div>
            <div class="flex flex-col gap-2">
              <div class="flex items-center justify-between">
                <label class="text-sm text-(--cs-text-secondary)">{{ $t('theme.bg_brightness') }}</label>
                <span class="text-sm cs-mono text-(--cs-text-primary)">{{ Math.round(bgBrightness * 100) }}%</span>
              </div>
              <div class="flex items-center gap-3">
                <Moon class="h-4 w-4 text-(--cs-text-secondary) shrink-0" />

                <input data-gp-focusable type="range" min="0.1" max="1.5" step="0.05" :value="bgBrightness"
                  @input="setBgBrightness(parseFloat($event.target.value))" 
                  class="cs-slider cs-slider-blue flex-1"
                  :style="{ background: `linear-gradient(90deg, var(--cs-accent-blue) ${((bgBrightness - 0.1) / (1.5 - 0.1)) * 100}%, var(--cs-border) ${((bgBrightness - 0.1) / (1.5 - 0.1)) * 100}%)` }" />
                <Sun class="h-4 w-4 text-(--cs-text-secondary) shrink-0" />

              </div>
            </div>
            <div class="flex flex-col gap-2">
              <div class="flex items-center justify-between">
                <label class="text-sm text-(--cs-text-secondary)">{{ $t('theme.bg_blur') }}</label>
                <span class="text-sm cs-mono text-(--cs-text-primary)">{{ bgBlur }}px</span>
              </div>
              <div class="flex items-center gap-3">
                <Sparkles class="h-4 w-4 text-(--cs-text-secondary) shrink-0" />

                <input data-gp-focusable type="range" min="0" max="20" step="0.5" :value="bgBlur"
                  @input="setBgBlur(parseFloat($event.target.value))" 
                  class="cs-slider cs-slider-blue flex-1"
                  :style="{ background: `linear-gradient(90deg, var(--cs-accent-blue) ${(bgBlur / 20) * 100}%, var(--cs-border) ${(bgBlur / 20) * 100}%)` }" />
                <LayoutGrid class="h-4 w-4 text-(--cs-text-secondary) shrink-0" />

              </div>
            </div>
          </div>

          <div class="cs-card flex flex-col gap-5">
            <div class="flex items-center justify-between">
              <div>
                <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('theme.glass_title') }}</h3>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('theme.glass_desc') }}</p>
              </div>
              <SquishSwitch data-gp-focusable :model-value="glassEnabled && !!bgImage" :disabled="!bgImage"
                :title="!bgImage ? $t('theme.glass_needs_bg') : ''"
                @update:model-value="setGlassEnabled" />
            </div>
            <p v-if="!bgImage" class="text-xs text-(--cs-accent-orange) flex items-center gap-1.5">
              <CircleHelp class="h-4 w-4 shrink-0" />

              {{ $t('theme.glass_needs_bg') }}
            </p>
            <template v-if="glassEnabled && bgImage">
              <div class="flex flex-col gap-2">
                <div class="flex items-center justify-between">
                  <label class="text-sm text-(--cs-text-secondary)">{{ $t('theme.glass_opacity') }}</label>
                  <span class="text-sm cs-mono text-(--cs-text-primary)">{{ Math.round(glassOpacity * 100) }}%</span>
                </div>
                <input data-gp-focusable type="range" min="0.1" max="0.98" step="0.01" :value="glassOpacity"
                  @input="setGlassOpacity(parseFloat($event.target.value))" 
                  class="cs-slider cs-slider-blue"
                  :style="{ background: `linear-gradient(90deg, var(--cs-accent-blue) ${((glassOpacity - 0.1) / (0.98 - 0.1)) * 100}%, var(--cs-border) ${((glassOpacity - 0.1) / (0.98 - 0.1)) * 100}%)` }" />
              </div>
              <div class="flex flex-col gap-2 mb-2">
                <div class="flex items-center justify-between">
                  <label class="text-sm text-(--cs-text-secondary)">{{ $t('theme.glass_blur') }}</label>
                  <span class="text-sm cs-mono text-(--cs-text-primary)">{{ glassBlur }}px</span>
                </div>
                <input data-gp-focusable type="range" min="0" max="30" step="1" :value="glassBlur"
                  @input="setGlassBlur(parseFloat($event.target.value))" 
                  class="cs-slider cs-slider-blue"
                  :style="{ background: `linear-gradient(90deg, var(--cs-accent-blue) ${(glassBlur / 30) * 100}%, var(--cs-border) ${(glassBlur / 30) * 100}%)` }" />
              </div>

            </template>
          </div>
        </div>
      </section>


      <!-- ── Input & Performance Category ─────────────────────── -->
      <section class="flex flex-col gap-4">
        <h2 class="text-sm font-bold text-(--cs-text-secondary) uppercase tracking-wider flex items-center gap-2 px-1">
          <Zap class="h-4 w-4" />

          {{ $t('settings_cat_input') }}
        </h2>

        <div class="flex flex-col gap-4">
          <!-- Input Acquisition Mode -->
          <div data-guide="settings-acquisition-mode" class="cs-card flex flex-col gap-3">
            <div class="flex items-start justify-between gap-4">
              <div>
                <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_acquisition_mode_title') }}
                </h3>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_acquisition_mode_desc') }}</p>
              </div>
              <RubberSegment
                :items="pollingModeOptions"
                :model-value="pollingMode"
                size="md"
                class="shrink-0"
                @change="(val) => setPollingMode(val)"
              />
            </div>
            <p class="text-xs italic text-(--cs-text-secondary)">
              {{ pollingMode === 'direct_hid' ? $t('settings_acquisition_mode_direct_hint') :
                $t('settings_acquisition_mode_wm_hint')
              }}
            </p>
          </div>

          <!-- Calculation Method -->
          <div class="cs-card flex flex-col gap-4">

            <div class="flex items-start justify-between gap-4">
              <div>
                <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('calculation_method.title') }}</h3>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('calculation_method.desc') }}</p>
              </div>
              <RubberSegment
                :items="calculationMethodOptions"
                :model-value="calculationMethod"
                size="md"
                class="shrink-0"
                @change="(val) => setCalculationMethod(val)"
              />
            </div>


            <p class="text-xs italic text-(--cs-text-secondary)">
              {{ calculationMethod === 'median' ? $t('calculation_method.median_hint') :
                $t('calculation_method.mean_hint') }}
            </p>
          </div>

          <!-- Report Rate Sample Window -->
          <div class="cs-card flex flex-col gap-4">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('report_window.title') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('report_window.desc') }}</p>
            </div>

            <RubberSegment
              :items="reportWindowOptions"
              :model-value="reportWindowSamples"
              full-width
              @change="(val) => setReportWindow(val)"
            />
          </div>

          <!-- Extended Input Polling Interval -->
          <div class="cs-card flex flex-col gap-4">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('gameinput_interval.title') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('gameinput_interval.desc') }}</p>
            </div>

            <RubberSegment
              :items="gameInputIntervalOptions"
              :model-value="gameInputIntervalUs"
              full-width
              @change="(val) => setGameInputInterval(val)"
            />

            <p class="text-xs italic text-(--cs-text-secondary)">
              {{ $t('gameinput_interval.hint') }}
            </p>
          </div>

          <!-- GameInput Acquisition Mode -->
          <div class="cs-card flex flex-col gap-4">
            <div class="flex items-start justify-between gap-4">
              <div>
                <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('gameinput_mode.title') }}</h3>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('gameinput_mode.desc') }}</p>
              </div>
              <RubberSegment
                :items="gameInputAcquisitionModeOptions"
                :model-value="gameInputAcquisitionMode"
                size="md"
                class="shrink-0"
                @change="(val) => setGameInputAcquisitionMode(val)"
              />
            </div>
            <p class="text-xs italic text-(--cs-text-secondary)">
              {{ gameInputAcquisitionMode === 'callback' ? $t('gameinput_mode.callback_hint') : $t('gameinput_mode.polling_hint') }}
            </p>
          </div>


          <!-- Device Unified Recognition -->
          <div class="cs-card flex items-center justify-between gap-4">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_unified_device_recognition') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_unified_device_recognition_desc') }}</p>
            </div>
            <SquishSwitch data-gp-focusable :model-value="unifiedDeviceRecognition"
              @update:model-value="setUnifiedDeviceRecognition" />
          </div>

          <DeviceFilterPanel />

          <div class="cs-card flex flex-col gap-4">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('display_metrics_refresh.title') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('display_metrics_refresh.desc') }}</p>
            </div>

            <RubberSegment
              :items="displayMetricsOptions"
              :model-value="displayMetricsState.refreshMs"
              full-width
              @change="(val) => setDisplayMetricsRefreshMs(val)"
            />
          </div>


          <!-- Aggressive Push Mode -->
          <div class="cs-card flex flex-col gap-4">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('push_interval.title') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('push_interval.desc') }}</p>
            </div>

            <RubberSegment
              :items="pushIntervalOptions"
              :model-value="pushIntervalMs"
              full-width
              @change="(val) => setPushInterval(val)"
            />

            <div v-if="pushIntervalMs < 8 && pushIntervalMs !== 0"
              class="flex items-start gap-2 rounded-lg border border-(--cs-accent-orange)/30 bg-(--cs-accent-orange)/10 px-3 py-2.5">
              <TriangleAlert class="h-4 w-4 text-(--cs-accent-orange) shrink-0 mt-0.5" />

              <p class="text-xs text-(--cs-accent-orange) leading-relaxed">{{ $t('push_interval.warning') }}</p>
            </div>

            <div v-if="pushIntervalMs === 0"
              class="flex items-start gap-2 rounded-lg border border-red-500/30 bg-red-500/10 px-3 py-2.5">
              <svg xmlns="http://www.w3.org/2000/svg" class="h-4 w-4 text-red-400 shrink-0 mt-0.5" fill="none"
                viewBox="0 0 24 24" stroke="currentColor">
                <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2"
                  d="M12 9v2m0 4h.01m-6.938 4h13.856c1.54 0 2.502-1.667 1.732-3L13.732 4c-.77-1.333-2.694-1.333-3.464 0L3.34 16c-.77 1.333.192 3 1.732 3z" />
              </svg>
              <p class="text-xs text-red-400 leading-relaxed">{{ $t('push_interval.warning_realtime') }}</p>
            </div>
          </div>
        </div>
      </section>

      <!-- ── System Category ────────────────────────────────────── -->
      <section class="flex flex-col gap-4">
        <h2 class="text-sm font-bold text-(--cs-text-secondary) uppercase tracking-wider flex items-center gap-2 px-1">
          <Cpu class="h-4 w-4" />

          {{ $t('settings_cat_system') }}
        </h2>

        <div class="flex flex-col gap-4">
          <div class="cs-card flex flex-col gap-4">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_remote_curve_library_title') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_remote_curve_library_desc') }}</p>
            </div>

            <div class="flex flex-col gap-2">
              <input
                v-model="remoteCurveLibraryUrl"
                type="url"
                :placeholder="DEFAULT_REMOTE_CURVE_LIBRARY_URL"
                class="w-full px-3 py-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 text-sm text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors"
              />
            </div>

            <div class="flex flex-wrap gap-2 justify-end">
              <button
                data-gp-focusable
                @click="saveRemoteCurveLibrarySetting"
                class="px-4 py-2 text-sm rounded-lg bg-(--cs-accent-blue)/15 text-(--cs-accent-blue) border border-(--cs-accent-blue)/30 hover:bg-(--cs-accent-blue)/25 transition-colors"
              >
                {{ $t('settings_remote_curve_library_save') }}
              </button>
              <button
                data-gp-focusable
                @click="resetRemoteCurveLibrarySetting"
                class="px-4 py-2 text-sm rounded-lg border bg-(--cs-bg-primary)/60 border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors"
              >
                {{ $t('settings_remote_curve_library_reset') }}
              </button>
            </div>
          </div>

          <!-- Update -->
          <div class="cs-card flex flex-col gap-4">
            <!-- <div class="flex items-center gap-2">
              <Download class="h-5 w-5 text-(--cs-accent-blue) shrink-0" />

              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('update.section_title') }}</h3>
            </div> -->

            <!-- Guide Controls -->
            <div class="flex items-center justify-between border-b border-(--cs-border)/50 pb-4 mb-2 gap-4">
              <div>
                <p class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_guide_enabled') }}</p>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_guide_enabled_desc') }}</p>
              </div>
              <div class="flex items-center gap-3 shrink-0">
                <button data-gp-focusable @click="openGuide"
                  class="px-4 py-2 text-sm rounded-lg border transition-colors bg-(--cs-accent-blue)/10 text-(--cs-accent-blue) border-(--cs-accent-blue)/30 hover:bg-(--cs-accent-blue)/20">
                  {{ $t('settings_open_guide') }}
                </button>
                <SquishSwitch data-gp-focusable :model-value="guideEnabled"
                  @update:model-value="setGuideEnabled" />
              </div>
            </div>

            <!-- Gamepad Navigation Toggle -->
            <div class="flex items-center justify-between border-b border-(--cs-border)/50 pb-4 mb-2">
              <div class="mr-5">
                <p class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_gamepad_nav') }}</p>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_gamepad_nav_desc') }}</p>
              </div>
              <SquishSwitch data-gp-focusable v-model="globalState.enableGamepadNav" />
            </div>

            <!-- Background Push Toggle -->
            <div class="flex items-center justify-between border-b border-(--cs-border)/50 pb-4 mb-2">
              <div class="mr-5">
                <p class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_background_push') }}</p>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_background_push_desc') }}</p>
              </div>
              <SquishSwitch data-gp-focusable :model-value="backgroundPush"
                @update:model-value="setBackgroundPush" />
            </div>

            <!-- Minimize To Tray Toggle -->
            <div class="flex items-center justify-between border-b border-(--cs-border)/50 pb-4 mb-2">
              <div class="mr-5">
                <p class="text-base font-semibold text-(--cs-text-primary)">{{ $t('settings_minimize_to_tray') }}</p>
                <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_minimize_to_tray_desc') }}</p>
              </div>
              <SquishSwitch data-gp-focusable :model-value="minimizeToTray"
                @update:model-value="setMinimizeToTray" />
            </div>

            <template v-if="!globalState?.isSteamBuild">
              <!-- 自动检查开关 -->
              <div class="flex items-center justify-between">
                <div class="mr-5">
                  <p class="text-base font-semibold text-(--cs-text-primary)">{{ $t('update.auto_check') }}</p>
                  <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('update.auto_check_hint') }}</p>
                </div>
                <SquishSwitch data-gp-focusable :model-value="autoCheckUpdate"
                  @update:model-value="setAutoCheckUpdate" />
              </div>

              <!-- 手动检查按钮 + 状态 -->
              <div class="flex items-center gap-3">
                <button data-gp-focusable @click="triggerCheck" :disabled="updateCheckStatus === 'checking'"
                  class="px-4 py-2 text-sm rounded-lg border transition-colors bg-(--cs-accent-blue)/10 text-(--cs-accent-blue) border-(--cs-accent-blue)/30 hover:bg-(--cs-accent-blue)/20 disabled:opacity-50 disabled:cursor-not-allowed">
                  {{ updateCheckStatus === 'checking' ? $t('update.checking') : $t('update.check_now') }}
                </button>
                <span v-if="updateCheckStatus === 'up_to_date'" class="text-xs text-(--cs-accent-green)">
                  {{ $t('update.up_to_date') }}
                </span>
                <span v-else-if="updateCheckStatus === 'available'"
                  class="text-xs text-(--cs-accent-red) flex items-center gap-1">
                  <span class="w-1.5 h-1.5 rounded-full bg-(--cs-accent-red) inline-block"></span>
                  {{ $t('update.new_available') }}
                </span>
                <span v-else-if="updateCheckStatus === 'error'" class="text-xs text-(--cs-text-secondary)">
                  {{ $t('update.check_failed') }}
                </span>
              </div>
            </template>
          </div>

          <!-- Danger Zone -->
          <div class="cs-card flex items-center justify-between border border-(--cs-accent-red)/25">
            <div class="mr-5">
              <h3 class="text-base font-semibold text-(--cs-accent-red)">{{ $t('settings_danger_zone') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-0.5">{{ $t('settings_clear_data_message') }}</p>
            </div>
            <button data-gp-focusable @click="handleClearData"
              class="ml-6 shrink-0 px-4 py-2 text-sm rounded-lg font-medium bg-(--cs-accent-red)/10 text-(--cs-accent-red) border border-(--cs-accent-red)/30 hover:bg-(--cs-accent-red)/20 transition-colors">
              {{ $t('settings_clear_data') }}
            </button>
          </div>
        </div>
      </section>
    </div>

  </div>
</template>

<script setup>
import { ref, inject, onMounted, computed, onBeforeUnmount } from 'vue'
import { useI18n } from 'vue-i18n'
import { useTheme, loadTheme, applyTheme, saveTheme } from '../utils/themeManager'
import { uiScale, setUiScale } from '../utils/scaleManager'
import { useDisplayMetrics } from '../composables/useDisplayMetrics'
import { Moon, Sun, Settings, Palette, Image, Maximize, Minimize, Move, Grid, Sparkles, LayoutGrid, CircleHelp, Layers, Zap, TriangleAlert, Cpu, Download, ChevronDown } from 'lucide-vue-next'
import {
  DEFAULT_REMOTE_CURVE_LIBRARY_URL,
  isValidRemoteCurveLibraryUrl,
  loadRemoteCurveLibraryUrl,
  resetRemoteCurveLibraryUrl,
  saveRemoteCurveLibraryUrl,
} from '../utils/curveTool'

import CsSelect from '../components/CsSelect.vue'
import SquishSwitch from '../components/SquishSwitch.vue'
import RubberSegment from '../components/RubberSegment.vue'
import DeviceFilterPanel from '../components/DeviceFilterPanel.vue'

const { locale, t } = useI18n()

const languageOptions = [
  { value: 'en', label: 'English' },
  { value: 'zh', label: '中文' },
  { value: 'ja', label: '日本語' }
]

const themeOptions = computed(() => [
  { value: 'dark', label: t('theme_dark'), icon: Moon },
  { value: 'light', label: t('theme_light'), icon: Sun }
])

const fitOptions = computed(() => [
  { value: 'cover', label: t('theme.fit_cover'), icon: Maximize },
  { value: 'contain', label: t('theme.fit_contain'), icon: Minimize },
  { value: 'center', label: t('theme.fit_center'), icon: Move },
  { value: 'tile', label: t('theme.fit_tile'), icon: Grid }
])

const pollingModeOptions = computed(() => [
  { value: 'wm_input', label: t('settings_acquisition_mode_wm') },
  { value: 'direct_hid', label: t('settings_acquisition_mode_direct') }
])

const calculationMethodOptions = computed(() => [
  { value: 'median', label: t('calculation_method.median') },
  { value: 'mean', label: t('calculation_method.mean') }
])

const gameInputAcquisitionModeOptions = computed(() => [
  { value: 'polling', label: t('gameinput_mode.polling') },
  { value: 'callback', label: t('gameinput_mode.callback') }
])

const reportWindowOptions = computed(() =>
  REPORT_WINDOW_OPTIONS.map(n => ({
    value: n,
    label: t('report_window.label_samples', { n }),
    hint: t('report_window.hint_ms', { ms: n })
  }))
)

const gameInputIntervalOptions = computed(() =>
  GAMEINPUT_REPORT_INTERVAL_OPTIONS.map(opt => ({
    value: opt.us,
    label: opt.label,
    hint: opt.hint
  }))
)

const displayMetricsOptions = computed(() =>
  displayMetricsRefreshOptions.map(ms => ({
    value: ms,
    label: ms === 0 ? t('display_metrics_refresh.realtime') : t('display_metrics_refresh.label_ms', { n: ms })
  }))
)

const pushIntervalOptions = computed(() =>
  PUSH_INTERVAL_OPTIONS.map(ms => {
    let label = t('push_interval.label_ms', { n: ms })
    if (ms === 8) label = t('push_interval.off_label')
    if (ms === 0) label = `☢ ${t('push_interval.realtime_label')}`
    return {
      value: ms,
      label
    }
  })
)
const fileInput = ref(null)

const { baseTheme, bgImage, bgFit, bgBrightness, bgBlur, glassEnabled, glassOpacity, glassBlur } = useTheme()

const confirm = inject('confirm')
const toast = inject('toast')
const globalState = inject('globalState')
const guideController = inject('guideController')
const guideEnabled = guideController?.guideEnabled ?? ref(true)
const remoteCurveLibraryUrl = ref(loadRemoteCurveLibraryUrl())
const { displayMetricsState, displayMetricsRefreshOptions, setDisplayMetricsRefreshMs } = useDisplayMetrics()

// ─── Update Checker ───────────────────────────────────────────────────────────
const { updateCheckStatus, triggerCheck } = inject('updateChecker')
const autoCheckUpdate = ref(localStorage.getItem('auto-check-update') !== 'false')

function setAutoCheckUpdate(val) {
  autoCheckUpdate.value = val
  localStorage.setItem('auto-check-update', val ? 'true' : 'false')
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'set_auto_check_update', enabled: val }))
  }
}

// ─── Background Push ──────────────────────────────────────────────────────────
const backgroundPush = ref(localStorage.getItem('background-push') === 'true')

function setBackgroundPush(val) {
  backgroundPush.value = val
  try { localStorage.setItem('background-push', val ? 'true' : 'false') } catch (e) {}
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'set_background_push', enabled: val }))
  }
}

// ─── Minimize To Tray ────────────────────────────────────────────────────────
const minimizeToTray = ref(localStorage.getItem('minimize-to-tray') === 'true')

function setMinimizeToTray(val) {
  minimizeToTray.value = val
  try { localStorage.setItem('minimize-to-tray', val ? 'true' : 'false') } catch (e) {}
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'set_minimize_to_tray', enabled: val }))
  }
}

function saveRemoteCurveLibrarySetting() {
  const nextUrl = remoteCurveLibraryUrl.value.trim()
  if (!isValidRemoteCurveLibraryUrl(nextUrl)) {
    toast?.show(t('curve_tool.remote_library_invalid'), 'warning', 2600)
    return
  }

  saveRemoteCurveLibraryUrl(nextUrl)
  remoteCurveLibraryUrl.value = nextUrl
  toast?.show(t('curve_tool.remote_library_url_saved'), 'success', 2200)
}

function resetRemoteCurveLibrarySetting() {
  resetRemoteCurveLibraryUrl()
  remoteCurveLibraryUrl.value = DEFAULT_REMOTE_CURVE_LIBRARY_URL
  toast?.show(t('curve_tool.remote_library_url_reset_default'), 'success', 2200)
}

// ─── Aggressive Push Mode ─────────────────────────────────────────────────────
const PUSH_INTERVAL_OPTIONS = [8, 4, 2, 1, 0]
const pushIntervalMs = ref(8)

function setPushInterval(ms) {
  pushIntervalMs.value = ms
  try { localStorage.setItem('push-interval-ms', String(ms)) } catch (e) { }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_push_interval', intervalMs: ms })
    )
  }
}

// ─── Report Rate Sample Window ───────────────────────────────────────────────
const REPORT_WINDOW_OPTIONS = [100, 300, 600, 1000]
const reportWindowSamples = ref(300)

function setReportWindow(n) {
  reportWindowSamples.value = n
  try { localStorage.setItem('report-window-samples', String(n)) } catch (e) { }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_report_window', samples: n })
    )
  }
}

// ─── Input Acquisition Mode ───────────────────────────────────────────────────
const pollingMode = ref('direct_hid')

function setPollingMode(mode) {
  const oldMode = pollingMode.value
  pollingMode.value = mode
  try { localStorage.setItem('acquisition-mode', mode) } catch (e) { }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_acquisition_mode', mode })
    )
  }

  // Show warning if switched to Direct HID
  if (mode === 'direct_hid' && oldMode !== 'direct_hid') {
    toast?.show(t('settings_acquisition_mode_direct_warning'), 'warning', 5000)
  } else if (mode === 'wm_input' && oldMode !== 'wm_input') {
    toast?.show(t('settings_acquisition_mode_wm_warning'), 'warning', 5000)
  }
}

// ─── Calculation Method ───────────────────────────────────────────────────────
const calculationMethod = ref('mean')

function setCalculationMethod(method) {
  calculationMethod.value = method
  try { localStorage.setItem('calculation-method', method) } catch (e) { }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_calculation_method', method })
    )
  }
}

// ─── Extended Input Polling Interval ──────────────────────────────────────────
const GAMEINPUT_REPORT_INTERVAL_OPTIONS = [
  { us: 100, label: '0.1ms', hint: '10000Hz' },
  { us: 500, label: '0.5ms', hint: '2000Hz' },
  { us: 1000, label: '1ms', hint: '1000Hz' },
  { us: 2000, label: '2ms', hint: '500Hz' },
]
const gameInputIntervalUs = ref(100)

function setGameInputInterval(us) {
  gameInputIntervalUs.value = us
  try { localStorage.setItem('gameinput-interval-us', String(us)) } catch (e) { }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_gameinput_report_interval', intervalUs: us })
    )
  }
}

// ─── GameInput Acquisition Mode ───────────────────────────────────────────────
const gameInputAcquisitionMode = ref('callback')

function setGameInputAcquisitionMode(mode) {
  gameInputAcquisitionMode.value = mode
  try { localStorage.setItem('gameinput-acquisition-mode', mode) } catch (e) { }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_gameinput_acquisition_mode', mode })
    )
  }
}

const unifiedDeviceRecognition = computed(() => globalState?.unifiedDeviceRecognitionEnabled !== false)

function setUnifiedDeviceRecognition(enabled) {
  if (globalState) {
    globalState.unifiedDeviceRecognitionEnabled = enabled
  }
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'set_unified_device_recognition',
      enabled,
    }))
  }
  toast?.show(
    enabled
      ? t('settings_unified_device_recognition_on_toast')
      : t('settings_unified_device_recognition_off_toast'),
    'info',
    2200,
  )
}



const handleSettingsMessage = (event) => {
  try {
    const data = typeof event.data === 'string' ? JSON.parse(event.data) : event.data
    if (data && data.type === 'bg_image_selected') {
      bgImage.value = 'https://app.media/bg_image?t=' + Date.now()
      applyTheme()
      saveTheme()
    }
  } catch (e) { }
}

onMounted(() => {
  loadTheme()

  if (window.chrome?.webview) {
    window.chrome.webview.addEventListener('message', handleSettingsMessage)
  }

  // 恢复推送间隔并同步到后端（用 null 判断以正确恢复 0ms 实时模式）
  const savedIntervalRaw = localStorage.getItem('push-interval-ms')
  const savedInterval = savedIntervalRaw !== null ? parseInt(savedIntervalRaw, 10) : 8
  pushIntervalMs.value = PUSH_INTERVAL_OPTIONS.includes(savedInterval) ? savedInterval : 8
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_push_interval', intervalMs: pushIntervalMs.value })
    )
  }

  // 恢复采样窗口并同步到后端
  const savedWindow = parseInt(localStorage.getItem('report-window-samples') || '300', 10)
  reportWindowSamples.value = REPORT_WINDOW_OPTIONS.includes(savedWindow) ? savedWindow : 300
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_report_window', samples: reportWindowSamples.value })
    )
  }

  // 恢复输入采集模式并同步到后端
  const savedAcquisitionMode = localStorage.getItem('acquisition-mode')
  pollingMode.value = savedAcquisitionMode === 'wm_input' ? 'wm_input' : 'direct_hid'
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_acquisition_mode', mode: pollingMode.value })
    )
  }

  // 恢复计算方法并同步到后端
  const savedCalcMethod = localStorage.getItem('calculation-method') || 'mean'
  calculationMethod.value = savedCalcMethod === 'median' ? 'median' : 'mean'
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_calculation_method', method: calculationMethod.value })
    )
  }

  // 恢复后台推送设置并同步到后端
  backgroundPush.value = localStorage.getItem('background-push') === 'true'
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_background_push', enabled: backgroundPush.value })
    )
  }

  // 恢复最小化到托盘设置并同步到后端
  minimizeToTray.value = localStorage.getItem('minimize-to-tray') === 'true'
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_minimize_to_tray', enabled: minimizeToTray.value })
    )
  }

  // 恢复扩展输入轮询间隔并同步到后端
  const savedGameInputInterval = parseInt(localStorage.getItem('gameinput-interval-us') || '100', 10)
  const validIntervals = GAMEINPUT_REPORT_INTERVAL_OPTIONS.map(opt => opt.us)
  gameInputIntervalUs.value = validIntervals.includes(savedGameInputInterval) ? savedGameInputInterval : 100
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_gameinput_report_interval', intervalUs: gameInputIntervalUs.value })
    )
  }

  // 恢复 GameInput 采集模式并同步到后端
  const savedAcqMode = localStorage.getItem('gameinput-acquisition-mode') || 'callback'
  gameInputAcquisitionMode.value = savedAcqMode === 'polling' ? 'polling' : 'callback'
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(
      JSON.stringify({ type: 'set_gameinput_acquisition_mode', mode: gameInputAcquisitionMode.value })
    )
  }
})

onBeforeUnmount(() => {
  if (window.chrome?.webview) {
    window.chrome.webview.removeEventListener('message', handleSettingsMessage)
  }
})

function openGuide() {
  guideController?.startGuide?.(true)
}

function setGuideEnabled(val) {
  guideController?.setGuideEnabled?.(val)
}

function setLocale(lang) {
  locale.value = lang
  try { localStorage.setItem('user-locale', lang) } catch (e) { console.error(e) }
}

function setTheme(theme) {
  baseTheme.value = theme
  applyTheme()
  saveTheme()
  // 同步至覆盖层服务器，使 OBS Browser Source 实时获取新主题
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'update_overlay_theme', theme }))
  }
}

function triggerUpload() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'select_bg_image' }))
  } else {
    fileInput.value?.click()
  }
}

function onFileChange(e) {
  const file = e.target.files?.[0]
  if (!file) return
  const reader = new FileReader()
  reader.onload = (ev) => {
    // Compress image via canvas before storing to avoid localStorage quota errors
    const img = new Image()
    img.onload = () => {
      const MAX = 1920
      let w = img.width
      let h = img.height
      if (w > MAX || h > MAX) {
        if (w > h) { h = Math.round(h * MAX / w); w = MAX }
        else { w = Math.round(w * MAX / h); h = MAX }
      }
      const canvas = document.createElement('canvas')
      canvas.width = w
      canvas.height = h
      canvas.getContext('2d').drawImage(img, 0, 0, w, h)
      bgImage.value = canvas.toDataURL('image/jpeg', 0.85)
      applyTheme()
      saveTheme()
    }
    img.src = ev.target.result
  }
  reader.readAsDataURL(file)
  e.target.value = ''
}

function removeBg() {
  bgImage.value = ''
  applyTheme()
  saveTheme()
}

function setBgFit(fit) {
  bgFit.value = fit
  applyTheme()
  saveTheme()
}

function setBgBrightness(val) {
  bgBrightness.value = val
  applyTheme()
  saveTheme()
}

function setBgBlur(val) {
  bgBlur.value = val
  applyTheme()
  saveTheme()
}

function setGlassEnabled(val) {
  glassEnabled.value = val
  applyTheme()
  saveTheme()
}

function setGlassOpacity(val) {
  glassOpacity.value = val
  applyTheme()
  saveTheme()
}

function setGlassBlur(val) {
  glassBlur.value = val
  applyTheme()
  saveTheme()
}

async function handleClearData() {
  const ok = await confirm.show({
    title: t('settings_clear_data_title'),
    message: t('settings_clear_data_message'),
    confirmText: t('settings_clear_data_confirm'),
    danger: true,
  })
  if (ok && window.chrome?.webview) {
    // 在后端删除 AppData 目录前清空前端 localStorage（其所在 WebView2 用户数据目录可能不同）
    localStorage.clear()
    window.chrome.webview.postMessage(JSON.stringify({ type: 'clear_app_data' }))
  }
}
</script>
