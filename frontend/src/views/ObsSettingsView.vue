<template>
  <div data-guide="overlay-overview" class="w-full flex flex-col p-6 gap-6 max-w-5xl mx-auto">
    <!-- Page title -->
    <div class="flex items-center justify-between gap-4">
      <h1 class="text-2xl font-bold flex items-center gap-2">
        <Layers2 class="h-8 w-8 text-(--cs-accent-blue)" />
        {{ $t('nav.overlay') }}
      </h1>

      <button
        data-gp-focusable
        type="button"
        @click="openOverlayDocs"
        class="inline-flex items-center gap-1.5 text-xs font-medium text-(--cs-text-secondary) hover:text-(--cs-accent-blue) transition-colors cursor-pointer shrink-0"
      >
        <BookOpen class="h-3.5 w-3.5" />
        <span>{{ $t('overlay.usage_guide') }}</span>
        <ExternalLink class="h-3 w-3 opacity-70" />
      </button>
    </div>


    <div class="flex flex-col lg:flex-row items-start gap-6 pb-4">

      <!-- Left Column: Controls & Templates -->
      <div class="w-full lg:w-5/12 flex flex-col gap-6 shrink-0">

        <!-- Toggle Service -->
        <section class="cs-card flex flex-col gap-4">
          <div class="flex items-center justify-between">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('overlay.enable') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-1">{{ $t('overlay.enable_hint') }}</p>
            </div>
            <SquishSwitch data-gp-focusable :model-value="overlayEnabled"
              @update:model-value="val => setOverlayEnabled(val, localPort)" />
          </div>

          <!-- Port Setting -->
          <div class="pt-2 border-t border-(--cs-border)/50 flex flex-col gap-2">
            <div class="flex items-center justify-between">
               <label class="text-sm font-medium text-(--cs-text-primary)">{{ $t('overlay.port_label') }}</label>
               <div class="flex items-center gap-2">
                 <input 
                   data-gp-focusable
                   v-model.number="localPort"
                   type="number"
                   min="1024"
                   max="65535"
                   class="w-24 px-3 py-1.5 text-sm font-mono bg-(--cs-bg-primary) border border-(--cs-border) rounded-lg focus:border-(--cs-accent-blue) outline-none transition-colors"
                   :class="{'border-(--cs-accent-red)': !isPortValid}"
                   @blur="handlePortBlur"
                   @keyup.enter="handlePortBlur"
                 />
               </div>
            </div>
            <p v-if="!isPortValid" class="text-[11px] text-(--cs-accent-red)">{{ $t('overlay.invalid_port') }}</p>
            <p v-else class="text-[11px] text-(--cs-text-secondary)">{{ $t('overlay.port_hint') }}</p>
          </div>
        </section>

        <section class="cs-card flex flex-col gap-4">
          <div class="flex flex-col gap-3">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('overlay.desktop_windows_title') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-1 leading-relaxed">{{ $t('overlay.desktop_windows_desc') }}</p>
            </div>
            <div class="flex items-center gap-2 flex-wrap">
              <button
                data-gp-focusable
                @click="openCreateDesktopOverlayDialog"
                class="inline-flex h-8 items-center gap-1.5 whitespace-nowrap rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 px-3 text-sm text-(--cs-text-primary) hover:border-(--cs-accent-blue)/40 hover:bg-(--cs-bg-card-hover)"
              >
                <Plus class="h-4 w-4 shrink-0 text-(--cs-accent-blue)" />
                {{ $t('overlay.new_desktop_window') }}
              </button>

              <CsTooltip
                :text="desktopOverlayEditMode ? $t('overlay.edit_mode_active_hint') : $t('overlay.edit_mode_locked_hint')"
                position="top"
              >
                <button
                  data-gp-focusable
                  :disabled="desktopOverlays.length === 0"
                  @click="toggleDesktopOverlayEditMode"
                  class="inline-flex h-8 items-center gap-1.5 whitespace-nowrap rounded-lg border px-3 text-sm font-medium transition-colors disabled:opacity-45 disabled:pointer-events-none"
                  :class="desktopOverlayEditMode
                    ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue) text-white hover:opacity-90'
                    : 'border-(--cs-border) bg-(--cs-bg-primary)/60 text-(--cs-text-primary) hover:border-(--cs-accent-blue)/40 hover:bg-(--cs-bg-card-hover)'"
                >
                  <Lock v-if="desktopOverlayEditMode" class="h-3.5 w-3.5 shrink-0" />
                  <Move v-else class="h-3.5 w-3.5 shrink-0 text-(--cs-accent-blue)" />
                  {{ desktopOverlayEditMode ? $t('overlay.lock_desktop_windows') : $t('overlay.edit_desktop_windows') }}
                </button>
              </CsTooltip>
            </div>
          </div>

          <div class="flex flex-col gap-2">
            <div v-if="desktopOverlays.length === 0" class="rounded-xl border border-dashed border-(--cs-border) px-4 py-5 text-sm text-(--cs-text-secondary) text-center">
              {{ $t('overlay.no_desktop_windows') }}
            </div>

            <div v-else class="flex flex-col gap-2">
              <div
                v-for="overlay in desktopOverlays"
                :key="overlay.id"
                class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/50 p-2 flex flex-wrap items-center justify-between gap-2"
              >
                <div class="min-w-[120px] flex-1 px-2.5 py-1 text-sm text-(--cs-text-primary)">
                  <div class="truncate font-medium">{{ getTemplateTitle(overlay.templateId) }}</div>
                  <div
                    v-if="getOverlaySummaryTags(overlay).length > 0"
                    class="mt-1 flex flex-wrap items-center gap-1"
                  >
                    <span
                      v-for="tag in getOverlaySummaryTags(overlay)"
                      :key="tag"
                      class="inline-flex items-center rounded-md border border-(--cs-border)/70 bg-(--cs-bg-card) px-1.5 py-0.5 text-[10px] font-mono leading-none text-(--cs-text-secondary)"
                    >
                      {{ tag }}
                    </span>
                  </div>
                </div>

                <div class="flex items-center gap-1 shrink-0 ml-auto">
                  <div class="flex items-center gap-0.5 shrink-0">
                    <button
                      data-gp-focusable
                      @click="adjustDesktopOverlayScale(overlay.id, -10)"
                      class="inline-flex h-8 w-7 items-center justify-center rounded-lg text-sm text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer"
                    >
                      -
                    </button>

                    <label class="flex items-center gap-1 h-8 px-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) shrink-0">
                      <input
                        data-gp-focusable
                        :value="getScaleInputValue(overlay)"
                        type="text"
                        inputmode="numeric"
                        class="w-9 bg-transparent text-right text-sm text-(--cs-text-primary) outline-none"
                        @input="setScaleInputValue(overlay.id, ($event.target as HTMLInputElement).value)"
                        @blur="commitDesktopOverlayScale(overlay.id)"
                        @keyup.enter="commitDesktopOverlayScale(overlay.id)"
                      />
                      <span class="text-xs text-(--cs-text-secondary)">%</span>
                    </label>

                    <button
                      data-gp-focusable
                      @click="adjustDesktopOverlayScale(overlay.id, 10)"
                      class="inline-flex h-8 w-7 items-center justify-center rounded-lg text-sm text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer"
                    >
                      +
                    </button>
                  </div>

                  <CsTooltip
                    :text="hasOverlayParams(overlay.templateId) ? $t('overlay.configure_window_params') : $t('overlay.no_configurable_params')"
                    position="top"
                  >
                    <button
                      data-gp-focusable
                      type="button"
                      :disabled="!hasOverlayParams(overlay.templateId)"
                      @click="openEditDesktopOverlayParamsDialog(overlay)"
                      class="inline-flex h-8 w-8 items-center justify-center rounded-lg transition-colors shrink-0 disabled:opacity-40 disabled:cursor-not-allowed cursor-pointer"
                      :class="hasCustomOverlayParams(overlay.templateId, overlay.route)
                        ? 'text-(--cs-accent-blue) hover:bg-(--cs-accent-blue)/10'
                        : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover)'"
                    >
                      <SlidersHorizontal class="h-4 w-4" />
                    </button>
                  </CsTooltip>

                  <CsTooltip :text="$t('overlay.delete_window')" position="top">
                    <button
                      data-gp-focusable
                      type="button"
                      @click="deleteDesktopOverlay(overlay.id)"
                      class="inline-flex h-8 w-8 items-center justify-center rounded-lg text-(--cs-accent-red) hover:bg-(--cs-accent-red)/10 transition-colors shrink-0 cursor-pointer"
                    >
                      <Trash2 class="h-4 w-4" />
                    </button>
                  </CsTooltip>
                </div>
              </div>
            </div>
          </div>
        </section>



        <!-- <section class="cs-card flex flex-col gap-4">
          <div class="flex items-start justify-between gap-3">
            <div>
              <h3 class="text-base font-semibold text-(--cs-text-primary)">{{ $t('overlay.desktop_windows_title') }}</h3>
              <p class="text-xs text-(--cs-text-secondary) mt-1">{{ $t('overlay.desktop_windows_desc') }}</p>
            </div>
            <div class="flex items-center gap-2 shrink-0">
              <button
                data-gp-focusable
                @click="openCreateDesktopOverlayDialog"
                class="inline-flex h-8 items-center gap-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) px-3 text-sm text-(--cs-text-primary) hover:border-(--cs-accent-blue)/40 hover:bg-(--cs-bg-card-hover)"
              >
                <Plus class="h-4 w-4 text-(--cs-accent-blue)" />
                {{ $t('overlay.new_desktop_window') }}
              </button>
            </div>
          </div>

          <div class="flex flex-col gap-2">
            <div v-if="desktopOverlays.length === 0" class="rounded-xl border border-dashed border-(--cs-border) px-4 py-5 text-sm text-(--cs-text-secondary) text-center">
              {{ $t('overlay.no_desktop_windows') }}
            </div>

            <div v-else class="flex flex-col gap-2">
              <div
                v-for="overlay in desktopOverlays"
                :key="overlay.id"
                class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/50 p-2 flex flex-wrap items-center justify-between gap-2"
              >
                <div class="min-w-[120px] flex-1 px-2.5 py-1 text-sm text-(--cs-text-primary)">
                  <div class="truncate font-medium">{{ getTemplateTitle(overlay.templateId) }}</div>
                  <div
                    v-if="getOverlaySummaryTags(overlay).length > 0"
                    class="mt-1 flex flex-wrap items-center gap-1"
                  >
                    <span
                      v-for="tag in getOverlaySummaryTags(overlay)"
                      :key="tag"
                      class="inline-flex items-center rounded-md border border-(--cs-border)/70 bg-(--cs-bg-card) px-1.5 py-0.5 text-[10px] font-mono leading-none text-(--cs-text-secondary)"
                    >
                      {{ tag }}
                    </span>
                  </div>
                </div>

                <div class="flex items-center gap-1 shrink-0 ml-auto">
                  <div class="flex items-center gap-0.5 shrink-0">
                    <button
                      data-gp-focusable
                      @click="adjustDesktopOverlayScale(overlay.id, -10)"
                      class="inline-flex h-8 w-7 items-center justify-center rounded-lg text-sm text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer"
                    >
                      -
                    </button>

                    <label class="flex items-center gap-1 h-8 px-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-card) shrink-0">
                      <input
                        data-gp-focusable
                        :value="getScaleInputValue(overlay)"
                        type="text"
                        inputmode="numeric"
                        class="w-9 bg-transparent text-right text-sm text-(--cs-text-primary) outline-none"
                        @input="setScaleInputValue(overlay.id, ($event.target as HTMLInputElement).value)"
                        @blur="commitDesktopOverlayScale(overlay.id)"
                        @keyup.enter="commitDesktopOverlayScale(overlay.id)"
                      />
                      <span class="text-xs text-(--cs-text-secondary)">%</span>
                    </label>

                    <button
                      data-gp-focusable
                      @click="adjustDesktopOverlayScale(overlay.id, 10)"
                      class="inline-flex h-8 w-7 items-center justify-center rounded-lg text-sm text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer"
                    >
                      +
                    </button>
                  </div>

                  <CsTooltip
                    :text="hasOverlayParams(overlay.templateId) ? $t('overlay.configure_window_params') : $t('overlay.no_configurable_params')"
                    position="top"
                  >
                    <button
                      data-gp-focusable
                      type="button"
                      :disabled="!hasOverlayParams(overlay.templateId)"
                      @click="openEditDesktopOverlayParamsDialog(overlay)"
                      class="inline-flex h-8 w-8 items-center justify-center rounded-lg transition-colors shrink-0 disabled:opacity-40 disabled:cursor-not-allowed cursor-pointer"
                      :class="hasCustomOverlayParams(overlay.templateId, overlay.route)
                        ? 'text-(--cs-accent-blue) hover:bg-(--cs-accent-blue)/10'
                        : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover)'"
                    >
                      <SlidersHorizontal class="h-4 w-4" />
                    </button>
                  </CsTooltip>

                  <CsTooltip :text="$t('overlay.delete_window')" position="top">
                    <button
                      data-gp-focusable
                      type="button"
                      @click="deleteDesktopOverlay(overlay.id)"
                      class="inline-flex h-8 w-8 items-center justify-center rounded-lg text-(--cs-accent-red) hover:bg-(--cs-accent-red)/10 transition-colors shrink-0 cursor-pointer"
                    >
                      <Trash2 class="h-4 w-4" />
                    </button>
                  </CsTooltip>
                </div>
              </div>
            </div>
          </div>
        </section> -->

      </div>

      <!-- Right Column: Preview & Detailed Info -->
      <div class="w-full lg:w-7/12 flex flex-col gap-6 min-h-[400px]">




        <section class="cs-card shrink-0 flex flex-col gap-4 overflow-hidden relative">
          <div class="flex items-center justify-between z-10">
            <h3 class="text-base font-semibold text-(--cs-text-primary) flex items-center gap-2">
              <Eye class="h-5 w-5 text-(--cs-accent-blue)" />
              {{ $t('overlay.preview') }}
            </h3>

            <div class="flex items-center gap-2">
              <button data-gp-focusable v-if="overlayEnabled && overlayPort > 0" @click="refreshIframe"
                class="flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 hover:bg-(--cs-bg-card-hover) hover:border-(--cs-text-secondary)/30 text-(--cs-text-primary) transition-colors shadow-sm">

                <RefreshCw class="h-3.5 w-3.5" />

                {{ $t('overlay.refresh') }}
              </button>

              <button data-gp-focusable v-if="overlayEnabled && overlayPort > 0" @click="copyActiveUrl"
                class="flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium rounded-lg border transition-colors shadow-sm"
                :class="copied
                  ? 'bg-(--cs-accent-green) text-white border-(--cs-accent-green)'
                  : 'bg-(--cs-accent-blue) text-white border-(--cs-accent-blue) hover:bg-blue-600'">

                <template v-if="copied">
                  <Check class="h-3.5 w-3.5" />

                  {{ $t('overlay.copied') }}
                </template>
                <template v-else>
                  <Copy class="h-3.5 w-3.5" />

                  {{ $t('overlay.copy_url') }}
                </template>
              </button>
            </div>
          </div>

          <div class="flex flex-col">
            <p class="px-1 pb-1 text-xs text-(--cs-text-secondary) font-medium">{{ $t('overlay.templates_title') }}:
            </p>
            <CsSelect
              v-model="activeTemplateId"
              :options="overlayTemplateOptions"
              :z-index="110"
              class="w-full"
            />
            <p class="px-1 pt-1 text-xs text-(--cs-text-secondary) leading-relaxed relative z-10">
              {{ t(getDesktopOverlayTemplate(activeTemplateId).descriptionKey) }}
            </p>
          </div>

          <div v-if="overlayEnabled && overlayPort > 0" class="flex flex-col gap-1 z-10 mt-1">
            <p class="px-1 pb-1 text-xs text-(--cs-text-secondary) font-medium">{{ $t('overlay.current_url_label', 'Browser Source URL: ') }}
            </p>


            <div
              class="bg-(--cs-bg-primary) border border-(--cs-border) rounded-lg p-2.5 flex items-center gap-2 overflow-hidden group hover:border-(--cs-accent-blue)/50 focus-within:border-(--cs-accent-blue)/50 transition-colors">
              <input data-gp-focusable v-model.lazy="editableUrl" type="text" spellcheck="false"
                class="text-sm font-mono text-(--cs-accent-blue) flex-1 bg-transparent border-none outline-none w-full" />
            </div>
          </div>

          <!-- 可复用的参数配置折叠面板（与 Browser Source URL 双向同步） -->
          <div
            v-if="hasOverlayParams(activeTemplateId)"
            class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/35 overflow-hidden z-10"
          >
            <div class="flex items-center justify-between gap-2 px-3 py-2">
              <button
                data-gp-focusable
                type="button"
                @click="showPreviewParams = !showPreviewParams"
                class="flex flex-1 items-center gap-2 text-left text-xs font-medium text-(--cs-text-primary) hover:text-(--cs-accent-blue) transition-colors cursor-pointer"
              >
                <SlidersHorizontal class="h-3.5 w-3.5 text-(--cs-accent-blue) shrink-0" />
                <span>{{ $t('overlay.preview_params_title') }}</span>
                <span
                  v-if="hasCustomOverlayParams(activeTemplateId, editableUrl)"
                  class="h-1.5 w-1.5 rounded-full bg-(--cs-accent-blue)"
                />
                <ChevronDown
                  class="h-3.5 w-3.5 ml-auto text-(--cs-text-secondary) transition-transform duration-150"
                  :class="{ 'rotate-180': showPreviewParams }"
                />
              </button>
              <button
                v-if="showPreviewParams"
                data-gp-focusable
                type="button"
                @click="resetPreviewParams"
                class="inline-flex items-center gap-1 rounded-md px-2 py-1 text-[11px] text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors cursor-pointer"
              >
                <RotateCcw class="h-3 w-3" />
                {{ $t('overlay.reset_params') }}
              </button>
            </div>
            <div
              v-if="showPreviewParams"
              class="border-t border-(--cs-border)/60 p-3"
            >
              <OverlayParamsForm
                :template-id="activeTemplateId"
                v-model="previewParams"
                compact
              />
            </div>
          </div>
          <!-- Preview Frame Area -->
          <div
            class="h-[400px] rounded-xl border border-(--cs-border) bg-black/40 overflow-hidden relative flex items-center justify-center shadow-inner">

            <!-- Checkerboard background pattern for transparency indication -->
            <div class="absolute inset-0 opacity-[0.03]"
              style="background-image: linear-gradient(45deg, #fff 25%, transparent 25%), linear-gradient(-45deg, #fff 25%, transparent 25%), linear-gradient(45deg, transparent 75%, #fff 75%), linear-gradient(-45deg, transparent 75%, #fff 75%); background-size: 20px 20px; background-position: 0 0, 0 10px, 10px -10px, -10px 0px;">
            </div>

            <template v-if="!overlayEnabled || overlayPort <= 0">
              <div class="flex flex-col items-center gap-3 text-(--cs-text-secondary) z-10">
                <Unlink class="h-12 w-12 opacity-50" />


                <p class="text-sm font-medium">{{ $t('overlay.server_off') }}</p>
                <p class="text-xs max-w-[250px] text-center opacity-70">{{ $t('overlay.server_off_hint', 'Please enable the overlay service to see the preview.') }}</p>


              </div>

            </template>
            <template v-else>
              <!-- The actual iframe preview. `key` forces re-rendering on URL or refresh. -->
              <iframe :key="editableUrl + '-' + refreshKey" :src="editableUrl" class="w-full h-full border-none z-10"
                title="Overlay Preview" sandbox="allow-scripts allow-same-origin" loading="lazy"
                style="background: transparent;"></iframe>
            </template>
          </div>

          <!-- URL Display string -->

        </section>

        <!-- Instructions -->
        <!-- <section class="cs-card flex flex-col gap-4">
          <h3 class="text-base font-semibold text-(--cs-text-primary) flex items-center gap-2">
            <BookOpen class="h-5 w-5 text-(--cs-accent-green)" />

            {{ $t('overlay.instructions_title') }}
          </h3>

          <div class="flex flex-col gap-3">
            <div class="flex items-start gap-3">
              <div
                class="flex items-center justify-center w-6 h-6 rounded-full bg-(--cs-accent-green)/10 text-(--cs-accent-green) text-xs font-bold shrink-0 mt-0.5 border border-(--cs-accent-green)/20">
                1</div>
              <p class="text-sm text-(--cs-text-secondary) leading-relaxed pt-0.5">{{ $t('obs.step1') }}</p>
            </div>
            <div class="flex items-start gap-3">
              <div
                class="flex items-center justify-center w-6 h-6 rounded-full bg-(--cs-accent-green)/10 text-(--cs-accent-green) text-xs font-bold shrink-0 mt-0.5 border border-(--cs-accent-green)/20">
                2</div>
              <p class="text-sm text-(--cs-text-secondary) leading-relaxed pt-0.5">{{ $t('obs.step2') }}</p>
            </div>
            <div class="flex items-start gap-3">
              <div
                class="flex items-center justify-center w-6 h-6 rounded-full bg-(--cs-accent-green)/10 text-(--cs-accent-green) text-xs font-bold shrink-0 mt-0.5 border border-(--cs-accent-green)/20">
                3</div>
              <p class="text-sm text-(--cs-text-secondary) leading-relaxed pt-0.5">{{ $t('obs.step3') }}</p>
            </div>
          </div>
        </section> -->

      </div>
    </div>

    <Teleport to="body">
      <Transition name="dialog">
        <div
          v-if="showCreateDesktopOverlayDialog"
          class="fixed inset-0 z-100 flex items-center justify-center"
          tabindex="-1"
          @keydown.esc="closeCreateDesktopOverlayDialog"
        >
          <div class="absolute inset-0 bg-black/50" @click="closeCreateDesktopOverlayDialog" />

          <div
            data-gp-zone="modal"
            class="cs-dialog-panel relative z-10 w-full mx-4 rounded-2xl border shadow-2xl overflow-hidden bg-(--cs-bg-card) border-(--cs-border)"
            :class="hasOverlayParams(newDesktopOverlayTemplateId) ? 'max-w-lg' : 'max-w-sm'"
            @click.stop
          >
            <div class="px-5 pt-5 pb-3 border-b border-(--cs-border)/50">
              <h3 class="text-sm font-semibold text-(--cs-text-primary)">{{ $t('overlay.create_window_dialog_title') }}</h3>
              <p class="mt-1 text-sm text-(--cs-text-secondary)">{{ $t('overlay.create_window_dialog_desc') }}</p>
            </div>

            <div
              class="p-5 flex flex-col gap-3 max-h-[65vh] overflow-y-auto"
              style="scrollbar-width: thin; scrollbar-color: var(--cs-border) transparent;"
            >
              <label class="text-xs font-medium text-(--cs-text-secondary)">{{ $t('overlay.select_window_template') }}</label>
              <CsSelect
                v-model="newDesktopOverlayTemplateId"
                :options="overlayTemplateOptions"
                :z-index="110"
                class="w-full"
              />
              <p class="text-xs leading-relaxed text-(--cs-text-secondary)">
                {{ t(getDesktopOverlayTemplate(newDesktopOverlayTemplateId).descriptionKey) }}
              </p>

              <div
                v-if="hasOverlayParams(newDesktopOverlayTemplateId)"
                class="pt-2 border-t border-(--cs-border)/60 flex flex-col gap-2.5"
              >
                <div class="flex items-center justify-between">
                  <span class="text-xs font-semibold text-(--cs-text-primary)">
                    {{ $t('overlay.configure_window_params') }}
                  </span>
                  <button
                    data-gp-focusable
                    type="button"
                    @click="resetNewDesktopOverlayParams"
                    class="inline-flex items-center gap-1 rounded-md px-2 py-1 text-[11px] text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors cursor-pointer"
                  >
                    <RotateCcw class="h-3 w-3" />
                    {{ $t('overlay.reset_params') }}
                  </button>
                </div>
                <OverlayParamsForm
                  :template-id="newDesktopOverlayTemplateId"
                  v-model="newDesktopOverlayParams"
                  compact
                />
              </div>
            </div>

            <div class="px-5 py-4 border-t border-(--cs-border)/50 flex justify-end gap-2">
              <button
                data-gp-focusable
                @click="closeCreateDesktopOverlayDialog"
                class="px-4 py-2 text-xs rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('dialog.cancel') }}
              </button>
              <button
                data-gp-focusable
                @click="confirmCreateDesktopOverlay"
                class="px-4 py-2 text-xs rounded-lg bg-(--cs-accent-blue) text-white hover:opacity-90 transition-opacity"
              >
                {{ $t('overlay.new_desktop_window') }}
              </button>
            </div>
          </div>
        </div>
      </Transition>
    </Teleport>

    <!-- 桌面浮窗独立参数配置弹窗（复用 OverlayParamsForm） -->
    <Teleport to="body">
      <Transition name="dialog">
        <div
          v-if="editingDesktopOverlay"
          class="fixed inset-0 z-100 flex items-center justify-center"
          tabindex="-1"
          @keydown.esc="closeEditDesktopOverlayParamsDialog"
        >
          <div class="absolute inset-0 bg-black/50" @click="closeEditDesktopOverlayParamsDialog" />

          <div
            data-gp-zone="modal"
            class="cs-dialog-panel relative z-10 w-full max-w-lg mx-4 rounded-2xl border shadow-2xl overflow-hidden bg-(--cs-bg-card) border-(--cs-border)"
            @click.stop
          >
            <div class="px-5 pt-5 pb-3 border-b border-(--cs-border)/50">
              <div class="flex items-center gap-2">
                <SlidersHorizontal class="h-4 w-4 text-(--cs-accent-blue)" />
                <h3 class="text-sm font-semibold text-(--cs-text-primary)">
                  {{ $t('overlay.configure_window_dialog_title') }} · {{ getTemplateTitle(editingDesktopOverlay.templateId) }}
                </h3>
              </div>
              <p class="mt-1 text-xs text-(--cs-text-secondary)">
                {{ $t('overlay.configure_window_dialog_desc') }}
              </p>
            </div>

            <div
              class="p-5 max-h-[65vh] overflow-y-auto"
              style="scrollbar-width: thin; scrollbar-color: var(--cs-border) transparent;"
            >
              <OverlayParamsForm
                :template-id="editingDesktopOverlay.templateId"
                v-model="editingDesktopOverlayParams"
              />
            </div>

            <div class="px-5 py-4 border-t border-(--cs-border)/50 flex items-center justify-between gap-2">
              <button
                data-gp-focusable
                type="button"
                @click="resetEditingDesktopOverlayParams"
                class="inline-flex items-center gap-1.5 px-3 py-2 text-xs rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors cursor-pointer"
              >
                <RotateCcw class="h-3.5 w-3.5" />
                {{ $t('overlay.reset_params') }}
              </button>

              <div class="flex items-center gap-2">
                <button
                  data-gp-focusable
                  type="button"
                  @click="closeEditDesktopOverlayParamsDialog"
                  class="px-4 py-2 text-xs rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors cursor-pointer"
                >
                  {{ $t('dialog.cancel') }}
                </button>
                <button
                  data-gp-focusable
                  type="button"
                  @click="confirmEditDesktopOverlayParams"
                  class="px-4 py-2 text-xs font-medium rounded-lg bg-(--cs-accent-blue) text-white hover:opacity-90 transition-opacity cursor-pointer"
                >
                  {{ $t('overlay.apply_params') }}
                </button>
              </div>
            </div>
          </div>
        </div>
      </Transition>
    </Teleport>
  </div>
</template>

<script setup lang="ts">
import { inject, onMounted, onUnmounted, reactive, ref, watch, computed } from 'vue'
import { Eye, RefreshCw, Check, Copy, Unlink, BookOpen, ExternalLink, Layers2, Plus, Trash2, Lock, Move, SlidersHorizontal, RotateCcw, ChevronDown } from 'lucide-vue-next'
import CsSelect from '../components/CsSelect.vue'
import CsTooltip from '../components/CsTooltip.vue'
import OverlayParamsForm from '../components/OverlayParamsForm.vue'
import SquishSwitch from '../components/SquishSwitch.vue'
import { useI18n } from 'vue-i18n'
import { APP_CONFIG } from '../config'
import { useOverlay } from '../utils/overlayManager'
import { getDesktopOverlayTemplate, getDesktopOverlayTemplates } from '../utils/overlayTemplates'
import {
  buildOverlayRouteWithParams,
  getDefaultOverlayParams,
  getOverlayParamSummaryTags,
  hasCustomOverlayParams,
  hasOverlayParams,
  parseOverlayParamsFromRoute,
  type OverlayParamValues,
} from '../utils/overlayParamSchemas'
import type { DesktopOverlayRecord, DesktopOverlayTemplateId } from '../types/desktopOverlay'
import type { BackendMessage } from '../types/ipc'

const { t } = useI18n()
const toast = inject<{ show: (msg: string, type?: string, dur?: number) => void } | null>('toast', null)
const { overlayEnabled, overlayPort, setOverlayEnabled, requestOverlayInfo } = useOverlay()

const copied = ref(false)
const activeTemplateId = ref<DesktopOverlayTemplateId>('gamepad')
const refreshKey = ref(0)
const desktopOverlays = ref<DesktopOverlayRecord[]>([])
const desktopOverlayEditMode = ref(false)
const showCreateDesktopOverlayDialog = ref(false)
const newDesktopOverlayTemplateId = ref<DesktopOverlayTemplateId>('gamepad')
const newDesktopOverlayParams = ref<OverlayParamValues>({})
const editingDesktopOverlay = ref<DesktopOverlayRecord | null>(null)
const editingDesktopOverlayParams = ref<OverlayParamValues>({})
const showPreviewParams = ref(false)
const previewParams = ref<OverlayParamValues>({})
const scaleInputs = reactive<Record<string, string>>({})

const localPort = ref(overlayPort.value || 24560)
const isPortValid = ref(true)
const overlayTemplates = getDesktopOverlayTemplates()

const overlayTemplateOptions = computed(() => {
  return overlayTemplates.map(template => ({
    label: getTemplateTitle(template.id),
    value: template.id
  }))
})

watch(overlayPort, (newVal) => {
  if (newVal > 0) {
    localPort.value = newVal
  }
}, { immediate: true })

function handlePortBlur() {
  if (localPort.value >= 1024 && localPort.value <= 65535) {
    isPortValid.value = true
    if (localPort.value !== overlayPort.value) {
      setOverlayEnabled(overlayEnabled.value, localPort.value)
    }
  } else {
    isPortValid.value = false
  }
}


const editableUrl = ref('')
let syncingPreviewUrl = false

function buildPreviewUrl(templateId: DesktopOverlayTemplateId, params: OverlayParamValues) {
  if (overlayPort.value <= 0) return ''
  const route = buildOverlayRouteWithParams(templateId, params)
  return `http://localhost:${overlayPort.value}/${route}`
}

watch(activeTemplateId, (templateId) => {
  syncingPreviewUrl = true
  previewParams.value = getDefaultOverlayParams(templateId)
  editableUrl.value = buildPreviewUrl(templateId, previewParams.value)
  syncingPreviewUrl = false
}, { immediate: true })

watch(overlayPort, () => {
  syncingPreviewUrl = true
  editableUrl.value = buildPreviewUrl(activeTemplateId.value, previewParams.value)
  syncingPreviewUrl = false
})

watch(previewParams, (nextParams) => {
  if (syncingPreviewUrl) return
  syncingPreviewUrl = true
  editableUrl.value = buildPreviewUrl(activeTemplateId.value, nextParams)
  syncingPreviewUrl = false
}, { deep: true })

watch(editableUrl, (nextUrl) => {
  if (syncingPreviewUrl) return
  if (!hasOverlayParams(activeTemplateId.value)) return
  syncingPreviewUrl = true
  previewParams.value = parseOverlayParamsFromRoute(activeTemplateId.value, nextUrl)
  syncingPreviewUrl = false
})

function resetPreviewParams() {
  previewParams.value = getDefaultOverlayParams(activeTemplateId.value)
}

function copyActiveUrl() {
  if (!editableUrl.value) return

  navigator.clipboard.writeText(editableUrl.value).then(() => {
    copied.value = true
    setTimeout(() => { copied.value = false }, 2000)
  })
}

function refreshIframe() {
  refreshKey.value++
}

function openOverlayDocs() {
  const url = APP_CONFIG.official.overlayDocsUrl
  const webview = (window as any).chrome?.webview
  if (webview) {
    webview.postMessage(JSON.stringify({ type: 'open_url', url }))
  } else {
    window.open(url, '_blank', 'noopener,noreferrer')
  }
}

function postDesktopOverlayMessage(payload: Record<string, unknown>) {
  const webview = (window as any).chrome?.webview
  if (!webview) return
  webview.postMessage(JSON.stringify(payload))
}

function requestDesktopOverlays() {
  postDesktopOverlayMessage({ type: 'list_desktop_overlays' })
}

function toggleDesktopOverlayEditMode() {
  postDesktopOverlayMessage({
    type: 'set_desktop_overlay_edit_mode',
    editing: !desktopOverlayEditMode.value
  })
}

function createDesktopOverlay(templateId: DesktopOverlayTemplateId, route?: string) {
  const payload: Record<string, unknown> = { type: 'create_desktop_overlay', templateId }
  if (route) {
    payload.route = route
  }
  postDesktopOverlayMessage(payload)
  requestOverlayInfo()
}

let suppressCreateTemplateReset = false

watch(newDesktopOverlayTemplateId, (templateId) => {
  if (suppressCreateTemplateReset) return
  newDesktopOverlayParams.value = getDefaultOverlayParams(templateId)
})

function openCreateDesktopOverlayDialog() {
  suppressCreateTemplateReset = true
  newDesktopOverlayTemplateId.value = activeTemplateId.value
  newDesktopOverlayParams.value = parseOverlayParamsFromRoute(activeTemplateId.value, editableUrl.value)
  suppressCreateTemplateReset = false
  showCreateDesktopOverlayDialog.value = true
}

function closeCreateDesktopOverlayDialog() {
  showCreateDesktopOverlayDialog.value = false
}

function resetNewDesktopOverlayParams() {
  newDesktopOverlayParams.value = getDefaultOverlayParams(newDesktopOverlayTemplateId.value)
}

function confirmCreateDesktopOverlay() {
  const route = buildOverlayRouteWithParams(newDesktopOverlayTemplateId.value, newDesktopOverlayParams.value)
  createDesktopOverlay(newDesktopOverlayTemplateId.value, route)
  closeCreateDesktopOverlayDialog()
}

function openEditDesktopOverlayParamsDialog(overlay: DesktopOverlayRecord) {
  if (!hasOverlayParams(overlay.templateId)) return
  editingDesktopOverlay.value = overlay
  editingDesktopOverlayParams.value = parseOverlayParamsFromRoute(overlay.templateId, overlay.route)
}

function closeEditDesktopOverlayParamsDialog() {
  editingDesktopOverlay.value = null
}

function resetEditingDesktopOverlayParams() {
  if (!editingDesktopOverlay.value) return
  editingDesktopOverlayParams.value = getDefaultOverlayParams(editingDesktopOverlay.value.templateId)
}

function confirmEditDesktopOverlayParams() {
  if (!editingDesktopOverlay.value) return
  const route = buildOverlayRouteWithParams(
    editingDesktopOverlay.value.templateId,
    editingDesktopOverlayParams.value,
  )
  postDesktopOverlayMessage({
    type: 'update_desktop_overlay',
    id: editingDesktopOverlay.value.id,
    route,
  })
  toast?.show(t('overlay.params_applied'), 'success', 2000)
}

function deleteDesktopOverlay(id: string) {
  if (editingDesktopOverlay.value?.id === id) {
    editingDesktopOverlay.value = null
  }
  postDesktopOverlayMessage({ type: 'delete_desktop_overlay', id })
  requestOverlayInfo()
}

function getTemplateTitle(templateId: DesktopOverlayTemplateId) {
  return t(getDesktopOverlayTemplate(templateId).titleKey)
}

function getOverlaySummaryTags(overlay: DesktopOverlayRecord) {
  return getOverlayParamSummaryTags(overlay.templateId, overlay.route, t)
}

function clampScalePercent(percent: number) {
  return Math.min(200, Math.max(10, Math.round(percent)))
}

function getOverlayEffectiveDefaultWidth(overlay: DesktopOverlayRecord) {
  const template = getDesktopOverlayTemplate(overlay.templateId)
  if (overlay.templateId === 'sticks') {
    const parsed = parseOverlayParamsFromRoute('sticks', overlay.route)
    if (parsed.stickMode === 'left' || parsed.stickMode === 'right') {
      return template.defaultHeight
    }
  }
  return template.defaultWidth
}

function getOverlayScalePercent(overlay: DesktopOverlayRecord) {
  const defaultWidth = getOverlayEffectiveDefaultWidth(overlay)
  return clampScalePercent((overlay.width / defaultWidth) * 100)
}

function applyDesktopOverlayScale(id: string, scale: number) {
  postDesktopOverlayMessage({ type: 'desktop_overlay_apply_scale', id, scale })
}

function getScaleInputValue(overlay: DesktopOverlayRecord) {
  return scaleInputs[overlay.id] ?? String(getOverlayScalePercent(overlay))
}

function setScaleInputValue(id: string, value: string) {
  const digitsOnly = value.replace(/[^\d]/g, '').slice(0, 3)
  scaleInputs[id] = digitsOnly
}

function commitDesktopOverlayScale(id: string) {
  const overlay = desktopOverlays.value.find(item => item.id === id)
  if (!overlay) return

  const fallbackPercent = getOverlayScalePercent(overlay)
  const parsedPercent = Number.parseInt(scaleInputs[id] ?? '', 10)
  const nextPercent = clampScalePercent(Number.isFinite(parsedPercent) ? parsedPercent : fallbackPercent)

  scaleInputs[id] = String(nextPercent)
  applyDesktopOverlayScale(id, nextPercent / 100)
}

function adjustDesktopOverlayScale(id: string, deltaPercent: number) {
  const overlay = desktopOverlays.value.find(item => item.id === id)
  if (!overlay) return

  const currentPercent = Number.parseInt(scaleInputs[id] ?? '', 10)
  const fallbackPercent = getOverlayScalePercent(overlay)
  const nextPercent = clampScalePercent((Number.isFinite(currentPercent) ? currentPercent : fallbackPercent) + deltaPercent)

  scaleInputs[id] = String(nextPercent)
  applyDesktopOverlayScale(id, nextPercent / 100)
}

function applyDesktopOverlayMessage(data: BackendMessage | Record<string, unknown>) {
  if (data.type === 'desktop_overlay_list' || data.type === 'desktop_overlay_state_changed') {
    desktopOverlays.value = Array.isArray(data.items) ? (data.items as DesktopOverlayRecord[]) : []
    if ('editMode' in data) {
      desktopOverlayEditMode.value = Boolean(data.editMode)
    }

    const nextInputs: Record<string, string> = {}
    for (const overlay of desktopOverlays.value) {
      nextInputs[overlay.id] = String(getOverlayScalePercent(overlay))
    }

    for (const key of Object.keys(scaleInputs)) {
      if (!(key in nextInputs)) {
        delete scaleInputs[key]
      }
    }

    Object.assign(scaleInputs, nextInputs)
  }
}

function handleWindowMessage(event: MessageEvent) {
  let data = event.data
  if (typeof data === 'string') {
    try {
      data = JSON.parse(data)
    } catch {
      return
    }
  }
  if (!data || typeof data !== 'object' || !('type' in data)) return
  applyDesktopOverlayMessage(data as BackendMessage)
}

onMounted(() => {
  const webview = (window as any).chrome?.webview
  if (!webview) return
  webview.addEventListener('message', handleWindowMessage)
  requestDesktopOverlays()
})

onUnmounted(() => {
  const webview = (window as any).chrome?.webview
  webview?.removeEventListener?.('message', handleWindowMessage)
})
</script>

<style scoped>
.dialog-enter-active {
  transition: opacity 0.2s ease;
}

.dialog-leave-active {
  transition: opacity 0.15s ease;
}

.dialog-enter-from,
.dialog-leave-to {
  opacity: 0;
}

.dialog-enter-active .cs-dialog-panel {
  transition: transform 0.2s ease, opacity 0.2s ease;
}

.dialog-leave-active .cs-dialog-panel {
  transition: transform 0.15s ease, opacity 0.15s ease;
}

.dialog-enter-from .cs-dialog-panel {
  transform: scale(0.96) translateY(-6px);
  opacity: 0;
}

.dialog-leave-to .cs-dialog-panel {
  transform: scale(0.98) translateY(-2px);
  opacity: 0;
}
</style>
