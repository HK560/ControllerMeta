<template>
  <div class="h-full flex flex-col gap-4 overflow-y-auto xl:overflow-hidden">
    <input ref="curveTransferInputRef" type="file" :accept="curveTransferFileAccept" class="hidden"
      @change="handleCurveTransferImportChange" />

    <header class="cs-card flex flex-wrap items-center justify-between gap-4 p-4 shrink-0">
      <div class="flex min-w-0 items-center gap-4">
        <PenTool class="h-7 w-7 text-(--cs-accent-blue) shrink-0 ml-1" />
        <div class="min-w-0">
          <h1 class="text-base font-bold tracking-tight text-(--cs-text-primary)">
            {{ $t('curve_tool.title') }}
          </h1>
          <p class="mt-1 text-xs text-(--cs-text-secondary)">
            {{ $t('curve_tool.subtitle') }}
          </p>
        </div>
      </div>

      <div class="flex flex-wrap items-center gap-2">
        <button data-gp-focusable @click="openCreateCurveDialog"
          class="px-3 py-2 rounded-xl bg-(--cs-accent-blue) shadow-lg shadow-blue-900/20 text-white text-xs font-bold uppercase tracking-wider hover:opacity-90 transition-opacity flex items-center gap-2 cursor-pointer">
          <Plus class="h-3.5 w-3.5" />
          {{ $t('curve_tool.new_curve') }}
        </button>
        <button data-gp-focusable @click="openImportCurveToCanvasDialog"
          class="px-3 py-2 rounded-xl border border-(--cs-border) text-(--cs-text-primary) bg-(--cs-bg-primary)/60 hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider flex items-center gap-2 cursor-pointer">
          <Import class="h-3.5 w-3.5" />
          {{ $t('curve_tool.import_to_canvas') }}
        </button>
        <!-- <button
          data-gp-focusable
          @click="openConvertDialog"
          :disabled="!selectedCurve || selectedCurve.kind !== 'bezier'"
          class="px-3 py-2 rounded-xl border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
        >
          {{ $t('curve_tool.convert_to_polyline') }}
        </button>
        <button
          data-gp-focusable
          @click="openCompensationDialog"
          :disabled="curves.length < 2"
          class="px-3 py-2 rounded-xl border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
        >
          {{ $t('curve_tool.generate_compensation') }}
        </button> -->
        <button data-gp-focusable @click="openLibraryManager"
          class="px-3 py-2 rounded-xl border border-(--cs-border) text-(--cs-text-primary) bg-(--cs-bg-primary)/60 hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider flex items-center gap-2 cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
          <FolderOpen class="h-3.5 w-3.5" />
          {{ $t('curve_tool.library_title') }}
        </button>
        <!-- <button
          data-gp-focusable
          @click="exportSelectedCurve"
          :disabled="!selectedCurve"
          class="px-3 py-2 rounded-xl border border-(--cs-border) text-(--cs-text-primary) bg-(--cs-bg-primary)/60 hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider flex items-center gap-2 cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
        >
          <Download class="h-3.5 w-3.5" />
          {{ $t('curve_tool.export_json') }}
        </button> -->
      </div>
    </header>

    <div
      class="flex-1 grid grid-cols-1 md:grid-cols-[minmax(0,1fr)_248px] xl:grid-cols-[minmax(0,1fr)_236px_304px] 2xl:grid-cols-[minmax(0,1fr)_248px_320px] gap-3 xl:min-h-0 xl:overflow-hidden">
      <section class="cs-card min-h-[520px] md:col-span-1 xl:min-h-0 xl:h-full flex flex-col gap-3 overflow-hidden">
        <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-2 shrink-0">
          <div class="min-w-0">
            <div class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary) truncate">
              {{ $t('curve_tool.chart_title') }}
            </div>
            <div class="text-xs text-(--cs-text-secondary) truncate">
              {{ $t('curve_tool.chart_hint') }}
            </div>
          </div>
          <div class="flex items-center gap-2 text-[10px] text-(--cs-text-secondary) whitespace-nowrap shrink-0">
            <span>{{ $t('curve_tool.current_curve_hint') }}</span>
          </div>
        </div>

        <div class="min-h-0 flex-1 flex items-center justify-center xl:items-stretch">
          <div ref="chartTooltipContainerRef"
            class="relative mx-auto w-full max-w-[560px] aspect-square xl:h-full xl:w-auto xl:max-w-none flex-1">
            <div class="absolute top-0 right-8 z-10 px-3 py-1.5 text-[11px] text-(--cs-text-secondary)">
              <template v-if="hoverPoint">
                X {{ hoverPoint.x.toFixed(2) }} / Y {{ hoverPoint.y.toFixed(2) }}
              </template>
              <template v-else>
                {{ $t('curve_tool.hover_empty') }}
              </template>
            </div>
            <div v-if="hoveredPolylinePoint && hoveredPolylineTooltipAnchor"
              class="absolute pointer-events-none z-20 bg-(--cs-bg-card) border border-(--cs-border) px-2 py-1.5 rounded-lg shadow-lg backdrop-blur-md cs-mono text-[10px] text-(--cs-text-primary) whitespace-nowrap"
              :style="{
                left: `${hoveredPolylineTooltipAnchor.x}px`,
                top: `${hoveredPolylineTooltipAnchor.y}px`,
                transform: 'translate(-50%, -100%)',
                marginTop: '-10px',
              }">
              <div class="flex flex-col gap-1 leading-tight">
                <span class="text-[9px] font-bold uppercase tracking-[0.18em] text-(--cs-text-secondary)">
                  {{ $t('curve_tool.hover_point_title', { index: hoveredPolylinePoint.index + 1 }) }}
                </span>
                <span>{{ $t('curve_tool.axis_x') }}: {{ hoveredPolylinePoint.point.x.toFixed(2) }}</span>
                <span>{{ $t('curve_tool.axis_y') }}: {{ hoveredPolylinePoint.point.y.toFixed(2) }}</span>
              </div>
            </div>
            <svg ref="svgRef"
              class="h-full w-full rounded-[28px] border border-(--cs-border) bg-[radial-gradient(circle_at_top,rgba(79,140,255,0.08),transparent_40%),linear-gradient(180deg,rgba(79,140,255,0.04),transparent_45%),var(--cs-bg-primary)] cursor-crosshair shadow-[inset_0_1px_0_rgba(255,255,255,0.04)]"
              viewBox="0 0 100 100" preserveAspectRatio="xMidYMid meet" @pointermove="handleSvgPointerMove"
              @pointerleave="handleSvgPointerLeave">
              <defs>
                <pattern id="curve-grid" :width="chartGridStep" :height="chartGridStep" patternUnits="userSpaceOnUse">
                  <path :d="`M ${chartGridStep} 0 L 0 0 0 ${chartGridStep}`" fill="none" stroke="var(--cs-grid-line)"
                    stroke-width="0.35" />
                </pattern>
              </defs>

              <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize" :height="chartPlotSize" rx="2"
                fill="url(#curve-grid)" />

              <g v-if="hoverPoint" pointer-events="none">
                <line :x1="svgX(hoverPoint.x)" :x2="svgX(hoverPoint.x)" :y1="chartPadding.top" :y2="chartBottom"
                  stroke="var(--cs-accent-blue)" stroke-width="0.3" stroke-dasharray="1.5 1.5" opacity="0.65" />
                <line :x1="chartPadding.left" :x2="chartRight" :y1="svgY(hoverPoint.y)" :y2="svgY(hoverPoint.y)"
                  stroke="var(--cs-accent-blue)" stroke-width="0.3" stroke-dasharray="1.5 1.5" opacity="0.65" />
              </g>

              <g>
                <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize" :height="chartPlotSize"
                  fill="none" stroke="var(--cs-border)" stroke-width="0.35" opacity="0.55" />
                <line :x1="chartPadding.left" :y1="chartBottom" :x2="chartRight" :y2="chartBottom"
                  stroke="var(--cs-border)" stroke-width="0.6" />
                <line :x1="chartPadding.left" :y1="chartPadding.top" :x2="chartPadding.left" :y2="chartBottom"
                  stroke="var(--cs-border)" stroke-width="0.6" />
              </g>

              <g v-for="tick in gridTicks" :key="`tick-${tick}`" class="pointer-events-none">
                <text :x="svgX(tick)" :y="chartBottom + 3.1" font-size="2.3" fill="var(--cs-text-secondary)"
                  :text-anchor="tick === 0 ? 'start' : tick === 100 ? 'end' : 'middle'">
                  {{ tick }}
                </text>
                <text :x="chartPadding.left - 1.4" :y="svgY(tick)" font-size="2.3" fill="var(--cs-text-secondary)"
                  text-anchor="end" dominant-baseline="middle">
                  {{ tick }}
                </text>
              </g>

              <g v-for="curve in visibleCurves" :key="curve.id">
                <path :d="curvePath(curve)" fill="none" :stroke="curve.color"
                  :stroke-width="selectedCurve?.id === curve.id ? 1.3 : 0.9" stroke-linecap="round"
                  stroke-linejoin="round" :opacity="selectedCurve?.id === curve.id ? 1 : 0.72" />

                <g v-if="curve.kind === 'polyline' && curve.points?.length">
                  <circle v-for="(point, pointIndex) in curve.points" :key="`${curve.id}-point-${pointIndex}`"
                    :cx="svgX(point.x)" :cy="svgY(point.y)"
                    :r="selectedCurve?.id === curve.id && (pointIndex === 0 || pointIndex === curve.points.length - 1) ? 1.95 : selectedCurve?.id === curve.id && isEditablePolylinePoint(pointIndex, curve.points.length) ? 1.5 : 0.95"
                    :fill="curve.color" :stroke="selectedCurve?.id === curve.id ? 'white' : curve.color"
                    :stroke-width="selectedCurve?.id === curve.id ? 0.4 : 0"
                    :class="selectedCurve?.id === curve.id && canDragPolylinePoint(curve, pointIndex) ? 'cursor-grab' : ''"
                    @pointerdown="startPolylineDrag(pointIndex, $event)" />
                </g>

                <g v-if="curve.kind === 'bezier' && curve.bezier && selectedCurve?.id === curve.id">
                  <line :x1="svgX(0)" :y1="svgY(0)" :x2="svgX(curve.bezier.p1.x)" :y2="svgY(curve.bezier.p1.y)"
                    :stroke="curve.color" stroke-width="0.45" stroke-dasharray="1.8 1.2" opacity="0.75" />
                  <line :x1="svgX(curve.bezier.p2.x)" :y1="svgY(curve.bezier.p2.y)" :x2="svgX(100)" :y2="svgY(100)"
                    :stroke="curve.color" stroke-width="0.45" stroke-dasharray="1.8 1.2" opacity="0.75" />
                  <circle :cx="svgX(curve.bezier.p1.x)" :cy="svgY(curve.bezier.p1.y)" r="1.8" fill="white"
                    :stroke="curve.color" stroke-width="0.8" class="cursor-grab"
                    @pointerdown="startBezierDrag('p1', $event)" />
                  <circle :cx="svgX(curve.bezier.p2.x)" :cy="svgY(curve.bezier.p2.y)" r="1.8" fill="white"
                    :stroke="curve.color" stroke-width="0.8" class="cursor-grab"
                    @pointerdown="startBezierDrag('p2', $event)" />
                  <circle :cx="svgX(0)" :cy="svgY(0)" r="1.05" :fill="curve.color" />
                  <circle :cx="svgX(100)" :cy="svgY(100)" r="1.05" :fill="curve.color" />
                </g>
              </g>
              <text :x="chartRight - 2" y="97.4" font-size="2.6" fill="var(--cs-text-secondary)" text-anchor="end">
                {{ $t('curve_tool.axis_x') }}
              </text>
              <text :x="chartPadding.left + 0.8" :y="chartPadding.top + 2.8" font-size="2.6"
                fill="var(--cs-text-secondary)">
                {{ $t('curve_tool.axis_y') }}
              </text>
            </svg>
          </div>
        </div>
      </section>


      <aside class="md:col-span-1 xl:col-start-2 flex flex-col gap-3 xl:min-h-0 xl:overflow-hidden">
        <section class="cs-card flex-1 min-h-0 overflow-hidden flex flex-col">
          <div class="flex items-center justify-between gap-3 mb-2.5 shrink-0">
            <div>
              <div class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary)">
                {{ $t('curve_tool.layers_title') }}
              </div>
            </div>
            <div class="text-xs text-(--cs-text-secondary) cs-mono">{{ curves.length }}</div>
          </div>

          <div class="flex-1 min-h-0 overflow-y-auto space-y-2 pr-1">
            <button v-for="curve in curves" :key="curve.id" data-gp-focusable @click="selectedCurveId = curve.id"
              class="relative w-full rounded-xl border p-2.5 text-left transition-colors cursor-pointer bg-(--cs-bg-primary)/50"
              :class="selectedCurveId === curve.id
                ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue)/8'
                : 'border-(--cs-border) hover:bg-(--cs-bg-card-hover)'">
              <div class="flex items-start gap-2.5">
                <span class="w-3 h-3 rounded-full mt-1 shrink-0" :style="{ backgroundColor: curve.color }"></span>
                <div class="min-w-0 flex-1">
                  <CsTooltip :text="curve.name" position="top" class="max-w-full w-full flex min-w-0">
                    <div class="font-semibold text-[12px] text-(--cs-text-primary) truncate flex-1">{{ curve.name }}
                    </div>
                  </CsTooltip>
                  <div class="text-[10px] text-(--cs-text-secondary) uppercase tracking-wider flex items-center gap-2">
                    <span>{{ curveKindLabel(curve.kind) }}</span>
                    <span v-if="curve.kind === 'polyline'">{{ curve.points?.length ?? 0 }} {{
                      $t('curve_tool.points_short')
                    }}</span>
                  </div>
                </div>
                <div class="flex items-center gap-1 shrink-0 mt-0.5">
                  <button data-gp-focusable @click.stop="toggleCurveVisibility(curve.id)"
                    class="w-5 h-5 rounded-lg border border-(--cs-border) hover:bg-(--cs-bg-primary) transition-colors flex items-center justify-center cursor-pointer">
                    <Eye v-if="curve.visible" class="h-3 w-3" />
                    <EyeOff v-else class="h-3 w-3 text-(--cs-text-secondary)" />
                  </button>
                  <button data-gp-focusable @click.stop="removeCurve(curve.id)"
                    class="w-5 h-5 rounded-lg border border-(--cs-border) hover:bg-(--cs-accent-red)/10 hover:text-(--cs-accent-red) transition-colors flex items-center justify-center cursor-pointer">
                    <Trash2 class="h-3 w-3" />
                  </button>
                </div>
              </div>
            </button>

            <div v-if="curves.length === 0"
              class="h-full flex items-center justify-center text-sm text-(--cs-text-secondary)">
              {{ $t('curve_tool.no_layers') }}
            </div>
          </div>
        </section>
      </aside>

      <section class="cs-card shrink-0 relative md:col-span-2 xl:hidden">
        <div class="flex items-center justify-between gap-3 mb-3">
          <div>
            <div class="text-sm font-bold uppercase tracking-wider text-(--cs-text-secondary)">
              {{ $t('curve_tool.properties_title') }}
            </div>
            <div class="text-xs text-(--cs-text-secondary)">
              {{ selectedCurve ? $t('curve_tool.properties_hint') : $t('curve_tool.no_curve_selected') }}
            </div>
          </div>
          <div class="text-[11px] text-(--cs-text-secondary) cs-mono">{{ selectedCurvePointCount ?? '--' }}</div>
        </div>

        <div v-if="selectedCurve" class="grid grid-cols-1 md:grid-cols-2 gap-3 md:items-start">
          <div class="min-w-0 space-y-3">
            <div class="grid grid-cols-1 lg:grid-cols-[minmax(0,1fr)_104px_88px] gap-3 items-end">
              <div>
                <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                  {{ $t('curve_tool.name_label') }}
                </label>
                <input v-model="selectedCurve.name" @change="touchSelectedCurve" type="text"
                  class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
              </div>
              <div>
                <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                  {{ $t('curve_tool.points_count') }}
                </label>
                <div
                  class="h-[42px] px-3 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) flex items-center text-sm text-(--cs-text-primary)">
                  {{ selectedCurvePointCount ?? $t('curve_tool.not_applicable') }}
                </div>
              </div>
              <div>
                <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                  {{ $t('curve_tool.color') }}
                </label>
                <label
                  class="h-[42px] px-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) flex items-center gap-2 cursor-pointer">
                  <span class="h-5 w-5 rounded-md border border-white/15 shrink-0"
                    :style="{ backgroundColor: selectedCurve.color }"></span>
                  <input :value="selectedCurve.color" type="color"
                    class="h-8 w-full cursor-pointer border-0 bg-transparent p-0"
                    @input="setSelectedCurveColor(($event.target as HTMLInputElement).value)" />
                </label>
              </div>
            </div>

            <div v-if="selectedCurveHasPointList" class="space-y-3">
              <div class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary)">
                {{ $t('curve_tool.point_table_title') }}
              </div>
              <div
                class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/40 p-3 flex items-center justify-between gap-3">
                <div class="min-w-0">
                  <div class="text-sm text-(--cs-text-primary)">{{ selectedCurvePointCount }} {{
                    $t('curve_tool.points_short')
                  }}</div>
                </div>
                <div class="flex flex-wrap items-center justify-end gap-2 shrink-0">
                  <button v-if="selectedCurve.kind === 'polyline'" data-gp-focusable type="button"
                    :disabled="!canRemoveSelectedPolylinePoint" @click="removeSelectedPolylinePoint"
                    class="px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                    {{ $t('curve_tool.remove_point') }}
                  </button>
                  <button v-if="selectedCurve.kind === 'polyline'" data-gp-focusable type="button"
                    :disabled="!canAddSelectedPolylinePoint" @click="addSelectedPolylinePoint"
                    class="px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                    {{ $t('curve_tool.add_point') }}
                  </button>
                  <button data-gp-focusable type="button" @click="openPointEditor"
                    class="px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer">
                    {{ $t('curve_tool.open_point_editor') }}
                  </button>
                </div>
              </div>
            </div>
          </div>

          <div class="space-y-3">
            <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3.5 flex flex-col gap-3">
              <div class="text-[11px] font-bold uppercase tracking-[0.18em] text-(--cs-text-secondary)">
                {{ $t('curve_tool.deadzone_title') }}
              </div>

              <template v-if="selectedCurve.kind === 'polyline'">
                <fieldset :disabled="isSelectedPolylineBezierBound" class="space-y-3"
                  :class="isSelectedPolylineBezierBound ? 'opacity-60' : ''">
                  <div class="grid grid-cols-1 gap-3">
                    <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/55 p-3 space-y-2.5">
                      <div class="flex items-center justify-between gap-3">
                        <label class="text-xs font-semibold text-(--cs-text-secondary)">
                          {{ $t('curve_tool.deadzone_x') }}
                        </label>
                        <span class="text-xs cs-mono text-(--cs-text-primary)">{{
                          selectedCurve.innerDeadzone.toFixed(1) }}</span>
                      </div>
                      <div class="flex items-center gap-2">
                        <button data-gp-focusable type="button"
                          @click="adjustSelectedDeadzoneValue('inner', -deadzoneStep)"
                          class="h-10 w-10 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                          <Minus class="h-4 w-4" />
                        </button>
                        <input :value="selectedCurve.innerDeadzone" type="range" min="-100" max="100" step="0.1"
                          class="flex-1 accent-(--cs-accent-blue)"
                          @input="setSelectedDeadzoneValue('inner', Number(($event.target as HTMLInputElement).value))" />
                        <button data-gp-focusable type="button"
                          @click="adjustSelectedDeadzoneValue('inner', deadzoneStep)"
                          class="h-10 w-10 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                          <Plus class="h-4 w-4" />
                        </button>
                      </div>
                      <input :value="selectedCurve.innerDeadzone" type="number" min="-100" max="100" step="0.1"
                        class="w-full px-3 py-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-sm text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors"
                        @input="setSelectedDeadzoneValue('inner', Number(($event.target as HTMLInputElement).value))"
                        @change="normalizeSelectedDeadzone" />
                    </div>

                    <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/55 p-3 space-y-2.5">
                      <div class="flex items-center justify-between gap-3">
                        <label class="text-xs font-semibold text-(--cs-text-secondary)">
                          {{ $t('curve_tool.deadzone_y_comp') }}
                        </label>
                        <span class="text-xs cs-mono text-(--cs-text-primary)">{{
                          selectedCurve.outerDeadzone.toFixed(1) }}</span>
                      </div>
                      <div class="flex items-center gap-2">
                        <button data-gp-focusable type="button"
                          @click="adjustSelectedDeadzoneValue('outer', -deadzoneStep)"
                          class="h-10 w-10 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                          <Minus class="h-4 w-4" />
                        </button>
                        <input :value="selectedCurve.outerDeadzone" type="range" min="-100" max="100" step="0.1"
                          class="flex-1 accent-(--cs-accent-blue)"
                          @input="setSelectedDeadzoneValue('outer', Number(($event.target as HTMLInputElement).value))" />
                        <button data-gp-focusable type="button"
                          @click="adjustSelectedDeadzoneValue('outer', deadzoneStep)"
                          class="h-10 w-10 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                          <Plus class="h-4 w-4" />
                        </button>
                      </div>
                      <input :value="selectedCurve.outerDeadzone" type="number" min="-100" max="100" step="0.1"
                        class="w-full px-3 py-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-sm text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors"
                        @input="setSelectedDeadzoneValue('outer', Number(($event.target as HTMLInputElement).value))"
                        @change="normalizeSelectedDeadzone" />
                    </div>
                  </div>

                  <label
                    class="flex items-center gap-3 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-sm cursor-pointer">
                    <CsCheckbox :model-value="selectedCurve.deadzoneAdjustMode === 'compress'"
                      @change="toggleSelectedDeadzoneMode" color="blue" :disabled="isSelectedPolylineBezierBound" />
                    <span class="ml-1">{{ $t('curve_tool.auto_compress') }}</span>
                  </label>

                  <div class="flex flex-wrap items-center gap-2">
                    <button data-gp-focusable @click="resetDeadzone"
                      class="px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer">
                      {{ $t('curve_tool.reset_deadzone') }}
                    </button>
                  </div>
                </fieldset>

                <div v-if="isSelectedPolylineBezierBound" class="text-xs text-(--cs-text-secondary) leading-relaxed">
                  {{ $t('curve_tool.bind_bezier_deadzone_hint') }}
                </div>
              </template>

              <div v-else class="text-sm text-(--cs-text-secondary) leading-relaxed">
                {{ $t('curve_tool.deadzone_bezier_hint') }}
              </div>
            </div>

            <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/70 p-3.5 flex flex-col gap-3">
              <div class="text-[11px] font-bold uppercase tracking-[0.18em] text-(--cs-text-secondary)">
                {{ $t('curve_tool.actions_title') }}
              </div>
              <template v-if="selectedCurve.kind === 'polyline'">
                <div v-if="isSelectedPolylineBezierBound && selectedCurveBindingBezier"
                  class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/35 p-3 flex flex-col gap-3">
                  <div>
                    <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ $t('curve_tool.bound_bezier_label') }}
                    </div>
                    <div class="mt-2 flex items-center gap-2 text-sm text-(--cs-text-primary)">
                      <span class="h-3.5 w-3.5 rounded-full border border-white/15 shrink-0"
                        :style="{ backgroundColor: selectedCurveBindingBezier.color }"></span>
                      <span class="truncate">{{ selectedCurveBindingBezier.name }}</span>
                    </div>
                  </div>
                  <div class="flex flex-wrap gap-2">
                    <button data-gp-focusable @click="openBindBezierDialog"
                      class="flex-1 px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                      {{ $t('curve_tool.rebind_bezier') }}
                    </button>
                    <button data-gp-focusable @click="unbindSelectedPolylineFromBezier"
                      class="flex-1 px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                      {{ $t('curve_tool.unbind_bezier') }}
                    </button>
                  </div>
                  <div class="text-xs text-(--cs-text-secondary) leading-relaxed">
                    {{ $t('curve_tool.bind_bezier_runtime_hint') }}
                  </div>
                </div>
                <button v-else data-gp-focusable @click="openBindBezierDialog" :disabled="!bindableBezierOptions.length"
                  class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                  {{ $t('curve_tool.bind_bezier') }}
                </button>
              </template>
              <button data-gp-focusable @click="openFitBezierDialog" :disabled="selectedCurve.kind !== 'polyline'"
                class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.convert_to_bezier') }}
              </button>
              <button data-gp-focusable @click="openConvertDialog" :disabled="selectedCurve.kind !== 'bezier'"
                class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.convert_to_polyline') }}
              </button>
              <button data-gp-focusable @click="openCompensationDialog" :disabled="curves.length < 2"
                class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.generate_compensation') }}
              </button>
              <button data-gp-focusable @click="openCompositionDialog" :disabled="curves.length < 2"
                class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.combine_curves') }}
              </button>
              <button data-gp-focusable @click="exportSelectedCurve"
                class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                {{ $t('curve_tool.transfer_curve') }}
              </button>
              <div
                class="mt-1 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/35 p-2.5 flex flex-col gap-2">
                <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                  {{ $t('curve_tool.library_title') }}
                </div>
                <button data-gp-focusable @click="saveCurrentCurveToLibrary"
                  class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                  {{ $t('curve_tool.save_library') }}
                </button>
                <button data-gp-focusable @click="openLibraryManager"
                  class="w-full px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                  {{ $t('curve_tool.library_title') }}
                </button>
              </div>
            </div>
          </div>
        </div>

        <div v-else class="text-sm text-(--cs-text-secondary)">
          {{ $t('curve_tool.no_curve_selected') }}
        </div>
      </section>

      <aside class="hidden xl:flex min-h-0 xl:col-start-3 flex-col gap-3 overflow-y-auto pr-1">
        <section class="cs-card shrink-0 flex flex-col gap-3">
          <div class="flex items-center justify-between gap-3">
            <div>
              <div class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary)">
                {{ $t('curve_tool.properties_title') }}
              </div>

            </div>
            <div class="text-[11px] text-(--cs-text-secondary) cs-mono">{{ selectedCurvePointCount ?? '--' }}</div>
          </div>

          <template v-if="selectedCurve">
            <div class="grid grid-cols-[minmax(0,1fr)_84px] gap-3">
              <div class="min-w-0">
                <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                  {{ $t('curve_tool.name_label') }}
                </label>
                <input v-model="selectedCurve.name" @change="touchSelectedCurve" type="text"
                  class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
              </div>
              <div class="self-end">
                <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                  {{ $t('curve_tool.color') }}
                </div>
                <button data-gp-focusable type="button" :aria-label="$t('curve_tool.color')"
                  @click="openColorPickerDialog"
                  class="mt-1 flex h-[38px] w-full min-w-[64px] items-center justify-between rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 px-2.5 text-sm text-(--cs-text-primary) transition-colors hover:bg-(--cs-bg-card-hover) cursor-pointer">
                  <span class="flex min-w-0 items-center gap-2">
                    <span class="h-5 w-5 rounded-md border border-white/15 shrink-0"
                      :style="{ backgroundColor: selectedCurve.color }"></span>
                  </span>
                  <ChevronDown class="h-4 w-4 shrink-0 text-(--cs-text-secondary)" />
                </button>
              </div>
            </div>

            <div class="grid grid-cols-1 gap-3">


              <div v-if="selectedCurveHasPointList" class="  flex items-center justify-between gap-3">
                <div class="min-w-0">
                  <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                    {{ $t('curve_tool.point_table_title') }}
                  </div>
                  <div class="ml-1 text-sm text-(--cs-text-primary)">{{ selectedCurvePointCount }} {{
                    $t('curve_tool.points_short') }}</div>
                </div>
                <div class="flex flex-wrap items-center justify-end gap-2 shrink-0 max-w-[170px]">
                  <button v-if="selectedCurve.kind === 'polyline'" data-gp-focusable type="button"
                    :disabled="!canRemoveSelectedPolylinePoint" @click="removeSelectedPolylinePoint"
                    class="px-1 py-1 rounded-lg bg-(--cs-bg-primary)/60 border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                    <Minus class="h-4 w-4" />
                  </button>
                  <button v-if="selectedCurve.kind === 'polyline'" data-gp-focusable type="button"
                    :disabled="!canAddSelectedPolylinePoint" @click="addSelectedPolylinePoint"
                    class="px-1 py-1 rounded-lg bg-(--cs-bg-primary)/60 border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                    <Plus class="h-4 w-4" />
                  </button>
                  <button data-gp-focusable type="button" @click="openPointEditor"
                    class="px-3 py-2 rounded-lg  text-(--cs-text-primary) bg-(--cs-bg-primary)/60 hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer shrink-0">
                    {{ $t('curve_tool.open_point_editor') }}
                  </button>
                </div>
              </div>


            </div>
          </template>

          <div v-else class="text-sm text-(--cs-text-secondary)">
            {{ $t('curve_tool.no_curve_selected') }}
          </div>
        </section>

        <section class="cs-card shrink-0 flex flex-col gap-3">
          <div class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary)">
            {{ $t('curve_tool.actions_title') }}
          </div>

          <template v-if="selectedCurve">
            <div v-if="selectedCurve.kind === 'polyline'"
              class="rounded-2xl  bg-(--cs-bg-primary)/50 border border-(--cs-border)  p-3.5 flex flex-col gap-1">
              <fieldset :disabled="isSelectedPolylineBezierBound" class="space-y-3"
                :class="isSelectedPolylineBezierBound ? 'opacity-60' : ''">
                <div class="grid grid-cols-1 gap-1">
                  <div class="rounded-2xl bg-(--cs-bg-primary)/25 p-2 space-y-2.5">
                    <div class="flex items-center justify-between gap-3">
                      <label class="text-xs font-semibold text-(--cs-text-secondary)">
                        {{ $t('curve_tool.deadzone_x') }}
                      </label>
                      <input :value="selectedCurve.innerDeadzone" type="number" min="-100" max="100" step="0.1"
                        class="text-xs py-1 cs-mono text-(--cs-text-primary) w-14 text-right"
                        @input="setSelectedDeadzoneValue('inner', Number(($event.target as HTMLInputElement).value))"
                        @change="normalizeSelectedDeadzone" />
                    </div>
                    <div class="flex items-center gap-2">
                      <button data-gp-focusable type="button"
                        @click="adjustSelectedDeadzoneValue('inner', -deadzoneStep)"
                        class="h-6 w-6 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                        <Minus class="h-4 w-4" />
                      </button>
                      <input :value="selectedCurve.innerDeadzone" type="range" min="-100" max="100" step="0.1"
                        class="flex-1 accent-(--cs-accent-blue)"
                        @input="setSelectedDeadzoneValue('inner', Number(($event.target as HTMLInputElement).value))" />
                      <button data-gp-focusable type="button"
                        @click="adjustSelectedDeadzoneValue('inner', deadzoneStep)"
                        class="h-6 w-6 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                        <Plus class="h-4 w-4" />
                      </button>
                    </div>

                  </div>

                  <div class="rounded-2xl  bg-(--cs-bg-primary)/25 p-2 space-y-2.5">
                    <div class="flex items-center justify-between gap-3">
                      <label class="text-xs font-semibold text-(--cs-text-secondary)">
                        {{ $t('curve_tool.deadzone_y_comp') }}
                      </label>
                      <input :value="selectedCurve.outerDeadzone" type="number" min="-100" max="100" step="0.1"
                        class="text-xs py-1 cs-mono text-(--cs-text-primary) w-14 text-right"
                        @input="setSelectedDeadzoneValue('outer', Number(($event.target as HTMLInputElement).value))"
                        @change="normalizeSelectedDeadzone" />
                    </div>
                    <div class="flex items-center gap-2">
                      <button data-gp-focusable type="button"
                        @click="adjustSelectedDeadzoneValue('outer', -deadzoneStep)"
                        class="h-6 w-6 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                        <Minus class="h-4 w-4" />
                      </button>
                      <input :value="selectedCurve.outerDeadzone" type="range" min="-100" max="100" step="0.1"
                        class="flex-1 accent-(--cs-accent-blue)"
                        @input="setSelectedDeadzoneValue('outer', Number(($event.target as HTMLInputElement).value))" />
                      <button data-gp-focusable type="button"
                        @click="adjustSelectedDeadzoneValue('outer', deadzoneStep)"
                        class="h-6 w-6 shrink-0 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors flex items-center justify-center cursor-pointer">
                        <Plus class="h-4 w-4" />
                      </button>
                    </div>
                  </div>
                </div>

                <div class="flex items-center justify-between gap-3 px-2">
                  <label class="flex items-center  text-sm cursor-pointer">
                    <CsCheckbox :model-value="selectedCurve.deadzoneAdjustMode === 'compress'"
                      @change="toggleSelectedDeadzoneMode" color="blue" :disabled="isSelectedPolylineBezierBound" />
                    <span class="ml-1">{{ $t('curve_tool.auto_compress') }}</span>
                  </label>

                  <button data-gp-focusable @click="resetDeadzone"
                    class="px-3 py-2 rounded-lg bg-(--cs-bg-primary)/60 border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer">
                    {{ $t('curve_tool.reset_deadzone') }}
                  </button>
                </div>
              </fieldset>

              <div v-if="isSelectedPolylineBezierBound" class="px-2 text-xs text-(--cs-text-secondary) leading-relaxed">
                {{ $t('curve_tool.bind_bezier_deadzone_hint') }}
              </div>


            </div>

            <div class="grid grid-cols-1 gap-2.5">
              <template v-if="selectedCurve.kind === 'polyline'">
                <div v-if="isSelectedPolylineBezierBound && selectedCurveBindingBezier"
                  class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/35 p-3 flex flex-col gap-3">
                  <div>
                    <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ $t('curve_tool.bound_bezier_label') }}
                    </div>
                    <div class="mt-2 flex items-center gap-2 text-sm text-(--cs-text-primary)">
                      <span class="h-3.5 w-3.5 rounded-full border border-white/15 shrink-0"
                        :style="{ backgroundColor: selectedCurveBindingBezier.color }"></span>
                      <span class="truncate">{{ selectedCurveBindingBezier.name }}</span>
                    </div>
                  </div>
                  <div class="grid grid-cols-2 gap-2">
                    <button data-gp-focusable @click="openBindBezierDialog"
                      class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                      {{ $t('curve_tool.rebind_bezier') }}
                    </button>
                    <button data-gp-focusable @click="unbindSelectedPolylineFromBezier"
                      class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                      {{ $t('curve_tool.unbind_bezier') }}
                    </button>
                  </div>
                </div>
                <button v-else data-gp-focusable @click="openBindBezierDialog" :disabled="!bindableBezierOptions.length"
                  class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                  {{ $t('curve_tool.bind_bezier') }}
                </button>
              </template>
              <button data-gp-focusable @click="openFitBezierDialog" :disabled="selectedCurve.kind !== 'polyline'"
                class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.convert_to_bezier') }}
              </button>
              <button data-gp-focusable @click="openConvertDialog" :disabled="selectedCurve.kind !== 'bezier'"
                class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.convert_to_polyline') }}
              </button>
              <button data-gp-focusable @click="openCompensationDialog" :disabled="curves.length < 2"
                class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.generate_compensation') }}
              </button>
              <button data-gp-focusable @click="openCompositionDialog" :disabled="curves.length < 2"
                class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                {{ $t('curve_tool.combine_curves') }}
              </button>
              <button data-gp-focusable @click="exportSelectedCurve"
                class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                {{ $t('curve_tool.transfer_curve') }}
              </button>

              <button data-gp-focusable @click="saveCurrentCurveToLibrary"
                class="w-full px-3 py-2 rounded-lg text-(--cs-text-primary) bg-(--cs-bg-primary)/60 border border-(--cs-border) hover:bg-(--cs-bg-card-hover) transition-colors text-sm cursor-pointer">
                {{ $t('curve_tool.save_library') }}
              </button>

            </div>
          </template>

          <div v-else class="text-sm text-(--cs-text-secondary)">
            {{ $t('curve_tool.no_curve_selected') }}
          </div>
        </section>
      </aside>
    </div>

    <Teleport to="body">
      <Transition name="dialog">
        <div v-if="activeModal" class="fixed inset-0 z-100 flex items-center justify-center" tabindex="-1"
          @keydown.esc="closeModal">
          <div class="absolute inset-0 bg-black/50" @click="closeModal" />

          <div data-gp-zone="modal"
            class="cs-dialog-panel relative z-10  mx-4 rounded-2xl border shadow-2xl overflow-hidden bg-(--cs-bg-card) border-(--cs-border)"
            :class="modalWidthClass" :style="modalStyle" @click.stop>
            <div class="px-6 pt-6 pb-4 flex items-start gap-4">
              <div class="shrink-0 w-10 h-10 rounded-full flex items-center justify-center bg-(--cs-accent-blue)/15">
                <PenTool class="w-5 h-5 text-(--cs-accent-blue)" />
              </div>
              <div class="flex-1 min-w-0">
                <h3 class="text-base font-semibold text-(--cs-text-primary) leading-snug">{{ modalTitle }}</h3>
                <p class="mt-1.5 text-sm text-(--cs-text-secondary) leading-relaxed">{{ modalDescription }}</p>
              </div>
            </div>

            <div class="px-6 pb-4 space-y-4">
              <template v-if="activeModal === 'create'">
                <div class="grid grid-cols-1 gap-3 sm:grid-cols-2">
                  <button v-for="kind in createCurveKindOptions" :key="kind.value" data-gp-focusable type="button"
                    @click="modalCreateKind = kind.value"
                    class="rounded-2xl border p-4 text-left transition-colors cursor-pointer" :class="modalCreateKind === kind.value
                      ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue)/8'
                      : 'border-(--cs-border) bg-(--cs-bg-primary)/40 hover:bg-(--cs-bg-card-hover)'">
                    <div class="text-sm font-semibold text-(--cs-text-primary)">
                      {{ kind.label }}
                    </div>
                    <div class="mt-1 text-xs leading-relaxed text-(--cs-text-secondary)">
                      {{ kind.description }}
                    </div>
                  </button>
                </div>
              </template>

              <template
                v-else-if="activeModal === 'create-polyline' || activeModal === 'convert' || activeModal === 'fit-bezier'">
                <div v-if="activeModal === 'convert' || activeModal === 'fit-bezier'">
                  <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                    {{ $t('curve_tool.name_label') }}
                  </label>
                  <input v-model="modalName" type="text"
                    class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
                </div>

                <div v-if="activeModal !== 'fit-bezier'">
                  <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                    {{ $t('curve_tool.point_count_label') }}
                  </label>
                  <input v-model.number="modalPointCount" type="number" min="2" max="128" step="1"
                    class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
                </div>

                <div v-else-if="polylineBezierFitPreview"
                  class="grid grid-cols-1 gap-4 lg:grid-cols-[minmax(0,1.35fr)_minmax(260px,0.65fr)]">
                  <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/45 p-3.5">
                    <div class="mb-2.5 flex flex-wrap items-center gap-3 text-[11px] text-(--cs-text-secondary)">
                      <div class="flex items-center gap-2">
                        <span class="h-[2px] w-3 rounded-full bg-slate-400 opacity-90" />
                        <span>{{ $t('curve_tool.fit_preview_source_label') }}</span>
                      </div>
                      <div class="flex items-center gap-2">
                        <span class="h-2 w-2 rounded-full bg-(--cs-accent-blue)" />
                        <span>{{ $t('curve_tool.fit_preview_result_label') }}</span>
                      </div>
                    </div>
                    <svg
                      class="h-56 w-full bg-[linear-gradient(180deg,rgba(79,140,255,0.05),transparent_95%),var(--cs-bg-primary)]"
                      viewBox="0 0 100 100" preserveAspectRatio="xMidYMid meet">
                      <defs>
                        <pattern id="fit-preview-grid" :width="chartGridStep" :height="chartGridStep"
                          patternUnits="userSpaceOnUse">
                          <path :d="`M ${chartGridStep} 0 L 0 0 0 ${chartGridStep}`" fill="none"
                            stroke="var(--cs-grid-line)" stroke-width="0.35" />
                        </pattern>
                      </defs>
                      <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize" :height="chartPlotSize"
                        rx="2" fill="url(#fit-preview-grid)" />
                      <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize" :height="chartPlotSize"
                        fill="none" stroke="var(--cs-border)" stroke-width="0.35" opacity="0.55" />
                      <path :d="pointsPath(polylineBezierFitPreview.sourcePoints)" fill="none" stroke="#94a3b8"
                        stroke-width="0.9" stroke-dasharray="1.6 1.2" opacity="0.95" />
                      <path :d="pointsPath(polylineBezierFitPreview.fittedPoints)" fill="none"
                        stroke="var(--cs-accent-blue)" stroke-width="1.15" opacity="0.98" />
                    </svg>
                  </div>

                  <div class="space-y-3">


                    <div
                      class="h-full grid grid-cols-2 gap-2 rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/45 p-3.5">
                      <div class="px-3 py-2">
                        <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                          $t('curve_tool.fit_sample_count_label') }}</div>
                        <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                          polylineBezierFitPreview.stats.sampleCount }}</div>
                      </div>
                      <div class="px-3 py-2">
                        <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                          $t('curve_tool.fit_score_label') }}</div>
                        <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                          formatPreviewMetric(polylineBezierFitPreview.stats.score) }}</div>
                      </div>
                      <div class="px-3 py-2">
                        <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                          $t('curve_tool.fit_max_error_label') }}</div>
                        <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                          formatPreviewMetric(polylineBezierFitPreview.stats.maxError) }}</div>
                      </div>
                      <div class="px-3 py-2">
                        <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                          $t('curve_tool.fit_mean_error_label') }}</div>
                        <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                          formatPreviewMetric(polylineBezierFitPreview.stats.meanError) }}</div>
                      </div>
                      <div class="px-3 py-2">
                        <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                          $t('curve_tool.fit_p95_error_label') }}</div>
                        <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                          formatPreviewMetric(polylineBezierFitPreview.stats.p95Error) }}</div>
                      </div>
                    </div>
                  </div>
                </div>

                <div v-else
                  class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/35 px-4 py-3 text-sm text-(--cs-text-secondary)">
                  {{ $t('curve_tool.fit_preview_unavailable') }}
                </div>
              </template>

              <template v-else-if="activeModal === 'compose'">
                <div class="grid grid-cols-1 items-start gap-4">
                  <div class="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:self-start">
                    <div class="sm:col-span-2">
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.composition_first_curve') }}
                      </label>
                      <CsSelect v-model="modalFirstId" :options="curveOptions" :zIndex="140" />
                    </div>
                    <div class="sm:col-span-2">
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.composition_second_curve') }}
                      </label>
                      <CsSelect v-model="modalSecondId" :options="curveOptions" :zIndex="139" />
                    </div>
                    <div>
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.name_label') }}
                      </label>
                      <input v-model="modalName" type="text"
                        class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
                    </div>
                    <div class="sm:max-w-[140px]">
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.point_count_label') }}
                      </label>
                      <input v-model.number="modalPointCount" type="number" min="2" max="128" step="1"
                        class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
                    </div>
                  </div>

                  <div class="space-y-3 lg:self-start">
                    <div v-if="compositionPreview"
                      class="grid grid-cols-2 gap-3 rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/45 p-3.5">
                      <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/60 p-2.5">
                        <div class="mb-2.5 flex flex-wrap items-center gap-3 text-[11px] text-(--cs-text-secondary)">
                          <div class="flex items-center gap-2">
                            <span class="h-2 w-2 rounded-full bg-[#4f8cff]" />
                            <span>{{ $t('curve_tool.composition_first_legend') }}</span>
                          </div>
                          <div class="flex items-center gap-2">
                            <span class="h-2 w-2 rounded-full bg-[#a78bfa]" />
                            <span>{{ $t('curve_tool.composition_second_legend') }}</span>
                          </div>
                          <div class="flex items-center gap-2">
                            <span class="h-2 w-2 rounded-full bg-[#22c55e]" />
                            <span>{{ $t('curve_tool.composition_result_legend') }}</span>
                          </div>
                        </div>
                        <svg class="h-50 w-full bg-[linear-gradient(180deg,rgba(79,140,255,0.05),transparent_95%),var(--cs-bg-primary)]"
                          viewBox="0 0 100 100" preserveAspectRatio="xMidYMid meet">
                          <defs>
                            <pattern id="composition-preview-grid" :width="chartGridStep" :height="chartGridStep"
                              patternUnits="userSpaceOnUse">
                              <path :d="`M ${chartGridStep} 0 L 0 0 0 ${chartGridStep}`" fill="none"
                                stroke="var(--cs-grid-line)" stroke-width="0.35" />
                            </pattern>
                          </defs>
                          <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize" :height="chartPlotSize"
                            rx="2" fill="url(#composition-preview-grid)" />
                          <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize" :height="chartPlotSize"
                            fill="none" stroke="var(--cs-border)" stroke-width="0.35" opacity="0.55" />
                          <path :d="pointsPath(compositionPreview.firstPoints)" fill="none" stroke="#4f8cff" stroke-width="0.8" opacity="0.72" />
                          <path :d="pointsPath(compositionPreview.secondPoints)" fill="none" stroke="#a78bfa" stroke-width="0.8" opacity="0.72" />
                          <path :d="pointsPath(compositionPreview.resultPoints)" fill="none" stroke="#22c55e" stroke-width="1.15" opacity="0.98" />
                        </svg>
                      </div>
                      <div class="mt-2.5 grid grid-cols-2 gap-2">
                        <div class="px-3 py-2">
                          <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{ $t('curve_tool.composition_points_label') }}</div>
                          <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{ compositionPreview.resultPoints.length }}</div>
                        </div>
                      </div>
                    </div>
                    <div v-else class="rounded-2xl border border-dashed border-(--cs-border) bg-(--cs-bg-primary)/30 px-4 py-5 text-sm text-(--cs-text-secondary)">
                      {{ $t('curve_tool.composition_preview_unavailable') }}
                    </div>
                  </div>
                </div>
              </template>

              <template v-else-if="activeModal === 'compensate'">
                <div class="grid grid-cols-1 items-start gap-4 ">
                  <div class="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:self-start">
                    <div class="sm:col-span-2">
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.source_curve') }}
                      </label>
                      <CsSelect v-model="modalSourceId" :options="curveOptions" :zIndex="140" />
                    </div>
                    <div class="sm:col-span-2">
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.target_curve') }}
                      </label>
                      <CsSelect v-model="modalTargetId" :options="curveOptions" :zIndex="139" />
                    </div>
                    <div>
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.name_label') }}
                      </label>
                      <input v-model="modalName" type="text"
                        class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
                    </div>
                    <div class="flex items-end gap-3">
                      <div class="flex-1 sm:max-w-[130px]">
                        <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                          {{ $t('curve_tool.point_count_label') }}
                        </label>
                        <input v-model.number="modalPointCount" type="number" min="2" max="128" step="1"
                          class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
                      </div>
                      <label
                        class="flex h-[38px] items-center gap-2 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/60 px-3 text-xs text-(--cs-text-primary) cursor-pointer select-none whitespace-nowrap hover:bg-(--cs-bg-card-hover) transition-colors">
                        <CsCheckbox data-gp-focusable v-model="modalRoundValues" color="blue" />
                        <span>{{ $t('curve_tool.round_point_values') }}</span>
                      </label>
                    </div>
                  </div>

                  <div class="space-y-3 lg:self-start">
                    <div v-if="compensationPreview"
                      class="grid grid-cols-2 gap-3 rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/45 p-3.5">
                      <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/60 p-2.5">
                        <div class="mb-2.5 flex flex-wrap items-center gap-3 text-[11px] text-(--cs-text-secondary)">
                          <div class="flex items-center gap-2">
                            <span class="h-2 w-2 rounded-full bg-[#22c55e]" />
                            <span>{{ $t('curve_tool.validation_curve_label') }}</span>
                          </div>
                          <div class="flex items-center gap-2">
                            <span class="h-[2px] w-3 rounded-full bg-slate-400 opacity-90" />
                            <span>{{ $t('curve_tool.validation_target_label') }}</span>
                          </div>
                        </div>
                        <svg
                          class="h-50 w-full  bg-[linear-gradient(180deg,rgba(79,140,255,0.05),transparent_95%),var(--cs-bg-primary)]"
                          viewBox="0 0 100 100" preserveAspectRatio="xMidYMid meet">
                          <defs>
                            <pattern id="compensation-preview-grid" :width="chartGridStep" :height="chartGridStep"
                              patternUnits="userSpaceOnUse">
                              <path :d="`M ${chartGridStep} 0 L 0 0 0 ${chartGridStep}`" fill="none"
                                stroke="var(--cs-grid-line)" stroke-width="0.35" />
                            </pattern>
                          </defs>
                          <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize"
                            :height="chartPlotSize" rx="2" fill="url(#compensation-preview-grid)" />
                          <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize"
                            :height="chartPlotSize" fill="none" stroke="var(--cs-border)" stroke-width="0.35"
                            opacity="0.55" />
                          <path :d="pointsPath(compensationPreview.targetPoints)" fill="none" stroke="#94a3b8"
                            stroke-width="0.8" stroke-dasharray="1.6 1.4" opacity="0.95" />
                          <path :d="pointsPath(compensationPreview.validatedPoints)" fill="none" stroke="#22c55e"
                            stroke-width="1.15" stroke-dasharray="1 0.9" opacity="0.98" />
                        </svg>
                      </div>

                      <div class="mt-2.5 grid grid-cols-2 gap-2">
                        <div class="px-3 py-2">
                          <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                            $t('curve_tool.compensation_points_label') }}</div>
                          <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                            compensationPreview.compensationPoints.length }}</div>
                        </div>
                        <div class="px-3 py-2">
                          <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                            $t('curve_tool.validation_samples_label') }}</div>
                          <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                            compensationPreview.stats.sampleCount }}</div>
                        </div>
                        <div class="px-3 py-2">
                          <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                            $t('curve_tool.validation_max_error_label') }}</div>
                          <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                            formatPreviewMetric(compensationPreview.stats.maxError) }}</div>
                        </div>
                        <div class="px-3 py-2">
                          <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                            $t('curve_tool.validation_mean_error_label') }}</div>
                          <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                            formatPreviewMetric(compensationPreview.stats.meanError) }}</div>
                        </div>
                        <div class="5 px-3 py-2 col-span-2">
                          <div class="text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">{{
                            $t('curve_tool.validation_p95_error_label') }}</div>
                          <div class="mt-1 text-sm font-semibold text-(--cs-text-primary)">{{
                            formatPreviewMetric(compensationPreview.stats.p95Error) }}</div>
                        </div>
                      </div>

                    </div>

                    <div v-else
                      class="rounded-2xl border border-dashed border-(--cs-border) bg-(--cs-bg-primary)/30 px-4 py-5 text-sm text-(--cs-text-secondary)">
                      {{ $t('curve_tool.compensation_preview_unavailable') }}
                    </div>
                  </div>
                </div>
              </template>

              <template v-else-if="activeModal === 'rename-library'">
                <div>
                  <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                    {{ $t('curve_tool.name_label') }}
                  </label>
                  <input v-model="modalName" type="text"
                    class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors" />
                </div>
              </template>

              <template v-else-if="activeModal === 'edit-library-note'">
                <div>
                  <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                    {{ $t('curve_tool.library_note_label') }}
                  </label>
                  <textarea v-model="modalNote" rows="5" :placeholder="$t('curve_tool.library_note_placeholder')"
                    class="w-full px-3 py-2 text-sm rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors resize-y min-h-[120px]" />
                </div>
              </template>

              <template v-else-if="activeModal === 'curve-community-submit' && selectedLibraryEntry">
                <div class="space-y-4">
                  <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/40 px-4 py-3">
                    <div class="text-sm font-semibold text-(--cs-text-primary)">{{ selectedLibraryEntry.name }}</div>
                    <div
                      class="mt-1 flex flex-wrap items-center gap-2 text-[11px] uppercase tracking-[0.14em] text-(--cs-text-secondary)">
                      <span>{{ curveKindLabel(selectedLibraryEntry.kind) }}</span>
                      <span>{{ $t('curve_tool.saved_at') }}: {{ formatTimestamp(selectedLibraryEntry.savedAt) }}</span>
                    </div>
                  </div>

                  <div class="grid grid-cols-1 gap-4">
                    <div>
                      <label class="mb-1.5 block text-xs font-medium text-(--cs-text-secondary)">
                        {{ $t('curve_tool.community_submit_curve_name') }}
                      </label>
                      <input v-model="modalName" type="text"
                        class="w-full rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-sm text-(--cs-text-primary) focus:border-(--cs-accent-blue) focus:outline-none transition-colors" />
                    </div>

                    <div>
                      <label class="mb-1.5 block text-xs font-medium text-(--cs-text-secondary)">
                        {{ $t('curve_tool.community_submit_author') }}
                      </label>
                      <input v-model="modalAuthorName" type="text"
                        class="w-full rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-sm text-(--cs-text-primary) focus:border-(--cs-accent-blue) focus:outline-none transition-colors" />
                    </div>

                    <div>
                      <label class="mb-1.5 block text-xs font-medium text-(--cs-text-secondary)">
                        {{ $t('curve_tool.community_submit_curve_kind') }}
                      </label>
                      <div
                        class="rounded-lg border border-(--cs-border) bg-(--cs-bg-primary)/70 px-3 py-2 text-sm text-(--cs-text-primary)">
                        {{ curveKindLabel(selectedLibraryEntry.kind) }}
                      </div>
                    </div>

                    <div>
                      <label class="mb-1.5 block text-xs font-medium text-(--cs-text-secondary)">
                        {{ $t('curve_tool.community_submit_description') }}
                      </label>
                      <textarea v-model="modalNote" rows="5"
                        class="min-h-[120px] w-full resize-y rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2 text-sm text-(--cs-text-primary) focus:border-(--cs-accent-blue) focus:outline-none transition-colors" />
                    </div>
                  </div>
                </div>
              </template>

              <template v-else-if="activeModal === 'save-library-choice' && selectedCurve">
                <div class="space-y-4">
                  <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/40 p-4">
                    <div class="text-sm font-semibold text-(--cs-text-primary)">{{ selectedCurve.name }}</div>
                    <div class="mt-1 text-xs text-(--cs-text-secondary)">{{ $t('curve_tool.existing_library_entry_hint')
                    }}</div>
                    <div class="mt-3 rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/35 px-3 py-2">
                      <div class="text-sm text-(--cs-text-primary)">{{ matchedLibraryEntryByPendingId?.name }}</div>
                      <div class="mt-1 text-xs text-(--cs-text-secondary)">
                        {{ $t('curve_tool.saved_at') }}: {{ matchedLibraryEntryByPendingId ?
                          formatTimestamp(matchedLibraryEntryByPendingId.savedAt) : '--' }}
                      </div>
                    </div>
                  </div>

                  <div class="grid grid-cols-1 gap-3 sm:grid-cols-2">
                    <button data-gp-focusable type="button" @click="overwriteMatchedCurveLibraryEntry"
                      class="rounded-xl border border-(--cs-accent-blue) bg-(--cs-accent-blue)/10 px-4 py-3 text-sm font-semibold text-(--cs-text-primary) transition-colors hover:bg-(--cs-accent-blue)/16 cursor-pointer">
                      {{ $t('curve_tool.overwrite_library') }}
                    </button>
                    <button data-gp-focusable type="button" @click="saveCurrentCurveToLibraryAsNew"
                      class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/40 px-4 py-3 text-sm font-semibold text-(--cs-text-primary) transition-colors hover:bg-(--cs-bg-card-hover) cursor-pointer">
                      {{ $t('curve_tool.save_library_as_new') }}
                    </button>
                  </div>
                </div>
              </template>

              <template v-else-if="activeModal === 'curve-transfer'">
                <div class="grid grid-cols-1 gap-4 px-4">
                  <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/60 p-4">
                    <div class="grid grid-cols-2 gap-3 w-[400px]">
                      <!-- <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/35 px-3 py-2">
                        <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                          {{ $t('curve_tool.transfer_operation_label') }}
                        </div>
                        <div class="mt-1 text-sm text-(--cs-text-primary)">{{ curveTransferOperationLabel }}</div>
                      </div>
                      <div class="rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/35 px-3 py-2">
                        <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                          {{ $t('curve_tool.transfer_scope_label') }}
                        </div>
                        <div class="mt-1 text-sm text-(--cs-text-primary)">{{ curveTransferScopeLabel }}</div>
                      </div> -->
                      <div class="rounded-xl px-3 ">
                        <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                          {{ $t('curve_tool.transfer_target_kind_label') }}
                        </div>
                        <div class="mt-1 text-sm text-(--cs-text-primary)">{{ curveTransferTargetKindLabel }}</div>
                      </div>
                      <div class="rounded-xl px-3 ">
                        <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                          {{ $t('curve_tool.transfer_extensions_label') }}
                        </div>
                        <div class="mt-1 text-sm text-(--cs-text-primary)">{{ curveTransferExtensionsLabel }}</div>
                      </div>
                      <div class="sm:col-span-2 rounded-xl px-3 ">
                        <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                          {{ $t('curve_tool.transfer_supported_kinds_label') }}
                        </div>
                        <div class="mt-1 text-sm text-(--cs-text-primary)">{{ curveTransferSupportedKindLabel }}</div>
                      </div>
                    </div>
                  </div>

                  <div class="space-y-3">
                    <div>
                      <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                        {{ $t('curve_tool.transfer_format_label') }}
                      </label>
                      <CsSelect v-model="curveTransferState.formatId" :options="curveTransferFormatSelectOptions"
                        :disabled="curveTransferIsBundleExport" :zIndex="140" />

                    </div>

                    <div v-show="curveTransferCompatibilityIsBlocking || curveTransferCompatibilityIsHint"
                      class="rounded-2xl border px-4 py-3 text-sm" :class="[
                        curveTransferCompatibilityIsBlocking
                          ? 'border-(--cs-accent-red)/40 bg-(--cs-accent-red)/8 text-(--cs-accent-red)'
                          : 'border-(--cs-accent-orange)/40 bg-(--cs-accent-orange)/8 text-(--cs-accent-orange)'
                      ]">
                      <div class="text-[11px] font-bold uppercase tracking-[0.16em]">
                        {{ $t('curve_tool.transfer_compatibility_label') }}
                      </div>
                      <div class="mt-1 leading-relaxed">
                        {{ curveTransferCompatibilityMessage }}
                      </div>
                    </div>

                    <!-- <div v-if="curveTransferState.mode === 'import'"
                      class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/35 px-4 py-3 text-sm text-(--cs-text-secondary)">
                      {{ $t('curve_tool.transfer_import_choose_file_hint') }}
                    </div> -->
                  </div>

                  <div v-if="curveTransferState.mode === 'import'" class="space-y-2">
                    <label class="block text-xs font-medium text-(--cs-text-secondary)">
                      {{ $t('curve_tool.transfer_paste_label') }}
                    </label>
                    <textarea v-model="curveTransferTextContent"
                      :placeholder="$t('curve_tool.transfer_paste_placeholder')" rows="6"
                      class="w-full rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/60 px-3 py-2 text-sm text-(--cs-text-primary) placeholder:text-(--cs-text-secondary)/50 focus:outline-none focus:border-(--cs-accent-blue) transition-colors resize-y font-mono" />
                    <button data-gp-focusable type="button" :disabled="!curveTransferTextContent.trim()"
                      @click="handleCurveTransferTextImport"
                      class="w-full px-4 py-2 text-sm rounded-lg font-medium border border-(--cs-accent-blue)/40 bg-(--cs-accent-blue)/10 text-(--cs-accent-blue) hover:bg-(--cs-accent-blue)/20 transition-colors disabled:opacity-40 disabled:cursor-not-allowed">
                      {{ $t('curve_tool.transfer_import_from_text') }}
                    </button>
                  </div>
                </div>
              </template>

              <template v-else-if="activeModal === 'color-picker' && selectedCurve">
                <div class="space-y-4">
                  <div
                    class="flex items-center gap-3 rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/45 px-4 py-3">
                    <span class="h-9 w-9 rounded-xl border border-white/15 shrink-0"
                      :style="{ backgroundColor: selectedCurve.color }"></span>
                    <div class="min-w-0">
                      <div class="text-sm font-semibold text-(--cs-text-primary)">{{ selectedCurve.name }}</div>
                      <div class="text-xs cs-mono text-(--cs-text-secondary)">{{ selectedCurve.color }}</div>
                    </div>
                  </div>

                  <div class="grid grid-cols-4 gap-3">
                    <button v-for="color in colorPalette" :key="`dialog-color-${color}`" data-gp-focusable type="button"
                      :aria-label="`${$t('curve_tool.color')} ${color}`"
                      class="h-12 rounded-xl border transition-transform hover:scale-[1.02] cursor-pointer"
                      :class="selectedCurve.color.toLowerCase() === color.toLowerCase() ? 'border-white/75 shadow-[0_0_0_1px_rgba(255,255,255,0.24)]' : 'border-white/10'"
                      :style="{ backgroundColor: color }" @click="setSelectedCurveColor(color)" />
                  </div>

                  <label
                    class="flex items-center gap-3 rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/55 px-3 py-3 text-sm text-(--cs-text-secondary)">
                    <Palette class="h-4 w-4 shrink-0" />
                    <input :value="selectedCurve.color" type="color"
                      class="h-10 w-full cursor-pointer border-0 bg-transparent p-0"
                      @input="setSelectedCurveColor(($event.target as HTMLInputElement).value)" />
                  </label>
                </div>
              </template>

              <template
                v-else-if="activeModal === 'points-editor' && selectedCurve && selectedCurvePointEditorRows.length">
                <div
                  class="flex flex-wrap items-center justify-between gap-3 rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/40 px-4 py-3">
                  <div class="min-w-0">
                    <div class="text-sm text-(--cs-text-primary)">{{ selectedCurvePointCount }} {{
                      $t('curve_tool.points_short') }}</div>
                    <div v-if="isSelectedPolylineBezierBound" class="mt-1 text-xs text-(--cs-text-secondary)">
                      {{ $t('curve_tool.bind_bezier_points_hint') }}
                    </div>
                  </div>
                  <div class="flex flex-wrap items-center gap-2">
                    <button data-gp-focusable type="button" @click="roundSelectedCurvePoints"
                      :disabled="!canRoundSelectedCurvePoints"
                      class="px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer">
                      {{ $t('curve_tool.round_point_values') }}
                    </button>
                    <button v-if="selectedCurve.kind === 'polyline'" data-gp-focusable type="button"
                      :disabled="!canRemoveSelectedPolylinePoint" @click="removeSelectedPolylinePoint"
                      class="px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                      {{ $t('curve_tool.remove_point') }}
                    </button>
                    <button v-if="selectedCurve.kind === 'polyline'" data-gp-focusable type="button"
                      :disabled="!canAddSelectedPolylinePoint" @click="addSelectedPolylinePoint"
                      class="px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                      {{ $t('curve_tool.add_point') }}
                    </button>
                  </div>
                </div>

                <div
                  class="max-h-[420px] overflow-y-auto rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/40">
                  <div v-for="row in selectedCurvePointEditorRows" :key="row.key"
                    class="grid grid-cols-[56px_minmax(0,1fr)_minmax(0,1fr)_36px] gap-3 items-center px-3 py-2 border-b border-(--cs-border)/70 last:border-b-0">
                    <div class="text-xs text-(--cs-text-secondary) cs-mono">{{ row.label }}</div>
                    <input :value="row.point.x" :disabled="!row.editableX" type="number" min="0" max="100" step="0.1"
                      class="w-full px-2.5 py-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-sm text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors disabled:opacity-45"
                      @change="updateSelectedCurvePointFromEditor(row, 'x', Number(($event.target as HTMLInputElement).value))" />
                    <input :value="row.point.y" :disabled="!row.editableY" type="number" min="0" max="100" step="0.1"
                      class="w-full px-2.5 py-1.5 rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-sm text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors disabled:opacity-45"
                      @change="updateSelectedCurvePointFromEditor(row, 'y', Number(($event.target as HTMLInputElement).value))" />
                    <div class="flex items-center justify-center">
                      <button v-if="row.kind === 'polyline' && row.removable" data-gp-focusable type="button"
                        :title="$t('curve_tool.remove_point')" :aria-label="$t('curve_tool.remove_point')"
                        @click="removePolylinePointAtIndex(row.index)"
                        class="p-1.5 rounded-lg text-(--cs-text-secondary) hover:text-(--cs-accent-red) hover:bg-(--cs-accent-red)/10 transition-colors cursor-pointer">
                        <Trash2 class="h-4 w-4" />
                      </button>
                      <div v-else class="w-7 h-7" />
                    </div>
                  </div>
                </div>
              </template>

              <template v-else-if="activeModal === 'bind-bezier' && selectedCurve?.kind === 'polyline'">
                <div class="space-y-4">

                  <div v-if="bindableBezierOptions.length">
                    <label class="block text-xs font-medium text-(--cs-text-secondary) mb-1.5">
                      {{ $t('curve_tool.bind_bezier_target_label') }}
                    </label>
                    <CsSelect v-model="modalBindBezierId" :options="bindableBezierOptions" :zIndex="140" />
                  </div>

                  <div v-else
                    class="rounded-2xl border border-dashed border-(--cs-border) bg-(--cs-bg-primary)/30 px-4 py-4 text-sm text-(--cs-text-secondary)">
                    {{ $t('curve_tool.bind_bezier_empty') }}
                  </div>
                </div>
              </template>
            </div>

            <div class="px-6 pb-6 flex justify-end gap-3">
              <button data-gp-focusable @click="closeModal"
                class="cs-btn-cancel px-4 py-2 text-sm rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors">
                {{ $t('dialog.cancel') }}
              </button>
              <button v-if="activeModal === 'curve-transfer' && curveTransferState.mode === 'export'" data-gp-focusable
                @click="copyCurveTransferExportToClipboard" :disabled="!canSubmitModal"
                class="inline-flex items-center gap-2 px-4 py-2 text-sm rounded-lg border border-(--cs-border) text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover) transition-colors disabled:opacity-40 disabled:cursor-not-allowed">
                <Clipboard class="h-4 w-4" />
                {{ $t('curve_tool.transfer_copy_action') }}
              </button>
              <button data-gp-focusable @click="submitModal" :disabled="!canSubmitModal"
                class="px-4 py-2 text-sm rounded-lg font-medium bg-(--cs-accent-blue) text-white hover:opacity-85 transition-colors disabled:opacity-40 disabled:cursor-not-allowed">
                {{ modalPrimaryActionLabel }}
              </button>
            </div>
          </div>
        </div>
      </Transition>
    </Teleport>

    <Teleport to="body">
      <Transition name="dialog">
        <div v-if="libraryModalOpen" class="fixed inset-0 z-100 flex items-center justify-center" tabindex="-1"
          @keydown.esc="closeLibraryManager">
          <div class="absolute inset-0 bg-black/55" @click="closeLibraryManager" />

          <div data-gp-zone="modal"
            class="cs-dialog-panel relative z-10 w-full max-w-5xl mx-4 rounded-2xl border shadow-2xl overflow-hidden bg-(--cs-bg-card) border-(--cs-border)"
            :style="modalStyle" @click.stop>
            <div class="px-6 pt-6 pb-4 flex items-start gap-4 mb-4">
              <div class="shrink-0 w-10 h-10 rounded-full flex items-center justify-center bg-(--cs-accent-blue)/15">
                <FolderOpen class="w-5 h-5 text-(--cs-accent-blue)" />
              </div>
              <div class="flex-1 min-w-0">
                <div class="flex flex-col items-start gap-2">
                  <h3 class="text-base font-semibold text-(--cs-text-primary) leading-snug">{{
                    $t('curve_tool.library_title') }}</h3>
                  <span class="text-xs text-(--cs-text-secondary)">{{ $t('curve_tool.library_hint') }}</span>
                </div>
                <div
                  class="absolute top-6 right-6 mt-4 inline-flex rounded-xl border border-(--cs-border) bg-(--cs-bg-primary)/50 p-1">
                  <button data-gp-focusable type="button" @click="libraryTab = 'local'"
                    class="rounded-lg px-3 py-1.5 text-xs font-bold uppercase tracking-wider transition-colors cursor-pointer"
                    :class="libraryTab === 'local' ? 'bg-(--cs-accent-blue) text-white' : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary)'">
                    {{ $t('curve_tool.library_tab_local') }}
                  </button>
                  <button data-gp-focusable type="button" @click="openRemoteLibraryTab"
                    class="rounded-lg px-3 py-1.5 text-xs font-bold uppercase tracking-wider transition-colors cursor-pointer"
                    :class="libraryTab === 'remote' ? 'bg-(--cs-accent-blue) text-white' : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary)'">
                    {{ $t('curve_tool.library_tab_remote') }}
                  </button>
                </div>
              </div>
            </div>

            <div v-if="libraryTab === 'local'"
              class="px-6 pb-4 grid grid-cols-1 lg:grid-cols-[minmax(0,1fr)_280px] gap-4">
              <div class="min-h-0 flex flex-col">
                <div class="flex items-center gap-2 mb-3 shrink-0">
                  <button data-gp-focusable @click="triggerLibraryImport"
                    class="flex flex-1 items-center justify-center gap-2 px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) bg-(--cs-bg-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer">
                    <Import class="h-3.5 w-3.5" />
                    {{ $t('curve_tool.import_library') }}
                  </button>
                  <button data-gp-focusable @click="exportAllLibraryEntries" :disabled="libraryEntries.length === 0"
                    class="flex flex-1 items-center justify-center gap-2 px-3 py-2 rounded-lg border border-(--cs-border) text-(--cs-text-primary) bg-(--cs-bg-primary) hover:bg-(--cs-bg-card-hover) transition-colors text-xs font-bold uppercase tracking-wider cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed">
                    <Download class="h-3.5 w-3.5" />
                    {{ $t('curve_tool.export_all_library') }}
                  </button>
                </div>

                <div class="min-h-[340px] max-h-[420px] overflow-y-auto space-y-2 pr-1">
                  <button v-for="entry in libraryEntries" :key="entry.id" data-gp-focusable
                    @click="selectedLibraryId = entry.id" data-library-entry-layout="compact"
                    class="w-full rounded-xl border px-3.5 py-2.5 text-left transition-colors cursor-pointer bg-(--cs-bg-primary)/50"
                    :class="selectedLibraryId === entry.id
                      ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue)/8'
                      : 'border-(--cs-border) hover:bg-(--cs-bg-card-hover)'">
                    <div class="flex items-start justify-between gap-3">
                      <div class="min-w-0 flex-1">
                        <div class="font-semibold text-sm text-(--cs-text-primary) truncate">{{ entry.name }}</div>
                        <div class="mt-1 text-[11px] text-(--cs-text-secondary) uppercase tracking-wider">
                          {{ curveKindLabel(entry.kind) }}
                        </div>
                      </div>
                      <span v-if="entry.submission?.status === 'submitted'"
                        class="shrink-0 inline-flex rounded-full bg-emerald-500/12 px-2 py-1 text-[10px] font-semibold text-emerald-400">
                        {{ $t('curve_tool.community_submitted_badge') }}
                      </span>
                    </div>
                    <div class="mt-2 text-[11px] text-(--cs-text-secondary)">
                      {{ $t('curve_tool.saved_at') }}: {{ formatTimestamp(entry.savedAt) }}
                    </div>
                    <div v-if="entry.note" class="mt-1 text-xs text-(--cs-text-secondary) line-clamp-2 break-words">
                      {{ entry.note }}
                    </div>
                  </button>

                  <div v-if="libraryEntries.length === 0"
                    class="h-full flex items-center justify-center text-sm text-(--cs-text-secondary)">
                    {{ $t('curve_tool.no_library_items') }}
                  </div>
                </div>
              </div>

              <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/50 p-4 flex flex-col h-full">
                <div class="text-[13px] font-bold uppercase tracking-[0.18em] text-(--cs-text-secondary) shrink-0">
                  {{ selectedLibraryEntry ? selectedLibraryEntry.name : $t('curve_tool.library_title') }}
                </div>
                <div v-if="selectedLibraryEntry" class="mt-3 flex-1 min-h-0 overflow-y-auto pr-1">
                  <div class="flex flex-wrap items-center gap-2">
                    <span
                      class="inline-flex rounded-full border border-(--cs-border) bg-(--cs-bg-primary)/70 px-2 py-1 text-[10px] font-semibold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ curveKindLabel(selectedLibraryEntry.kind) }}
                    </span>
                    <span v-if="selectedLibraryEntrySubmitted"
                      class="inline-flex rounded-full px-2 py-1 text-[10px] font-semibold bg-emerald-500/12 text-emerald-400">
                      {{ $t('curve_tool.community_submitted_badge') }}
                    </span>

                  </div>
                  <div v-if="selectedLibraryEntry.submission?.authorName"
                    class="mt-3 rounded-xl  bg-(--cs-bg-primary)/35 ">
                    <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ $t('curve_tool.community_submit_author') }}
                    </div>
                    <div class="mt-1.5 text-sm text-(--cs-text-secondary) whitespace-pre-wrap break-words">
                      {{ selectedLibraryEntry.submission.authorName }}
                    </div>
                  </div>
                  <div class="mt-3 rounded-xl  bg-(--cs-bg-primary)/35 ">
                    <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ $t('curve_tool.library_note_label') }}
                    </div>
                    <div class="mt-1.5 text-sm text-(--cs-text-secondary) whitespace-pre-wrap break-words">
                      {{ selectedLibraryEntry.note || $t('curve_tool.library_note_empty') }}
                    </div>
                  </div>

                  <!-- Curve Preview Chart -->
                  <div v-if="selectedLocalCurveModel" class="mt-3">
                    <svg
                      class="h-36 w-full rounded-lg bg-[linear-gradient(180deg,rgba(79,140,255,0.04),transparent_95%),var(--cs-bg-primary)]"
                      viewBox="0 0 100 100" preserveAspectRatio="xMidYMid meet">
                      <defs>
                        <pattern id="local-preview-grid" :width="chartGridStep" :height="chartGridStep"
                          patternUnits="userSpaceOnUse">
                          <path :d="`M ${chartGridStep} 0 L 0 0 0 ${chartGridStep}`" fill="none"
                            stroke="var(--cs-grid-line)" stroke-width="0.35" />
                        </pattern>
                      </defs>
                      <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize"
                        :height="chartPlotSize" rx="2" fill="url(#local-preview-grid)" />
                      <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize"
                        :height="chartPlotSize" fill="none" stroke="var(--cs-border)" stroke-width="0.35"
                        opacity="0.55" />
                      
                      <!-- Diagonal Reference Line -->
                      <line :x1="svgX(0)" :y1="svgY(0)" :x2="svgX(100)" :y2="svgY(100)" stroke="var(--cs-border)" stroke-width="0.4" stroke-dasharray="1.5 1.5" opacity="0.5" />
                      
                      <!-- Curve Path -->
                      <path :d="curvePath(selectedLocalCurveModel)" fill="none" stroke="var(--cs-accent-blue)"
                        stroke-width="1.3" stroke-linecap="round" stroke-linejoin="round" />
                    </svg>
                  </div>
                </div>
                <div v-else class="mt-3 flex-1 text-sm text-(--cs-text-secondary)">
                  {{ $t('curve_tool.select_library_first') }}
                </div>

                <div data-library-action-grid="local"
                  class="mt-2 grid grid-cols-2 gap-1 border-t border-(--cs-border) pt-2">
                  <button data-gp-focusable data-library-action="local-load" @click="loadSelectedLibraryEntry"
                    :disabled="!selectedLibraryEntry" :class="libraryActionButtonClass">
                    <span class="flex items-center gap-2">
                      <Import class="h-4 w-4 shrink-0" />
                      <span>{{ $t('curve_tool.load_to_canvas') }}</span>
                    </span>
                  </button>
                  <button data-gp-focusable data-library-action="local-export" @click="exportSelectedLibraryEntry"
                    :disabled="!selectedLibraryEntry" :class="libraryActionButtonClass">
                    <span class="flex items-center gap-2">
                      <Download class="h-4 w-4 shrink-0" />
                      <span>{{ $t('curve_tool.export_library_entry') }}</span>
                    </span>
                  </button>
                  <button data-gp-focusable data-library-action="local-rename" @click="openLibraryRenameDialog"
                    :disabled="!selectedLibraryEntry" :class="libraryActionButtonClass">
                    <span class="flex items-center gap-2">
                      <Pencil class="h-4 w-4 shrink-0" />
                      <span>{{ $t('curve_tool.rename_library_title') }}</span>
                    </span>
                  </button>
                  <button data-gp-focusable data-library-action="local-note" @click="openLibraryNoteDialog"
                    :disabled="!selectedLibraryEntry" :class="libraryActionButtonClass">
                    <span class="flex items-center gap-2">
                      <Clipboard class="h-4 w-4 shrink-0" />
                      <span>{{ $t('curve_tool.edit_library_note_title') }}</span>
                    </span>
                  </button>
                  <button data-gp-focusable data-library-action="local-submit" @click="openCurveCommunitySubmitDialog"
                    :disabled="!canSubmitSelectedLibraryEntry" :class="libraryActionButtonClass">
                    <span class="flex items-center gap-2">
                      <Plus class="h-4 w-4 shrink-0" />
                      <span>{{ selectedLibraryEntrySubmitted ? $t('curve_tool.community_submitted_badge') :
                        $t('curve_tool.community_submit_action') }}</span>
                    </span>
                  </button>
                  <button data-gp-focusable data-library-action="local-delete" @click="deleteSelectedLibraryEntry"
                    :disabled="!selectedLibraryEntry" :class="libraryDangerActionButtonClass">
                    <span class="flex items-center gap-2">
                      <Trash2 class="h-4 w-4 shrink-0" />
                      <span>{{ $t('curve_tool.delete_library_title') }}</span>
                    </span>
                  </button>
                </div>
              </div>
            </div>

            <div v-else class="px-6 pb-4 grid grid-cols-1 lg:grid-cols-[minmax(0,1fr)_300px] gap-4">
              <div class="min-h-0 flex flex-col">
                <!-- Search and Filters -->
                <div class="flex flex-wrap items-center gap-2 mb-3 shrink-0">
                  <div class="relative flex-1 min-w-[200px]">
                    <Search class="absolute left-3 top-2.5 h-3.5 w-3.5 text-(--cs-text-secondary)" />
                    <input
                      v-model="remoteSearchQuery"
                      type="text"
                      :placeholder="$t('curve_tool.remote_library_search_placeholder')"
                      class="w-full pl-9 pr-3 py-1.5 text-xs rounded-lg border border-(--cs-border) bg-(--cs-bg-primary) text-(--cs-text-primary) focus:outline-none focus:border-(--cs-accent-blue) transition-colors"
                    />
                  </div>
                  <div class="flex items-center gap-2">
                    <CsSelect
                      v-model="remoteFilterKind"
                      :options="filterKindOptions"
                      size="md"
                      :zIndex="140"
                      class="min-w-[100px]"
                    />
                    <CsSelect
                      v-model="remoteFilterSource"
                      :options="filterSourceOptions"
                      size="md"
                      :zIndex="140"
                      class="min-w-[100px]"
                    />
                  </div>
                </div>

                <div class="min-h-[340px] max-h-[420px] overflow-y-auto space-y-2 pr-1">
                  <div v-if="remoteLibraryLoading"
                    class="h-full flex items-center justify-center text-sm text-(--cs-text-secondary)">
                    {{ $t('curve_tool.remote_library_loading') }}
                  </div>

                  <div v-else-if="remoteLibraryError"
                    class="rounded-xl border border-(--cs-accent-red)/30 bg-(--cs-accent-red)/10 px-4 py-4 text-sm text-(--cs-accent-red)">
                    {{ remoteLibraryError }}
                  </div>

                  <template v-if="!remoteLibraryLoading && filteredRemoteLibraryItems.length">
                    <button v-for="entry in filteredRemoteLibraryItems" :key="entry.remoteId" data-gp-focusable
                      @click="selectRemoteLibraryItem(entry.remoteId)" data-remote-library-entry-layout="compact"
                      class="w-full rounded-xl border px-3.5 py-2.5 text-left transition-colors cursor-pointer bg-(--cs-bg-primary)/50"
                      :class="remoteLibrarySelectedId === entry.remoteId
                        ? 'border-(--cs-accent-blue) bg-(--cs-accent-blue)/8'
                        : 'border-(--cs-border) hover:bg-(--cs-bg-card-hover)'">
                      <div class="flex items-start justify-between gap-3">
                        <div class="min-w-0 flex-1">
                          <div class="font-semibold text-sm text-(--cs-text-primary) truncate">{{ entry.name }}</div>
                          <div class="mt-1 text-[11px] text-(--cs-text-secondary) uppercase tracking-wider">
                            {{ curveKindLabel(entry.kind) }} | {{ entry.authorName }}
                          </div>
                        </div>
                        <span
                          class="shrink-0 rounded-full px-2 py-1 text-[10px] font-semibold uppercase tracking-[0.16em]"
                          :class="entry.source === 'official' ? 'bg-(--cs-accent-blue)/12 text-(--cs-accent-blue)' : 'bg-emerald-500/12 text-emerald-400'">
                          {{ entry.source === 'official' ? $t('curve_tool.remote_source_official') :
                            $t('curve_tool.remote_source_community') }}
                        </span>
                      </div>
                      <!-- <div class="mt-2 text-[11px] text-(--cs-text-secondary)">{{ entry.authorName }}</div> -->
                      <div v-if="entry.description || entry.note"
                        class="mt-1 text-xs text-(--cs-text-secondary) line-clamp-2 break-words">
                        {{ entry.description || entry.note }}
                      </div>
                    </button>
                  </template>

                  <div v-else-if="!remoteLibraryLoading"
                    class="h-full flex items-center justify-center text-sm text-(--cs-text-secondary)">
                    {{ $t('curve_tool.remote_library_empty') }}
                  </div>
                </div>
              </div>

              <div class="rounded-2xl border border-(--cs-border) bg-(--cs-bg-primary)/50 p-4 flex flex-col h-full">
                <div class="text-[11px] font-bold uppercase tracking-[0.18em] text-(--cs-text-secondary) shrink-0">
                  {{ selectedRemoteLibraryItem ? selectedRemoteLibraryItem.name :
                    $t('curve_tool.remote_library_title') }}
                </div>
                <div v-if="selectedRemoteLibraryItem" class="mt-3 flex-1 min-h-0 overflow-y-auto pr-1">
                  <div class="flex flex-wrap items-center gap-2">
                    <span
                      class="inline-flex rounded-full border border-(--cs-border) bg-(--cs-bg-primary)/70 px-2 py-1 text-[10px] font-semibold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ curveKindLabel(selectedRemoteLibraryItem.kind) }}
                    </span>
                    <span
                      class="inline-flex rounded-full px-2 py-1 text-[10px] font-semibold uppercase tracking-[0.16em]"
                      :class="selectedRemoteLibraryItem.source === 'official'
                        ? 'bg-(--cs-accent-blue)/12 text-(--cs-accent-blue)'
                        : 'bg-emerald-500/12 text-emerald-400'">
                      {{ selectedRemoteLibraryItem.source === 'official'
                        ? $t('curve_tool.remote_source_official')
                        : $t('curve_tool.remote_source_community') }}
                    </span>
                  </div>
                  <div v-if="selectedRemoteLibraryItem.authorName"
                    class="mt-3 rounded-xl  bg-(--cs-bg-primary)/35 ">
                    <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ $t('curve_tool.community_submit_author') }}
                    </div>
                    <div class="mt-1.5 text-sm text-(--cs-text-secondary) whitespace-pre-wrap break-words">
                      {{ selectedRemoteLibraryItem.authorName }}
                    </div>
                  </div>
                  <div class="mt-3 rounded-xl  bg-(--cs-bg-primary)/35 ">
                    <div class="text-[11px] font-bold uppercase tracking-[0.16em] text-(--cs-text-secondary)">
                      {{ $t('curve_tool.community_submit_description') }}
                    </div>
                    <div class="mt-1.5 text-sm text-(--cs-text-secondary) whitespace-pre-wrap break-words">
                      {{ selectedRemoteLibraryItem.description || selectedRemoteLibraryItem.note ||
                        $t('curve_tool.library_note_empty') }}
                    </div>
                  </div>

                  <!-- Curve Preview Chart -->
                  <div v-if="selectedRemoteCurveModel" class="mt-3">

                    <svg
                      class="h-36 w-full rounded-lg bg-[linear-gradient(180deg,rgba(79,140,255,0.04),transparent_95%),var(--cs-bg-primary)]"
                      viewBox="0 0 100 100" preserveAspectRatio="xMidYMid meet">
                      <defs>
                        <pattern id="remote-preview-grid" :width="chartGridStep" :height="chartGridStep"
                          patternUnits="userSpaceOnUse">
                          <path :d="`M ${chartGridStep} 0 L 0 0 0 ${chartGridStep}`" fill="none"
                            stroke="var(--cs-grid-line)" stroke-width="0.35" />
                        </pattern>
                      </defs>
                      <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize"
                        :height="chartPlotSize" rx="2" fill="url(#remote-preview-grid)" />
                      <rect :x="chartPadding.left" :y="chartPadding.top" :width="chartPlotSize"
                        :height="chartPlotSize" fill="none" stroke="var(--cs-border)" stroke-width="0.35"
                        opacity="0.55" />
                      
                      <!-- Diagonal Reference Line -->
                      <line :x1="svgX(0)" :y1="svgY(0)" :x2="svgX(100)" :y2="svgY(100)" stroke="var(--cs-border)" stroke-width="0.4" stroke-dasharray="1.5 1.5" opacity="0.5" />
                      
                      <!-- Curve Path -->
                      <path :d="curvePath(selectedRemoteCurveModel)" fill="none" stroke="var(--cs-accent-blue)"
                        stroke-width="1.3" stroke-linecap="round" stroke-linejoin="round" />
                    </svg>
                  </div>
                </div>
                <div v-else class="mt-3 flex-1 text-sm text-(--cs-text-secondary)">
                  {{ remoteLibraryLoading ? $t('curve_tool.remote_library_loading') :
                    $t('curve_tool.remote_library_empty') }}
                </div>

                <div data-library-action-grid="remote"
                  class="mt-4 grid grid-cols-2 gap-2 border-t border-(--cs-border) pt-4">
                  <button data-gp-focusable data-library-action="remote-import"
                    @click="importSelectedRemoteCurveToCanvas" :disabled="!selectedRemoteLibraryItem"
                    :class="libraryActionButtonClass">
                    <span class="flex items-center gap-2">
                      <Import class="h-4 w-4 shrink-0" />
                      <span>{{ $t('curve_tool.remote_library_import_to_canvas') }}</span>
                    </span>
                  </button>
                  <button data-gp-focusable data-library-action="remote-reload" @click="reloadRemoteLibrary"
                    :disabled="remoteLibraryLoading" :class="libraryActionButtonClass">
                    <span class="flex items-center gap-2">
                      <RefreshCw class="h-4 w-4 shrink-0" :class="{ 'animate-spin': remoteLibraryLoading }" />
                      <span>{{ $t('curve_tool.remote_library_reload') }}</span>
                    </span>
                  </button>
                </div>
              </div>
            </div>

            <div class="px-6 pb-6 flex justify-end">
              <button data-gp-focusable @click="closeLibraryManager"
                class="cs-btn-cancel px-4 py-2 text-sm rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors">
                {{ $t('dialog.cancel') }}
              </button>
            </div>
          </div>
        </div>
      </Transition>
    </Teleport>
  </div>
</template>

<script setup lang="ts">
import { computed, inject, nextTick, onBeforeUnmount, onMounted, reactive, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { PenTool, Plus, FolderOpen, ChevronDown, Minus, Eye, EyeOff, Trash2, Palette, Clipboard, Import, Download, Pencil, RefreshCw, Search } from 'lucide-vue-next'
import CsSelect from '../components/CsSelect.vue'
import CsTooltip from '../components/CsTooltip.vue'
import CsCheckbox from '../components/CsCheckbox.vue'
import { useTheme } from '../utils/themeManager'
import type {
  CurveKind,
  CurveLibraryEntry,
  CurveModel,
  CurveSubmissionRow,
  CurveTransferExportFileRequest,
  CurvePoint,
  CurveTransferExportFileResult,
  CurveTransferFormatId,
  CurveTransferFormatOption,
  CurveTransferMode,
  CurveTransferScope,
  RemoteCurveLibraryItem,
} from '../types/curveTool'
import { computeCurveChartTooltipAnchor } from '../utils/curveToolChartTooltip'
import { clientPointToCurveChartPoint, findHoveredPolylinePoint } from '../utils/curveToolHover'
import {
  buildCanvasCurveFromRemoteItem,
  buildCompensationPreview,
  buildCurveCompositionPreview,
  buildCurveTransferClipboardText,
  buildCurveTransferExportFile,
  CURVE_COLOR_PALETTE,
  DEFAULT_REMOTE_CURVE_LIBRARY_URL,
  applyDeadzoneToPolyline,
  clamp,
  clampSignedDeadzone,
  cloneCurve,
  clonePoint,
  convertBezierToPolyline,
  convertPolylineToBezier,
  createCurveLibraryEntry,
  createDefaultBezier,
  createDefaultPolyline,
  generateCompensationCurve,
  generateComposedCurve,
  getCurveEditorPoints,
  getCurvePointCount,
  getCurveTransferFormatOptions,
  importCurveLibraryEntriesFromFileText,
  innerDeadzoneToPoint,
  loadCurveLibrary,
  loadRemoteCurveLibraryUrl,
  loadCurveToolSession,
  parseRemoteCurveLibraryItems,
  normalizeBezierControlPoints,
  normalizePolylinePoints,
  outerDeadzoneToPoint,
  pointToInnerDeadzone,
  pointToOuterDeadzone,
  polylinePointCount,
  projectPolylinePointsOntoBezier,
  roundBezierControlPointsToIntegers,
  roundPolylinePointsToIntegers,
  roundValue,
  sampleBezierAtX,
  saveCurveLibrary,
  saveCurveToolSession,
} from '../utils/curveTool'
import {
  applySuccessfulCurveSubmission,
  buildCurveSubmissionInsertBody,
  CURVE_COMMUNITY_SUPABASE_ANON_KEY,
  CURVE_COMMUNITY_SUPABASE_URL,
  mapApprovedCommunitySubmissionToRemoteItem,
  mergeRemoteCurveLibrarySources,
} from '../utils/curveToolCommunity.ts'

type DragType = 'bezier-p1' | 'bezier-p2' | 'polyline-point' | 'polyline-first-endpoint' | 'polyline-last-endpoint'
type ModalType =
  | ''
  | 'create'
  | 'create-polyline'
  | 'convert'
  | 'fit-bezier'
  | 'compose'
  | 'compensate'
  | 'rename-library'
  | 'edit-library-note'
  | 'save-library-choice'
  | 'curve-community-submit'
  | 'curve-transfer'
  | 'color-picker'
  | 'bind-bezier'
  | 'points-editor'

interface DragState {
  curveId: string
  type: DragType
  pointIndex?: number
  axisLock?: 'x' | 'y'
  startPoint?: CurvePoint
}

type PointEditorRow =
  | {
    key: string
    label: string
    point: CurvePoint
    kind: 'polyline'
    index: number
    editableX: boolean
    editableY: boolean
    removable?: boolean
  }
  | {
    key: string
    label: 'P1' | 'P2'
    point: CurvePoint
    kind: 'bezier'
    handle: 'p1' | 'p2'
    editableX: true
    editableY: true
    removable?: false
  }

const { t } = useI18n()
const toast = inject<any>('toast', null)
const confirmDialog = inject<any>('confirm', null)
const { bgImage, glassEnabled, glassOpacity, glassBlur } = useTheme()

const colorPalette = CURVE_COLOR_PALETTE
const gridTicks = Array.from({ length: 11 }, (_, index) => index * 10)
const defaultPolylinePointCount = 8
const maxPolylinePointCount = 128
const deadzoneStep = 1
const endpointAxisLockThreshold = 3
const polylinePointTooltipHitRadius = 2.25
const libraryActionButtonClass =
  'w-full rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2.5 text-left text-sm font-semibold text-(--cs-text-primary) transition-colors hover:bg-(--cs-bg-card-hover) disabled:cursor-not-allowed disabled:opacity-40'
const libraryDangerActionButtonClass =
  'w-full rounded-xl border border-(--cs-border) bg-(--cs-bg-primary) px-3 py-2.5 text-left text-sm font-semibold text-(--cs-accent-red) transition-colors hover:bg-(--cs-accent-red)/10 disabled:cursor-not-allowed disabled:opacity-40'
const chartPadding = Object.freeze({
  top: 4,
  right: 4,
  bottom: 8,
  left: 8,
})
const chartPlotSize = 100 - chartPadding.left - chartPadding.right
const chartGridStep = chartPlotSize / 10
const chartBottom = 100 - chartPadding.bottom
const chartRight = chartPadding.left + chartPlotSize

const curves = ref<CurveModel[]>([])
const libraryEntries = ref<CurveLibraryEntry[]>([])
const libraryTab = ref<'local' | 'remote'>('local')
const selectedCurveId = ref('')
const selectedLibraryId = ref('')
const remoteLibraryItems = ref<RemoteCurveLibraryItem[]>([])
const remoteLibraryLoading = ref(false)
const remoteLibraryError = ref('')
const remoteLibrarySelectedId = ref('')
const remoteLibraryUrl = ref(DEFAULT_REMOTE_CURVE_LIBRARY_URL)
const remoteSearchQuery = ref('')
const remoteFilterKind = ref<'all' | 'bezier' | 'polyline'>('all')
const remoteFilterSource = ref<'all' | 'official' | 'community'>('all')
const svgRef = ref<SVGSVGElement | null>(null)
const chartTooltipContainerRef = ref<HTMLDivElement | null>(null)
const curveTransferInputRef = ref<HTMLInputElement | null>(null)
const curveTransferTextContent = ref('')
const hoverPoint = ref<CurvePoint | null>(null)
const selectedPointInfo = ref<CurvePoint | null>(null)
const dragState = ref<DragState | null>(null)
const libraryModalOpen = ref(false)

const activeModal = ref<ModalType>('')
const modalCreateKind = ref<CurveKind>('bezier')
const modalPointCount = ref(defaultPolylinePointCount)
const modalRoundValues = ref(false)
const modalName = ref('')
const modalNote = ref('')
const modalAuthorName = ref('')
const modalBindBezierId = ref('')
const modalFirstId = ref('')
const modalSecondId = ref('')
const modalSourceId = ref('')
const modalTargetId = ref('')
const pendingLibraryEntryId = ref('')
const curveCommunitySubmitting = ref(false)
const polylineBezierBindings = ref<Record<string, string>>({})
const curveTransferState = reactive<{
  mode: CurveTransferMode
  scope: CurveTransferScope
  formatId: CurveTransferFormatId
}>({
  mode: 'export',
  scope: 'selected-curve',
  formatId: 'controllermeta',
})
let hoverFrameId: number | null = null
let dragFrameId: number | null = null
let pendingHoverPoint: CurvePoint | null = null
let pendingDragPoint: CurvePoint | null = null
let dragChartRect: DOMRect | null = null
let sessionReady = false

const selectedCurve = computed(() => curves.value.find((curve) => curve.id === selectedCurveId.value) ?? null)
const selectedLibraryEntry = computed(() => libraryEntries.value.find((entry) => entry.id === selectedLibraryId.value) ?? null)
const selectedLocalCurveModel = computed<CurveModel | null>(() => {
  if (!selectedLibraryEntry.value?.curve) return null
  try {
    const curve = cloneCurve(selectedLibraryEntry.value.curve)
    syncPolylinePreview(curve)
    return curve
  } catch (e) {
    console.error(e)
    return null
  }
})
const selectedLibraryEntrySubmitted = computed(() => selectedLibraryEntry.value?.submission?.status === 'submitted')
const selectedRemoteLibraryItem = computed(
  () => remoteLibraryItems.value.find((entry) => entry.remoteId === remoteLibrarySelectedId.value) ?? null,
)
const selectedRemoteCurveModel = computed<CurveModel | null>(() => {
  if (!selectedRemoteLibraryItem.value) return null
  try {
    const curve = buildCanvasCurveFromRemoteItem(selectedRemoteLibraryItem.value, 'var(--cs-accent-blue)')
    syncPolylinePreview(curve)
    return curve
  } catch (e) {
    console.error(e)
    return null
  }
})
const filteredRemoteLibraryItems = computed(() => {
  const query = remoteSearchQuery.value.trim().toLowerCase()
  return remoteLibraryItems.value.filter((item) => {
    if (query) {
      const matchName = item.name?.toLowerCase().includes(query)
      const matchAuthor = item.authorName?.toLowerCase().includes(query)
      const matchDesc = (item.description || item.note || '').toLowerCase().includes(query)
      if (!matchName && !matchAuthor && !matchDesc) {
        return false
      }
    }
    if (remoteFilterKind.value !== 'all' && item.kind !== remoteFilterKind.value) {
      return false
    }
    if (remoteFilterSource.value !== 'all' && item.source !== remoteFilterSource.value) {
      return false
    }
    return true
  })
})

const filterKindOptions = computed(() => [
  { value: 'all', label: t('curve_tool.remote_library_filter_kind_all') },
  { value: 'bezier', label: t('curve_tool.kind_bezier') },
  { value: 'polyline', label: t('curve_tool.kind_polyline') },
])

const filterSourceOptions = computed(() => [
  { value: 'all', label: t('curve_tool.remote_library_filter_source_all') },
  { value: 'official', label: t('curve_tool.remote_source_official') },
  { value: 'community', label: t('curve_tool.remote_source_community') },
])

watch(filteredRemoteLibraryItems, (newItems) => {
  if (newItems.length > 0) {
    const exists = newItems.some((item) => item.remoteId === remoteLibrarySelectedId.value)
    if (!exists) {
      remoteLibrarySelectedId.value = newItems[0].remoteId
    }
  } else {
    remoteLibrarySelectedId.value = ''
  }
})

const matchedLibraryEntryByPendingId = computed(
  () => libraryEntries.value.find((entry) => entry.id === pendingLibraryEntryId.value) ?? null,
)
const visibleCurves = computed(() => curves.value.filter((curve) => curve.visible))
const bindableBezierOptions = computed(() =>
  curves.value
    .filter((curve) => curve.kind === 'bezier' && !!curve.bezier)
    .map((curve) => ({
      value: curve.id,
      label: `${curve.name} · ${curveKindLabel(curve.kind)}`,
      color: curve.color,
    })),
)
const selectedCurvePointCount = computed(() => getCurvePointCount(selectedCurve.value))
const selectedPolylinePreviewPoints = computed(() =>
  selectedCurve.value?.kind === 'polyline' ? previewPolylinePoints(selectedCurve.value) : [],
)
const selectedCurveBindingBezier = computed(() => {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline') return null
  const bezierId = polylineBezierBindings.value[selectedCurve.value.id]
  return curves.value.find((curve) => curve.id === bezierId && curve.kind === 'bezier' && !!curve.bezier) ?? null
})
const isSelectedPolylineBezierBound = computed(() => !!selectedCurveBindingBezier.value)
const selectedCurveHasPointList = computed(() => (selectedCurvePointCount.value ?? 0) > 0)
const canRoundSelectedCurvePoints = computed(() => {
  if (!selectedCurve.value) return false
  if (selectedCurve.value.kind === 'polyline') return !isSelectedPolylineBezierBound.value
  return !!selectedCurve.value.bezier
})
const selectedCurvePointEditorRows = computed<PointEditorRow[]>(() => {
  if (!selectedCurve.value) return []

  if (selectedCurve.value.kind === 'bezier') {
    return getCurveEditorPoints(selectedCurve.value).map((point, index) => {
      const handle = index === 0 ? 'p1' : 'p2'
      return {
        key: `${selectedCurve.value!.id}-${handle}`,
        label: handle === 'p1' ? 'P1' : 'P2',
        point,
        kind: 'bezier',
        handle,
        editableX: true,
        editableY: true,
      }
    })
  }

  const points = basePolylinePoints(selectedCurve.value)
  const canRemove = points.length > 2
  return points.map((point, index) => {
    const editable = isEditablePolylinePoint(index, points.length)
    return {
      key: `${selectedCurve.value!.id}-point-${index}`,
      label: `#${index}`,
      point,
      kind: 'polyline',
      index,
      editableX: editable,
      editableY: !isSelectedPolylineBezierBound.value && editable,
      removable: editable && canRemove,
    }
  })
})
const hoveredPolylinePoint = computed(() => {
  if (dragState.value || selectedCurve.value?.kind !== 'polyline') return null
  return findHoveredPolylinePoint(selectedPolylinePreviewPoints.value, hoverPoint.value, polylinePointTooltipHitRadius)
})
const hoveredPolylineTooltipAnchor = computed(() => {
  if (!hoveredPolylinePoint.value || !chartTooltipContainerRef.value) return null
  return computeCurveChartTooltipAnchor({
    x: svgX(hoveredPolylinePoint.value.point.x),
    y: svgY(hoveredPolylinePoint.value.point.y),
  }, {
    width: chartTooltipContainerRef.value.clientWidth,
    height: chartTooltipContainerRef.value.clientHeight,
  })
})
const compensationPreviewSource = computed(() => curves.value.find((curve) => curve.id === modalSourceId.value) ?? null)
const compensationPreviewTarget = computed(() => curves.value.find((curve) => curve.id === modalTargetId.value) ?? null)
const compositionPreviewFirst = computed(() => curves.value.find((curve) => curve.id === modalFirstId.value) ?? null)
const compositionPreviewSecond = computed(() => curves.value.find((curve) => curve.id === modalSecondId.value) ?? null)
const compositionPreview = computed(() => {
  if (activeModal.value !== 'compose') return null
  if (!compositionPreviewFirst.value || !compositionPreviewSecond.value) return null
  if (compositionPreviewFirst.value.id === compositionPreviewSecond.value.id || modalPointCount.value < 2) return null
  return buildCurveCompositionPreview(compositionPreviewFirst.value, compositionPreviewSecond.value, modalPointCount.value)
})
const compensationPreview = computed(() => {
  if (activeModal.value !== 'compensate') return null
  if (!compensationPreviewSource.value || !compensationPreviewTarget.value) return null
  if (compensationPreviewSource.value.id === compensationPreviewTarget.value.id || modalPointCount.value < 2) return null
  return buildCompensationPreview(
    compensationPreviewSource.value,
    compensationPreviewTarget.value,
    modalPointCount.value,
    400,
    modalRoundValues.value,
  )
})
const curveTransferFormatOptions = computed<CurveTransferFormatOption[]>(() =>
  getCurveTransferFormatOptions({
    mode: curveTransferState.mode,
    scope: curveTransferState.scope,
  }).map((option) => ({
    ...option,
    label: curveTransferFormatLabel(option.id),
  })),
)
const curveTransferFormatSelectOptions = computed(() =>
  curveTransferFormatOptions.value.map((option) => ({
    value: option.id,
    label: option.label,
  })),
)
const selectedCurveTransferFormat = computed(
  () => curveTransferFormatOptions.value.find((option) => option.id === curveTransferState.formatId) ?? curveTransferFormatOptions.value[0] ?? null,
)
const curveTransferScopeLabel = computed(() => curveTransferScopeLabelText(curveTransferState.scope))
const curveTransferOperationLabel = computed(() => curveTransferOperationLabelText(curveTransferState.mode))
const curveTransferTargetKind = computed<CurveKind | 'mixed' | null>(() => {
  switch (curveTransferState.scope) {
    case 'selected-curve':
      return selectedCurve.value?.kind ?? null
    case 'library-entry':
      return selectedLibraryEntry.value?.kind ?? null
    case 'library-bundle':
    case 'library-import':
      return 'mixed'
    default:
      return null
  }
})
const curveTransferTargetKindLabel = computed(() => curveTransferTargetKindText(curveTransferTargetKind.value))
const curveTransferSupportedKindLabel = computed(() =>
  selectedCurveTransferFormat.value?.supportedCurveKinds.map((kind) => curveKindLabel(kind)).join(', ') || '--',
)
const curveTransferExtensionsLabel = computed(() =>
  selectedCurveTransferFormat.value?.fileExtensions.join(', ') || '--',
)
const curveTransferCompatibilityIsBlocking = computed(() => {
  if (curveTransferState.mode !== 'export') {
    return false
  }

  const format = selectedCurveTransferFormat.value
  const targetKind = curveTransferTargetKind.value
  if (!format || !targetKind || targetKind === 'mixed') {
    return false
  }

  if (format.id === 'leadjoy-json' && targetKind === 'bezier') return false
  if (format.id === 'dse-csv' && targetKind === 'bezier') return false

  return !format.supportedCurveKinds.includes(targetKind)
})
const curveTransferCompatibilityIsHint = computed(() => {
  if (curveTransferState.mode !== 'export') return false
  const format = selectedCurveTransferFormat.value
  const targetKind = curveTransferTargetKind.value
  if (!format || !targetKind || targetKind === 'mixed') return false

  return (
    (format.id === 'leadjoy-json' && targetKind === 'bezier') ||
    (format.id === 'dse-csv' && targetKind === 'bezier')
  )
})
const curveTransferCompatibilityMessage = computed(() => {
  const format = selectedCurveTransferFormat.value
  const targetKind = curveTransferTargetKind.value

  if (format && targetKind && targetKind !== 'mixed') {
    if (format.id === 'leadjoy-json' && targetKind === 'bezier') {
      return t('curve_tool.transfer_compatibility_bezier_auto_convert', { points: 8 })
    }

    if (format.id === 'dse-csv' && targetKind === 'bezier') {
      return t('curve_tool.transfer_compatibility_bezier_auto_convert', { points: 100 })
    }
  }

  if (curveTransferCompatibilityIsBlocking.value && format && targetKind && targetKind !== 'mixed') {
    return t('curve_tool.transfer_compatibility_kind_unsupported', {
      format: format.label,
      supportedKinds: format.supportedCurveKinds.map((kind) => curveKindLabel(kind)).join(', '),
      targetKind: curveKindLabel(targetKind),
    })
  }

  return t('curve_tool.transfer_compatibility_ready')
})
const curveTransferFileAccept = computed(() => selectedCurveTransferFormat.value?.fileExtensions.join(',') || '.json')
const curveTransferIsBundleExport = computed(
  () => curveTransferState.mode === 'export' && curveTransferState.scope === 'library-bundle',
)
const curveTransferScopeReady = computed(() => {
  switch (curveTransferState.scope) {
    case 'selected-curve':
      return !!selectedCurve.value
    case 'library-entry':
      return !!selectedLibraryEntry.value
    case 'library-bundle':
      return libraryEntries.value.length > 0
    case 'library-import':
    case 'current-layer':
      return true
    default:
      return false
  }
})
const canSubmitSelectedLibraryEntry = computed(() => !!selectedLibraryEntry.value && !selectedLibraryEntrySubmitted.value)
const polylineBezierFitPreview = computed(() => {
  if (activeModal.value !== 'fit-bezier') return null
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline') return null

  const result = convertPolylineToBezier(selectedCurve.value)
  const fittedPoints: CurvePoint[] = []

  for (let index = 0; index <= 200; index += 1) {
    const x = roundValue((100 / 200) * index)
    fittedPoints.push({
      x,
      y: sampleBezierAtX(result.bezier, x),
    })
  }

  return {
    ...result,
    sourcePoints: basePolylinePoints(selectedCurve.value),
    fittedPoints,
  }
})
const canAddSelectedPolylinePoint = computed(
  () => selectedCurve.value?.kind === 'polyline' && (selectedCurvePointCount.value ?? 0) < maxPolylinePointCount,
)
const canRemoveSelectedPolylinePoint = computed(
  () => selectedCurve.value?.kind === 'polyline' && (selectedCurvePointCount.value ?? 0) > 2,
)
const curveOptions = computed(() =>
  curves.value.map((curve) => ({
    value: curve.id,
    label: `${curve.name} · ${curveKindLabel(curve.kind)}`,
    color: curve.color,
  })),
)
const createCurveKindOptions = computed(() => [
  {
    value: 'bezier' as const,
    label: t('curve_tool.kind_bezier'),
    description: t('curve_tool.create_bezier_desc'),
  },
  {
    value: 'polyline' as const,
    label: t('curve_tool.kind_polyline'),
    description: t('curve_tool.create_polyline_desc'),
  },
])
const bezierCurveRuntimeSignature = computed(() =>
  curves.value
    .filter((curve) => curve.kind === 'bezier' && !!curve.bezier)
    .map((curve) => `${curve.id}:${curve.bezier!.p1.x}:${curve.bezier!.p1.y}:${curve.bezier!.p2.x}:${curve.bezier!.p2.y}`)
    .join('|'),
)

watch(selectedCurveId, () => {
  scheduleHoverPoint(null)
  if (activeModal.value === 'color-picker' || activeModal.value === 'bind-bezier') {
    activeModal.value = ''
  }
})

watch(bezierCurveRuntimeSignature, () => {
  if (!Object.keys(polylineBezierBindings.value).length) return
  refreshBoundPolylinesFromBezier()
})

const glassActive = computed(() => glassEnabled.value && !!bgImage.value)
const modalStyle = computed(() => {
  if (!glassActive.value) return {}
  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  return {
    background: `rgba(var(--cs-card-rgb), ${glassOpacity.value})`,
    backdropFilter: `blur(${glassBlur.value}px) saturate(1.4)`,
    WebkitBackdropFilter: `blur(${glassBlur.value}px) saturate(1.4)`,
    borderColor: isLight ? 'rgba(0, 0, 0, 0.08)' : 'rgba(255, 255, 255, 0.12)',
  }
})

const modalWidthClass = computed(() => {
  if (activeModal.value === 'points-editor') return 'max-w-3xl'
  if (activeModal.value === 'compensate' || activeModal.value === 'compose') return 'w-[calc(100%-2rem)] max-w-xl'
  if (activeModal.value === 'fit-bezier') return 'max-w-4xl'
  if (activeModal.value === 'curve-transfer') return 'max-w-4xl'
  return 'max-w-lg'
})

const modalTitle = computed(() => {
  switch (activeModal.value) {
    case 'create':
      return t('curve_tool.create_curve_title')
    case 'create-polyline':
      return t('curve_tool.create_polyline_title')
    case 'convert':
      return t('curve_tool.convert_title')
    case 'fit-bezier':
      return t('curve_tool.fit_bezier_title')
    case 'compose':
      return t('curve_tool.composition_title')
    case 'compensate':
      return t('curve_tool.compensation_title')
    case 'rename-library':
      return t('curve_tool.rename_library_title')
    case 'edit-library-note':
      return t('curve_tool.edit_library_note_title')
    case 'save-library-choice':
      return t('curve_tool.save_library_choice_title')
    case 'curve-community-submit':
      return t('curve_tool.community_submit_title')
    case 'curve-transfer':
      return t('curve_tool.transfer_title')
    case 'color-picker':
      return t('curve_tool.color_picker_title')
    case 'bind-bezier':
      return t('curve_tool.bind_bezier_title')
    case 'points-editor':
      return t('curve_tool.point_editor_title')
    default:
      return ''
  }
})

const modalDescription = computed(() => {
  switch (activeModal.value) {
    case 'create':
      return t('curve_tool.create_curve_desc')
    case 'create-polyline':
      return t('curve_tool.create_polyline_desc')
    case 'convert':
      return t('curve_tool.convert_desc')
    case 'fit-bezier':
      return t('curve_tool.fit_bezier_desc')
    case 'compose':
      return t('curve_tool.composition_desc')
    case 'compensate':
      return t('curve_tool.compensation_desc')
    case 'rename-library':
      return t('curve_tool.rename_library_desc')
    case 'edit-library-note':
      return t('curve_tool.edit_library_note_desc')
    case 'save-library-choice':
      return t('curve_tool.save_library_choice_desc')
    case 'curve-community-submit':
      return t('curve_tool.community_submit_desc')
    case 'curve-transfer':
      return curveTransferState.mode === 'import' ? t('curve_tool.transfer_import_desc') : t('curve_tool.transfer_export_desc')
    case 'color-picker':
      return t('curve_tool.color_picker_desc')
    case 'bind-bezier':
      return t('curve_tool.bind_bezier_desc')
    case 'points-editor':
      return t('curve_tool.point_editor_desc')
    default:
      return ''
  }
})

const modalPrimaryActionLabel = computed(() => {
  if (activeModal.value === 'curve-community-submit') {
    return curveCommunitySubmitting.value ? t('curve_tool.community_submit_submitting') : t('curve_tool.community_submit_confirm')
  }

  if (activeModal.value === 'curve-transfer') {
    return curveTransferState.mode === 'import'
      ? t('curve_tool.transfer_choose_file')
      : t('curve_tool.transfer_export_action')
  }

  return t('dialog.confirm')
})

const canSubmitModal = computed(() => {
  switch (activeModal.value) {
    case 'create':
      return modalCreateKind.value === 'bezier' || modalCreateKind.value === 'polyline'
    case 'create-polyline':
      return modalPointCount.value >= 2
    case 'convert':
      return modalPointCount.value >= 2 && modalName.value.trim().length > 0
    case 'fit-bezier':
      return modalName.value.trim().length > 0 && !!polylineBezierFitPreview.value
    case 'compose':
      return (
        modalPointCount.value >= 2 &&
        modalName.value.trim().length > 0 &&
        !!compositionPreview.value
      )
    case 'compensate':
      return (
        modalPointCount.value >= 2 &&
        modalName.value.trim().length > 0 &&
        modalSourceId.value.length > 0 &&
        modalTargetId.value.length > 0 &&
        modalSourceId.value !== modalTargetId.value
      )
    case 'rename-library':
      return modalName.value.trim().length > 0
    case 'edit-library-note':
      return true
    case 'save-library-choice':
      return false
    case 'curve-community-submit':
      return (
        !curveCommunitySubmitting.value &&
        !!selectedLibraryEntry.value &&
        !selectedLibraryEntrySubmitted.value &&
        modalName.value.trim().length > 0 &&
        modalAuthorName.value.trim().length > 0 &&
        modalNote.value.trim().length > 0
      )
    case 'curve-transfer':
      return !!selectedCurveTransferFormat.value && curveTransferScopeReady.value && !curveTransferCompatibilityIsBlocking.value
    case 'color-picker':
      return true
    case 'bind-bezier':
      return (
        selectedCurve.value?.kind === 'polyline' &&
        modalBindBezierId.value.length > 0 &&
        bindableBezierOptions.value.some((option) => option.value === modalBindBezierId.value)
      )
    case 'points-editor':
      return true
    default:
      return false
  }
})

onMounted(() => {
  libraryEntries.value = loadCurveLibrary()
  libraryEntries.value.forEach((entry) => syncPolylinePreview(entry.curve))

  const savedSession = loadCurveToolSession()
  if (savedSession) {
    savedSession.curves.forEach((curve) => syncPolylinePreview(curve))
    curves.value = savedSession.curves
    selectedCurveId.value = savedSession.selectedCurveId
  } else {
    const initialCurve = createDefaultBezier(nextCurveName('bezier'), nextCurveColor())
    syncPolylinePreview(initialCurve)
    curves.value = [initialCurve]
    selectedCurveId.value = initialCurve.id
  }
  sessionReady = true

  window.addEventListener('pointermove', handleWindowPointerMove)
  window.addEventListener('pointerup', handleWindowPointerUp)
  window.addEventListener('keydown', handleWindowKeyDown)
})

onBeforeUnmount(() => {
  window.removeEventListener('pointermove', handleWindowPointerMove)
  window.removeEventListener('pointerup', handleWindowPointerUp)
  window.removeEventListener('keydown', handleWindowKeyDown)
  if (hoverFrameId !== null) {
    cancelAnimationFrame(hoverFrameId)
  }
  if (dragFrameId !== null) {
    cancelAnimationFrame(dragFrameId)
  }
})

watch(
  [curves, selectedCurveId],
  ([nextCurves, nextSelectedCurveId]) => {
    if (!sessionReady) return
    saveCurveToolSession({
      curves: nextCurves,
      selectedCurveId: nextSelectedCurveId || nextCurves[0]?.id || '',
    })
  },
  { deep: true },
)

function nextCurveColor() {
  return colorPalette[curves.value.length % colorPalette.length]
}

function nextCurveName(kind: CurveKind, _pointCount = defaultPolylinePointCount) {
  const count = curves.value.filter((curve) => curve.kind === kind).length + 1
  if (kind === 'bezier') {
    return `${t('curve_tool.kind_bezier')} ${count}`
  }
  return `${t('curve_tool.kind_polyline')} ${count}`
}

function curveKindLabel(kind: CurveKind) {
  return kind === 'bezier' ? t('curve_tool.kind_bezier') : t('curve_tool.kind_polyline')
}

function curveTransferFormatLabel(formatId: CurveTransferFormatId) {
  switch (formatId) {
    case 'controllermeta':
      return t('curve_tool.transfer_format_controllermeta')
    case 'dse-csv':
      return t('curve_tool.transfer_format_dse_csv')
    case 'leadjoy-json':
      return t('curve_tool.transfer_format_leadjoy_json')
    default:
      return t('curve_tool.transfer_unknown')
  }
}

function curveTransferOperationLabelText(mode: CurveTransferMode) {
  return mode === 'import' ? t('curve_tool.transfer_mode_import') : t('curve_tool.transfer_mode_export')
}

function curveTransferScopeLabelText(scope: CurveTransferScope) {
  switch (scope) {
    case 'selected-curve':
      return t('curve_tool.transfer_scope_selected_curve')
    case 'library-entry':
      return t('curve_tool.transfer_scope_library_entry')
    case 'library-bundle':
      return t('curve_tool.transfer_scope_library_bundle')
    case 'library-import':
      return t('curve_tool.transfer_scope_library_import')
    case 'current-layer':
      return t('curve_tool.transfer_scope_current_layer')
    default:
      return t('curve_tool.transfer_unknown')
  }
}

function curveTransferTargetKindText(kind: CurveKind | 'mixed' | null) {
  if (!kind) {
    return t('curve_tool.transfer_unknown')
  }

  return kind === 'mixed' ? t('curve_tool.transfer_kind_mixed') : curveKindLabel(kind)
}

function sourceLabel(curve: CurveModel) {
  switch (curve.sourceMeta.kind) {
    case 'conversion':
      return t('curve_tool.source_conversion')
    case 'compensation':
      return t('curve_tool.source_compensation')
    case 'composition':
      return t('curve_tool.source_composition')
    case 'library':
      return t('curve_tool.source_library')
    case 'remote-library':
      return t('curve_tool.source_remote_library')
    default:
      return t('curve_tool.source_manual')
  }
}

function svgX(x: number) {
  return chartPadding.left + (x / 100) * chartPlotSize
}

function svgY(y: number) {
  return chartBottom - (y / 100) * chartPlotSize
}

function pointToSvg(point: CurvePoint) {
  return `${svgX(point.x)},${svgY(point.y)}`
}

function pointsPath(points: CurvePoint[]) {
  return points.length ? `M ${points.map(pointToSvg).join(' L ')}` : ''
}

function clampDeadzoneValue(value: number) {
  return clampSignedDeadzone(value)
}

function basePolylinePoints(curve: CurveModel) {
  if (curve.kind !== 'polyline') return []
  return getCurveEditorPoints(curve)
}

function previewPolylinePoints(curve: CurveModel) {
  if (curve.kind !== 'polyline') return []
  return curve.points?.length ? curve.points.map(clonePoint) : []
}

function getBoundBezierCurve(polylineId: string) {
  const bezierId = polylineBezierBindings.value[polylineId]
  if (!bezierId) return null
  return curves.value.find((curve) => curve.id === bezierId && curve.kind === 'bezier' && !!curve.bezier) ?? null
}

function isPolylineBezierBound(curve: CurveModel | null | undefined) {
  return !!curve && curve.kind === 'polyline' && !!getBoundBezierCurve(curve.id)
}

function setProjectedPolylinePoints(curve: CurveModel, bezierCurve: CurveModel, sourcePoints?: CurvePoint[]) {
  if (curve.kind !== 'polyline' || bezierCurve.kind !== 'bezier' || !bezierCurve.bezier) return false
  const projected = projectPolylinePointsOntoBezier(sourcePoints ?? basePolylinePoints(curve), bezierCurve.bezier)
  curve.innerDeadzone = 0
  curve.outerDeadzone = 0
  curve.basePoints = projected.map(clonePoint)
  curve.points = projected.map(clonePoint)
  return true
}

function syncBoundPolylinePreview(curve: CurveModel, sourcePoints?: CurvePoint[]) {
  if (curve.kind !== 'polyline') return false
  const bezierCurve = getBoundBezierCurve(curve.id)
  if (!bezierCurve) return false
  return setProjectedPolylinePoints(curve, bezierCurve, sourcePoints)
}

function syncPolylinePreview(curve: CurveModel) {
  if (curve.kind !== 'polyline') return
  if (syncBoundPolylinePreview(curve)) return
  const base = basePolylinePoints(curve)
  curve.basePoints = base.map(clonePoint)
  curve.points = applyDeadzoneToPolyline(base, curve.innerDeadzone, curve.outerDeadzone, curve.deadzoneAdjustMode)
}

function removePolylineBezierBinding(polylineId: string) {
  if (!(polylineId in polylineBezierBindings.value)) return false
  const nextBindings = { ...polylineBezierBindings.value }
  delete nextBindings[polylineId]
  polylineBezierBindings.value = nextBindings
  return true
}

function removeBindingsPointingToBezier(bezierId: string) {
  let removedCount = 0
  const nextBindings = { ...polylineBezierBindings.value }

  Object.entries(nextBindings).forEach(([polylineId, targetBezierId]) => {
    if (targetBezierId !== bezierId) return
    delete nextBindings[polylineId]
    removedCount += 1
  })

  if (removedCount > 0) {
    polylineBezierBindings.value = nextBindings
  }

  return removedCount
}

function refreshBoundPolylinesFromBezier() {
  const availableCurveIds = new Set(curves.value.map((curve) => curve.id))
  const stalePolylineIds: string[] = []

  Object.entries(polylineBezierBindings.value).forEach(([polylineId, bezierId]) => {
    if (!availableCurveIds.has(polylineId) || !availableCurveIds.has(bezierId)) {
      stalePolylineIds.push(polylineId)
      return
    }

    mutateCurveInPlace(polylineId, (curve) => {
      if (curve.kind !== 'polyline') return
      if (!syncBoundPolylinePreview(curve)) return
      curve.updatedAt = new Date().toISOString()
    })
  })

  if (!stalePolylineIds.length) return

  const nextBindings = { ...polylineBezierBindings.value }
  stalePolylineIds.forEach((polylineId) => {
    delete nextBindings[polylineId]
  })
  polylineBezierBindings.value = nextBindings
}

function canDragPolylinePoint(curve: CurveModel, index: number) {
  if (curve.kind !== 'polyline') return false
  const pointCount = basePolylinePoints(curve).length
  if (isPolylineBezierBound(curve)) {
    return isEditablePolylinePoint(index, pointCount)
  }
  return index === 0 || index === pointCount - 1 || isEditablePolylinePoint(index, pointCount)
}

function constrainEndpointPoint(point: CurvePoint, drag: DragState, endpoint: 'first' | 'last') {
  const startPoint = drag.startPoint ?? point
  const deltaX = Math.abs(point.x - startPoint.x)
  const deltaY = Math.abs(point.y - startPoint.y)
  const movement = Math.hypot(deltaX, deltaY)

  const candidateAxis =
    endpoint === 'first'
      ? point.y <= point.x ? 'x' : 'y'
      : 100 - point.x <= 100 - point.y ? 'y' : 'x'

  const axisLock = drag.axisLock ?? candidateAxis
  if (!drag.axisLock && movement >= endpointAxisLockThreshold) {
    drag.axisLock = candidateAxis
  }

  if (endpoint === 'first') {
    return axisLock === 'x'
      ? { x: roundValue(clamp(point.x)), y: 0 }
      : { x: 0, y: roundValue(clamp(point.y)) }
  }

  return axisLock === 'x'
    ? { x: roundValue(clamp(point.x)), y: 100 }
    : { x: 100, y: roundValue(clamp(point.y)) }
}

function curvePath(curve: CurveModel) {
  if (curve.kind === 'bezier' && curve.bezier) {
    return `M ${svgX(0)} ${svgY(0)} C ${svgX(curve.bezier.p1.x)} ${svgY(curve.bezier.p1.y)} ${svgX(curve.bezier.p2.x)} ${svgY(curve.bezier.p2.y)} ${svgX(100)} ${svgY(100)}`
  }
  return pointsPath(curve.points ?? [])
}

function formatPreviewMetric(value: number) {
  return value.toFixed(3)
}

function eventToChartPoint(event: PointerEvent, rectOverride?: DOMRect | null) {
  if (!svgRef.value) return null
  const rect = rectOverride ?? svgRef.value.getBoundingClientRect()
  return clientPointToCurveChartPoint(event, rect, { padding: chartPadding })
}

function scheduleHoverPoint(point: CurvePoint | null) {
  pendingHoverPoint = point
  if (hoverFrameId !== null) return
  hoverFrameId = requestAnimationFrame(() => {
    hoverPoint.value = pendingHoverPoint ? { ...pendingHoverPoint } : null
    hoverFrameId = null
  })
}

function mutateCurveInPlace(curveId: string, updater: (curve: CurveModel) => void) {
  const curve = curves.value.find((item) => item.id === curveId)
  if (!curve) return null
  updater(curve)
  return curve
}

function commitDragPoint(currentDrag: DragState, point: CurvePoint) {
  const curve = mutateCurveInPlace(currentDrag.curveId, (nextCurve) => {
    if (currentDrag.type === 'bezier-p1' || currentDrag.type === 'bezier-p2') {
      if (nextCurve.kind !== 'bezier' || !nextCurve.bezier) return
      const nextBezier = {
        p1: clonePoint(nextCurve.bezier.p1),
        p2: clonePoint(nextCurve.bezier.p2),
      }

      if (currentDrag.type === 'bezier-p1') {
        nextBezier.p1 = {
          x: point.x,
          y: point.y,
        }
      } else {
        nextBezier.p2 = {
          x: point.x,
          y: point.y,
        }
      }

      nextCurve.bezier = normalizeBezierControlPoints(nextBezier)
      selectedPointInfo.value = currentDrag.type === 'bezier-p1' ? nextCurve.bezier.p1 : nextCurve.bezier.p2
      return
    }

    if (currentDrag.type === 'polyline-point' && nextCurve.kind === 'polyline' && currentDrag.pointIndex !== undefined) {
      const index = currentDrag.pointIndex
      const points = basePolylinePoints(nextCurve)
      if (!isEditablePolylinePoint(index, points.length)) return
      const boundBezier = getBoundBezierCurve(nextCurve.id)
      if (boundBezier) {
        points[index] = {
          ...points[index],
          x: clampPolylinePointXBetweenNeighbors(points, index, point.x),
        }
        setProjectedPolylinePoints(nextCurve, boundBezier, points)
        selectedPointInfo.value = nextCurve.basePoints?.[index] ?? null
        return
      }
      const basePoint = previewPointToBasePoint(nextCurve, point)

      points[index] = {
        x: clampPolylinePointXBetweenNeighbors(points, index, basePoint.x),
        y: basePoint.y,
      }
      nextCurve.basePoints = points.map(clonePoint)
      syncPolylinePreview(nextCurve)
      selectedPointInfo.value = points[index]
      return
    }

    if (nextCurve.kind === 'polyline' && currentDrag.type === 'polyline-first-endpoint') {
      const nextPoint = constrainEndpointPoint(point, currentDrag, 'first')
      nextCurve.innerDeadzone = pointToInnerDeadzone(nextPoint)
      syncPolylinePreview(nextCurve)
      selectedPointInfo.value = nextPoint
      return
    }

    if (nextCurve.kind === 'polyline' && currentDrag.type === 'polyline-last-endpoint') {
      const nextPoint = constrainEndpointPoint(point, currentDrag, 'last')
      nextCurve.outerDeadzone = pointToOuterDeadzone(nextPoint)
      syncPolylinePreview(nextCurve)
      selectedPointInfo.value = nextPoint
    }
  })

  if (!curve) return
}

function scheduleDragPoint(point: CurvePoint) {
  pendingDragPoint = point
  if (dragFrameId !== null) return
  dragFrameId = requestAnimationFrame(() => {
    const currentDrag = dragState.value
    const nextPoint = pendingDragPoint
    dragFrameId = null
    if (!currentDrag || !nextPoint) return
    commitDragPoint(currentDrag, nextPoint)
  })
}

function updateCurve(curveId: string, updater: (curve: CurveModel) => void) {
  curves.value = curves.value.map((curve) => {
    if (curve.id !== curveId) return curve
    const nextCurve = cloneCurve(curve)
    updater(nextCurve)
    nextCurve.updatedAt = new Date().toISOString()
    return nextCurve
  })
}

function touchSelectedCurve() {
  if (!selectedCurve.value) return
  updateCurve(selectedCurve.value.id, () => { })
}

function openColorPickerDialog() {
  if (!selectedCurve.value) return
  activeModal.value = 'color-picker'
}

function setSelectedCurveColor(color: string) {
  if (!selectedCurve.value) return
  updateCurve(selectedCurve.value.id, (curve) => {
    curve.color = color
  })
}

function normalizeSelectedDeadzone() {
  if (!selectedCurve.value || isSelectedPolylineBezierBound.value) return
  updateCurve(selectedCurve.value.id, (curve) => {
    curve.innerDeadzone = clampDeadzoneValue(Number(curve.innerDeadzone))
    curve.outerDeadzone = clampDeadzoneValue(Number(curve.outerDeadzone))
    syncPolylinePreview(curve)
  })
}

function toggleSelectedDeadzoneMode(enabled: boolean) {
  if (!selectedCurve.value || isSelectedPolylineBezierBound.value) return
  updateCurve(selectedCurve.value.id, (curve) => {
    curve.deadzoneAdjustMode = enabled ? 'compress' : 'edge-only'
    syncPolylinePreview(curve)
  })
}

function setSelectedDeadzoneValue(target: 'inner' | 'outer', rawValue: number) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || isSelectedPolylineBezierBound.value) return
  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return
    const value = clampDeadzoneValue(rawValue)
    if (target === 'inner') {
      curve.innerDeadzone = value
      selectedPointInfo.value = innerDeadzoneToPoint(value)
    } else {
      curve.outerDeadzone = value
      selectedPointInfo.value = outerDeadzoneToPoint(value)
    }
    syncPolylinePreview(curve)
  })
}

function adjustSelectedDeadzoneValue(target: 'inner' | 'outer', delta: number) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || isSelectedPolylineBezierBound.value) return
  const current = target === 'inner' ? selectedCurve.value.innerDeadzone : selectedCurve.value.outerDeadzone
  setSelectedDeadzoneValue(target, current + delta)
}

function isEditablePolylinePoint(index: number, pointCount: number) {
  return index > 0 && index < pointCount - 1
}

function clampPolylinePointXBetweenNeighbors(points: CurvePoint[], index: number, rawX: number) {
  const value = Math.min(100, Math.max(0, Number.isFinite(rawX) ? rawX : 0))
  if (!isEditablePolylinePoint(index, points.length)) return value

  const previousX = points[index - 1]?.x ?? 0
  const nextX = points[index + 1]?.x ?? 100
  return Math.min(nextX, Math.max(previousX, value))
}

function previewPointToBasePoint(curve: CurveModel, point: CurvePoint) {
  if (curve.kind !== 'polyline' || curve.deadzoneAdjustMode !== 'compress') {
    return {
      x: roundValue(clamp(point.x)),
      y: roundValue(clamp(point.y)),
    }
  }

  const start = innerDeadzoneToPoint(curve.innerDeadzone)
  const end = outerDeadzoneToPoint(curve.outerDeadzone)
  const previewSpanX = Math.max(0.001, end.x - start.x)
  const previewSpanY = Math.max(0.001, end.y - start.y)

  return {
    x: roundValue(clamp(((point.x - start.x) / previewSpanX) * 100)),
    y: roundValue(clamp(((point.y - start.y) / previewSpanY) * 100)),
  }
}

function createPolylineTailPoint(points: CurvePoint[]) {
  const insertIndex = Math.max(1, points.length - 1)
  const previous = points[insertIndex - 1] ?? { x: 0, y: 0 }
  const next = points[insertIndex] ?? { x: 100, y: 100 }

  return {
    index: insertIndex,
    point: {
      x: roundValue((previous.x + next.x) / 2),
      y: roundValue((previous.y + next.y) / 2),
    },
  }
}

function formatTimestamp(value: string) {
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  return date.toLocaleString()
}

function createBezierCurve() {
  const curve = createDefaultBezier(nextCurveName('bezier'), nextCurveColor())
  curves.value = [...curves.value, curve]
  selectedCurveId.value = curve.id
}

function openCreateCurveDialog() {
  modalCreateKind.value = 'bezier'
  activeModal.value = 'create'
}

function openCreatePolylineDialog() {
  modalPointCount.value = defaultPolylinePointCount
  activeModal.value = 'create-polyline'
}

function openConvertDialog() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'bezier') return
  modalPointCount.value = Math.max(2, polylinePointCount(selectedCurve.value) || defaultPolylinePointCount)
  modalName.value = `${selectedCurve.value.name} · ${t('curve_tool.converted_suffix')}`
  activeModal.value = 'convert'
}

function openFitBezierDialog() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline') return
  modalName.value = `${selectedCurve.value.name} · ${t('curve_tool.converted_suffix')}`
  activeModal.value = 'fit-bezier'
}

function openBindBezierDialog() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || !bindableBezierOptions.value.length) return
  modalBindBezierId.value = selectedCurveBindingBezier.value?.id ?? bindableBezierOptions.value[0]?.value ?? ''
  activeModal.value = 'bind-bezier'
}

function bindSelectedPolylineToBezier(bezierId: string) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline') return
  const bezierCurve = curves.value.find((curve) => curve.id === bezierId && curve.kind === 'bezier' && !!curve.bezier)
  if (!bezierCurve) return

  polylineBezierBindings.value = {
    ...polylineBezierBindings.value,
    [selectedCurve.value.id]: bezierId,
  }

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return
    const sourcePoints = previewPolylinePoints(curve)
    setProjectedPolylinePoints(curve, bezierCurve, sourcePoints)
  })
}

function unbindSelectedPolylineFromBezier() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline') return
  if (!removePolylineBezierBinding(selectedCurve.value.id)) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return
    curve.innerDeadzone = 0
    curve.outerDeadzone = 0
    syncPolylinePreview(curve)
  })
}

function openCompensationDialog() {
  if (curves.value.length < 2) {
    toast?.show(t('curve_tool.need_two_curves'), 'warning', 2200)
    return
  }

  const source = selectedCurve.value ?? curves.value[0]
  const target = curves.value.find((curve) => curve.id !== source.id) ?? curves.value[0]

  modalSourceId.value = source.id
  modalTargetId.value = target.id
  modalPointCount.value = defaultPolylinePointCount
  modalRoundValues.value = false
  modalName.value = `${t('curve_tool.compensation_prefix')} ${source.name} -> ${target.name}`
  activeModal.value = 'compensate'
}

function openCompositionDialog() {
  if (curves.value.length < 2) {
    toast?.show(t('curve_tool.need_two_curves_composition'), 'warning', 2200)
    return
  }

  const first = selectedCurve.value ?? curves.value[0]
  const second = curves.value.find((curve) => curve.id !== first.id) ?? curves.value[0]

  modalFirstId.value = first.id
  modalSecondId.value = second.id
  modalPointCount.value = defaultPolylinePointCount
  modalName.value = `${t('curve_tool.composition_prefix')} ${first.name} -> ${second.name}`
  activeModal.value = 'compose'
}

function openLibraryRenameDialog() {
  if (!selectedLibraryEntry.value) return
  modalName.value = selectedLibraryEntry.value.name
  activeModal.value = 'rename-library'
}

function openLibraryNoteDialog() {
  if (!selectedLibraryEntry.value) return
  modalNote.value = selectedLibraryEntry.value.note || ''
  activeModal.value = 'edit-library-note'
}

function openLibraryManager() {
  if (!selectedLibraryId.value) {
    selectedLibraryId.value = libraryEntries.value[0]?.id || ''
  }
  remoteLibraryUrl.value = loadRemoteCurveLibraryUrl()
  libraryModalOpen.value = true
}

function openCurveTransferDialog(mode: CurveTransferMode, scope: CurveTransferScope) {
  curveTransferState.mode = mode
  curveTransferState.scope = scope
  curveTransferTextContent.value = ''

  const formats = getCurveTransferFormatOptions({ mode, scope })
  curveTransferState.formatId = formats.find((format) => format.id === 'controllermeta')?.id ?? formats[0]?.id ?? 'controllermeta'
  activeModal.value = 'curve-transfer'
}

function closeLibraryManager() {
  libraryModalOpen.value = false
}

function openCurveCommunitySubmitDialog() {
  if (!selectedLibraryEntry.value || selectedLibraryEntrySubmitted.value) return

  modalName.value = selectedLibraryEntry.value.name
  modalAuthorName.value = selectedLibraryEntry.value.submission?.authorName || ''
  modalNote.value = selectedLibraryEntry.value.submission?.description || selectedLibraryEntry.value.note || ''
  activeModal.value = 'curve-community-submit'
}

async function openRemoteLibraryTab() {
  libraryTab.value = 'remote'
  await ensureRemoteLibraryLoaded()
}

async function ensureRemoteLibraryLoaded() {
  if (remoteLibraryLoading.value || remoteLibraryItems.value.length > 0) return
  await reloadRemoteLibrary()
}

async function reloadRemoteLibrary() {
  remoteLibraryLoading.value = true
  remoteLibraryError.value = ''
  remoteLibraryItems.value = []
  remoteLibrarySelectedId.value = ''
  remoteLibraryUrl.value = loadRemoteCurveLibraryUrl()

  const hasCommunityConfig = Boolean(CURVE_COMMUNITY_SUPABASE_URL && CURVE_COMMUNITY_SUPABASE_ANON_KEY)
  const communityUrl = hasCommunityConfig
    ? `${CURVE_COMMUNITY_SUPABASE_URL}/rest/v1/curve_submissions?select=*` +
      `&status=eq.approved` +
      `&order=approved_at.desc.nullslast,created_at.desc`
    : ''

  const [officialResult, communityResult] = await Promise.allSettled([
    fetch(remoteLibraryUrl.value, {
      method: 'GET',
      cache: 'no-store',
    }).then(async (response) => {
      if (!response.ok) {
        throw new Error(`official-http-${response.status}`)
      }
      return response.text()
    }),
    hasCommunityConfig
      ? fetch(communityUrl, {
          method: 'GET',
          cache: 'no-store',
          headers: {
            apikey: CURVE_COMMUNITY_SUPABASE_ANON_KEY,
          },
        }).then(async (response) => {
          if (!response.ok) {
            throw new Error(`community-http-${response.status}`)
          }
          return response.json() as Promise<CurveSubmissionRow[]>
        })
      : Promise.resolve([] as CurveSubmissionRow[]),
  ])

  try {
    const officialItems =
      officialResult.status === 'fulfilled'
        ? parseRemoteCurveLibraryItems(officialResult.value, remoteLibraryUrl.value)
        : []
    const communityItems =
      communityResult.status === 'fulfilled'
        ? communityResult.value
          .filter((row) => row.status === 'approved')
          .map((row) => mapApprovedCommunitySubmissionToRemoteItem(row))
        : []

    if (officialResult.status === 'fulfilled' && !officialItems.length && communityItems.length === 0) {
      remoteLibraryError.value = t('curve_tool.remote_library_invalid')
    } else if (officialResult.status === 'fulfilled' && (!hasCommunityConfig || communityResult.status === 'fulfilled')) {
      remoteLibraryError.value = ''
    } else if (officialResult.status === 'fulfilled') {
      remoteLibraryError.value = t('curve_tool.remote_library_error_community_only')
    } else if (communityResult.status === 'fulfilled') {
      remoteLibraryError.value = t('curve_tool.remote_library_error_official_only')
    } else {
      remoteLibraryError.value = t('curve_tool.remote_library_error')
    }

    remoteLibraryItems.value = mergeRemoteCurveLibrarySources({
      officialItems,
      communityItems,
    })
    remoteLibrarySelectedId.value = remoteLibraryItems.value[0]?.remoteId || ''
    if (remoteLibraryItems.value.length > 0) {
      toast?.show(t('curve_tool.remote_library_loaded'), 'success', 2200)
    }
  } finally {
    remoteLibraryLoading.value = false
  }
}

function selectRemoteLibraryItem(id: string) {
  remoteLibrarySelectedId.value = id
}

function importSelectedRemoteCurveToCanvas() {
  if (!selectedRemoteLibraryItem.value) return
  const curve = buildCanvasCurveFromRemoteItem(selectedRemoteLibraryItem.value, nextCurveColor())
  syncPolylinePreview(curve)
  curves.value = [...curves.value, curve]
  selectedCurveId.value = curve.id
  toast?.show(t('curve_tool.remote_library_imported'), 'success', 2200)
}

async function submitSelectedLibraryEntryToCommunity() {
  if (!selectedLibraryEntry.value || selectedLibraryEntrySubmitted.value || curveCommunitySubmitting.value) return

  if (!CURVE_COMMUNITY_SUPABASE_URL || !CURVE_COMMUNITY_SUPABASE_ANON_KEY) {
    toast?.show(t('device_custom.remote_not_configured'), 'warning', 3000)
    return
  }

  curveCommunitySubmitting.value = true

  try {
    const body = await buildCurveSubmissionInsertBody(selectedLibraryEntry.value, {
      curveName: modalName.value,
      authorName: modalAuthorName.value,
      description: modalNote.value,
    })
    const submittedAt = new Date().toISOString()

    const response = await fetch(`${CURVE_COMMUNITY_SUPABASE_URL}/rest/v1/curve_submissions`, {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
        Prefer: 'return=minimal',
        apikey: CURVE_COMMUNITY_SUPABASE_ANON_KEY,
      },
      body: JSON.stringify(body),
    })

    if (!response.ok) {
      throw new Error(`submit-http-${response.status}`)
    }

    libraryEntries.value = libraryEntries.value.map((entry) =>
      entry.id === selectedLibraryEntry.value?.id
        ? applySuccessfulCurveSubmission(entry, {
          submissionId: body.id,
          submittedAt,
          authorName: body.submitter_name,
          description: body.description,
          curveHash: body.curve_hash,
        })
        : entry,
    )
    persistLibrary()
    closeModal()
    toast?.show(t('curve_tool.community_submit_success'), 'success', 2600)
  } catch (error) {
    const message = error instanceof Error ? error.message : ''

    if (message === 'submit-http-401') {
      toast?.show(t('curve_tool.community_submit_failed_401'), 'error', 3200)
    } else if (message === 'submit-http-403') {
      toast?.show(t('curve_tool.community_submit_failed_403'), 'error', 3200)
    } else {
      toast?.show(t('curve_tool.community_submit_failed'), 'error', 2600)
    }
  } finally {
    curveCommunitySubmitting.value = false
  }
}

function openPointEditor() {
  if (!selectedCurve.value || !selectedCurveHasPointList.value) return
  activeModal.value = 'points-editor'
}

function closeModal() {
  pendingLibraryEntryId.value = ''
  modalBindBezierId.value = ''
  modalFirstId.value = ''
  modalSecondId.value = ''
  modalAuthorName.value = ''
  modalRoundValues.value = false
  activeModal.value = ''
}

function submitModal() {
  if (!canSubmitModal.value) return

  if (activeModal.value === 'curve-community-submit') {
    void submitSelectedLibraryEntryToCommunity()
    return
  }

  if (activeModal.value === 'curve-transfer') {
    if (curveTransferState.mode === 'import') {
      void triggerCurveTransferImport()
      return
    }

    executeCurveTransferExport()
    return
  }

  if (activeModal.value === 'create') {
    if (modalCreateKind.value === 'bezier') {
      createBezierCurve()
      closeModal()
      return
    }

    modalPointCount.value = defaultPolylinePointCount
    activeModal.value = 'create-polyline'
    return
  }

  if (activeModal.value === 'create-polyline') {
    const curve = createDefaultPolyline(nextCurveName('polyline', modalPointCount.value), nextCurveColor(), modalPointCount.value)
    syncPolylinePreview(curve)
    curves.value = [...curves.value, curve]
    selectedCurveId.value = curve.id
    closeModal()
    return
  }

  if (activeModal.value === 'bind-bezier') {
    bindSelectedPolylineToBezier(modalBindBezierId.value)
    closeModal()
    return
  }

  if (activeModal.value === 'convert') {
    if (!selectedCurve.value || selectedCurve.value.kind !== 'bezier') return

    const points = convertBezierToPolyline(selectedCurve.value, modalPointCount.value)
    const now = new Date().toISOString()
    const curve: CurveModel = {
      id: `${selectedCurve.value.id}_poly_${Date.now()}`,
      name: modalName.value.trim(),
      kind: 'polyline',
      color: nextCurveColor(),
      visible: true,
      createdAt: now,
      updatedAt: now,
      sourceMeta: {
        kind: 'conversion',
        description: selectedCurve.value.name,
        sourceCurveIds: [selectedCurve.value.id],
      },
      innerDeadzone: 0,
      outerDeadzone: 0,
      deadzoneAdjustMode: 'compress',
      points,
      basePoints: points.map(clonePoint),
    }
    syncPolylinePreview(curve)
    curves.value = [...curves.value, curve]
    selectedCurveId.value = curve.id
    closeModal()
    return
  }

  if (activeModal.value === 'fit-bezier') {
    if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || !polylineBezierFitPreview.value) return

    const fitResult = polylineBezierFitPreview.value
    const now = new Date().toISOString()
    const curve: CurveModel = {
      id: `${selectedCurve.value.id}_bezier_${Date.now()}`,
      name: modalName.value.trim(),
      kind: 'bezier',
      color: nextCurveColor(),
      visible: true,
      createdAt: now,
      updatedAt: now,
      sourceMeta: {
        kind: 'conversion',
        description: selectedCurve.value.name,
        sourceCurveIds: [selectedCurve.value.id],
      },
      innerDeadzone: 0,
      outerDeadzone: 0,
      deadzoneAdjustMode: 'compress',
      bezier: normalizeBezierControlPoints(fitResult.bezier),
    }
    curves.value = [...curves.value, curve]
    selectedCurveId.value = curve.id
    toast?.show(
      fitResult.fitQuality === 'warning' ? t('curve_tool.fit_created_warning') : t('curve_tool.fit_created'),
      fitResult.fitQuality === 'warning' ? 'warning' : 'success',
      2600,
    )
    closeModal()
    return
  }

  if (activeModal.value === 'compensate') {
    const source = curves.value.find((curve) => curve.id === modalSourceId.value)
    const target = curves.value.find((curve) => curve.id === modalTargetId.value)
    if (!source || !target) return

    const curve = generateCompensationCurve(
      source,
      target,
      modalPointCount.value,
      modalName.value.trim(),
      nextCurveColor(),
      modalRoundValues.value,
    )
    syncPolylinePreview(curve)
    curves.value = [...curves.value, curve]
    selectedCurveId.value = curve.id
    toast?.show(t('curve_tool.compensation_created'), 'success', 2200)
    closeModal()
    return
  }

  if (activeModal.value === 'compose') {
    const first = curves.value.find((curve) => curve.id === modalFirstId.value)
    const second = curves.value.find((curve) => curve.id === modalSecondId.value)
    if (!first || !second || first.id === second.id) return

    const curve = generateComposedCurve(first, second, modalPointCount.value, modalName.value.trim(), nextCurveColor())
    syncPolylinePreview(curve)
    curves.value = [...curves.value, curve]
    selectedCurveId.value = curve.id
    toast?.show(t('curve_tool.composition_created'), 'success', 2200)
    closeModal()
    return
  }

  if (activeModal.value === 'rename-library' && selectedLibraryEntry.value) {
    libraryEntries.value = libraryEntries.value.map((entry) =>
      entry.id === selectedLibraryEntry.value?.id
        ? {
          ...entry,
          name: modalName.value.trim(),
          curve: {
            ...cloneCurve(entry.curve),
            name: modalName.value.trim(),
          },
        }
        : entry,
    )
    persistLibrary()
    closeModal()
    return
  }

  if (activeModal.value === 'edit-library-note' && selectedLibraryEntry.value) {
    libraryEntries.value = libraryEntries.value.map((entry) =>
      entry.id === selectedLibraryEntry.value?.id
        ? {
          ...entry,
          note: modalNote.value.trim(),
        }
        : entry,
    )
    persistLibrary()
    closeModal()
    return
  }

  if (activeModal.value === 'save-library-choice') {
    return
  }

  if (activeModal.value === 'color-picker') {
    closeModal()
    return
  }

  if (activeModal.value === 'points-editor') {
    closeModal()
  }
}

async function triggerCurveTransferImport() {
  await nextTick()
  if (curveTransferInputRef.value) {
    curveTransferInputRef.value.value = ''
    curveTransferInputRef.value.click()
  }
}

function applyCurveTransferImportResult(importedEntries: CurveLibraryEntry[]) {
  if (!importedEntries.length) {
    toast?.show(t('curve_tool.library_import_invalid'), 'warning', 2600)
    return false
  }

  if (curveTransferState.scope === 'current-layer') {
    for (const entry of importedEntries) {
      const curve = cloneCurve(entry.curve)
      curve.id = `${curve.id}_import_${Date.now()}_${Math.random().toString(36).slice(2, 6)}`
      curve.createdAt = new Date().toISOString()
      curve.updatedAt = new Date().toISOString()
      curve.visible = true
      curve.sourceMeta = {
        kind: 'file-import',
        description: entry.name,
      }
      syncPolylinePreview(curve)
      curves.value = [...curves.value, curve]
      selectedCurveId.value = curve.id
    }
    toast?.show(
      importedEntries.length === 1
        ? t('curve_tool.canvas_imported_single')
        : t('curve_tool.canvas_imported_multiple', { count: importedEntries.length }),
      'success',
      2600,
    )
  } else {
    libraryEntries.value = [...importedEntries, ...libraryEntries.value]
    selectedLibraryId.value = importedEntries[0]?.id || selectedLibraryId.value
    saveCurveLibrary(libraryEntries.value)
    toast?.show(
      importedEntries.length === 1
        ? t('curve_tool.library_imported_single')
        : t('curve_tool.library_imported_multiple', { count: importedEntries.length }),
      'success',
      2600,
    )
  }
  return true
}

async function handleCurveTransferImportChange(event: Event) {
  const input = event.target as HTMLInputElement | null
  const file = input?.files?.[0]
  if (!file) return

  try {
    const raw = await file.text()
    const importedEntries = importCurveLibraryEntriesFromFileText(raw, {
      formatId: curveTransferState.formatId,
      fileName: file.name,
      scope: curveTransferState.scope,
    })

    if (applyCurveTransferImportResult(importedEntries)) {
      closeModal()
    }
  } catch {
    toast?.show(t('curve_tool.library_import_failed'), 'error', 2600)
  } finally {
    if (input) {
      input.value = ''
    }
  }
}

function handleCurveTransferTextImport() {
  const raw = curveTransferTextContent.value.trim()
  if (!raw) return

  try {
    const importedEntries = importCurveLibraryEntriesFromFileText(raw, {
      formatId: curveTransferState.formatId,
      scope: curveTransferState.scope,
    })

    if (applyCurveTransferImportResult(importedEntries)) {
      curveTransferTextContent.value = ''
      closeModal()
    }
  } catch {
    toast?.show(t('curve_tool.library_import_failed'), 'error', 2600)
  }
}

function executeCurveTransferExport() {
  if (!curveTransferScopeReady.value || !selectedCurveTransferFormat.value) return

  try {
    const result = buildCurveTransferExportFile(buildCurrentCurveTransferExportRequest())

    downloadCurveTransferFile(result)

    if (curveTransferState.scope === 'selected-curve') {
      toast?.show(t('curve_tool.exported'), 'success', 2200)
    } else if (curveTransferState.scope === 'library-entry') {
      toast?.show(t('curve_tool.library_exported_single'), 'success', 2200)
    } else if (curveTransferState.scope === 'library-bundle') {
      toast?.show(t('curve_tool.library_exported_all'), 'success', 2200)
    }
    closeModal()
  } catch {
    toast?.show(t('curve_tool.transfer_failed'), 'error', 2600)
  }
}

async function copyCurveTransferExportToClipboard() {
  if (!curveTransferScopeReady.value || !selectedCurveTransferFormat.value || curveTransferCompatibilityIsBlocking.value) return

  try {
    await navigator.clipboard.writeText(buildCurveTransferClipboardText(buildCurrentCurveTransferExportRequest()))
    toast?.show(t('curve_tool.transfer_copied'), 'success', 1800)
  } catch {
    toast?.show(t('curve_tool.transfer_copy_failed'), 'error', 2200)
  }
}

function buildCurrentCurveTransferExportRequest(): CurveTransferExportFileRequest {
  return {
    formatId: curveTransferState.formatId,
    scope: curveTransferState.scope,
    curve: curveTransferState.scope === 'selected-curve' ? selectedCurve.value ?? undefined : undefined,
    libraryEntry: curveTransferState.scope === 'library-entry' ? selectedLibraryEntry.value ?? undefined : undefined,
    libraryEntries: curveTransferState.scope === 'library-bundle' ? [...libraryEntries.value] : undefined,
    fileNameBase: resolveCurveTransferExportFileNameBase(),
  }
}

function downloadCurveTransferFile(result: CurveTransferExportFileResult) {
  const blob = new Blob([result.content], { type: result.mimeType })
  const url = URL.createObjectURL(blob)
  const anchor = document.createElement('a')
  anchor.href = url
  anchor.download = result.filename
  document.body.appendChild(anchor)
  anchor.click()
  anchor.remove()
  URL.revokeObjectURL(url)
}

function resolveCurveTransferExportFileNameBase() {
  switch (curveTransferState.scope) {
    case 'selected-curve':
      return selectedCurve.value?.name || 'curve'
    case 'library-entry':
      return selectedLibraryEntry.value?.name || 'curve_library_entry'
    case 'library-bundle':
      return `curve_library_${new Date().toISOString().slice(0, 10)}`
    case 'library-import':
      return 'curve_library_import'
    default:
      return 'curve'
  }
}

function triggerLibraryImport() {
  openCurveTransferDialog('import', 'library-import')
}

function openImportCurveToCanvasDialog() {
  openCurveTransferDialog('import', 'current-layer')
}

function exportSelectedLibraryEntry() {
  if (!selectedLibraryEntry.value) return
  openCurveTransferDialog('export', 'library-entry')
}

function exportAllLibraryEntries() {
  if (!libraryEntries.value.length) return
  openCurveTransferDialog('export', 'library-bundle')
}

function exportSelectedCurve() {
  if (!selectedCurve.value) return
  openCurveTransferDialog('export', 'selected-curve')
}

function toggleCurveVisibility(curveId: string) {
  updateCurve(curveId, (curve) => {
    curve.visible = !curve.visible
  })
}

async function removeCurve(curveId: string) {
  const curve = curves.value.find((item) => item.id === curveId)
  if (!curve) return

  const ok = confirmDialog
    ? await confirmDialog.show({
      title: t('curve_tool.delete_curve_title'),
      message: t('curve_tool.delete_curve_message', { name: curve.name }),
      confirmText: t('dialog.confirm'),
      cancelText: t('dialog.cancel'),
      danger: true,
    })
    : true

  if (!ok) return

  if (curve.kind === 'polyline') {
    removePolylineBezierBinding(curveId)
  }
  const removedBindingCount = curve.kind === 'bezier' ? removeBindingsPointingToBezier(curveId) : 0

  curves.value = curves.value.filter((item) => item.id !== curveId)
  if (selectedCurveId.value === curveId) {
    selectedCurveId.value = curves.value[0]?.id || ''
  }
  if (removedBindingCount > 0) {
    toast?.show(t('curve_tool.bind_bezier_removed_deleted', { count: removedBindingCount }), 'warning', 2600)
  }
}

function saveCurrentCurveToLibrary() {
  if (!selectedCurve.value) return
  const matchedEntry = libraryEntries.value.find((entry) => entry.curve.id === selectedCurve.value?.id) ?? null
  if (!matchedEntry) {
    saveCurrentCurveToLibraryAsNew()
    return
  }

  pendingLibraryEntryId.value = matchedEntry.id
  selectedLibraryId.value = matchedEntry.id
  activeModal.value = 'save-library-choice'
}

function persistLibrary() {
  saveCurveLibrary(libraryEntries.value)
}

function saveCurrentCurveToLibraryAsNew() {
  if (!selectedCurve.value) return
  const entry = createCurveLibraryEntry(selectedCurve.value)
  libraryEntries.value = [entry, ...libraryEntries.value]
  selectedLibraryId.value = entry.id
  pendingLibraryEntryId.value = ''
  persistLibrary()
  if (activeModal.value === 'save-library-choice') {
    closeModal()
  }
  toast?.show(t('curve_tool.library_saved'), 'success', 2200)
}

function overwriteMatchedCurveLibraryEntry() {
  if (!selectedCurve.value || !pendingLibraryEntryId.value) {
    return
  }

  libraryEntries.value = libraryEntries.value.map((entry) =>
    entry.id === pendingLibraryEntryId.value
      ? {
        ...entry,
        name: selectedCurve.value?.name ?? entry.name,
        kind: selectedCurve.value?.kind ?? entry.kind,
        savedAt: new Date().toISOString(),
        note: entry.note || '',
        curve: cloneCurve(selectedCurve.value!),
      }
      : entry,
  )
  persistLibrary()
  pendingLibraryEntryId.value = ''
  closeModal()
  toast?.show(t('curve_tool.library_overwritten'), 'success', 2200)
}

function loadSelectedLibraryEntry() {
  if (!selectedLibraryEntry.value) return
  const curve = cloneCurve(selectedLibraryEntry.value.curve)
  curve.id = `${curve.id}_load_${Date.now()}`
  curve.createdAt = new Date().toISOString()
  curve.updatedAt = new Date().toISOString()
  curve.visible = true
  curve.sourceMeta = {
    kind: 'library',
    description: selectedLibraryEntry.value.name,
  }
  syncPolylinePreview(curve)
  curves.value = [...curves.value, curve]
  selectedCurveId.value = curve.id
  toast?.show(t('curve_tool.library_loaded'), 'success', 2200)
}

async function deleteSelectedLibraryEntry() {
  if (!selectedLibraryEntry.value) return
  const ok = confirmDialog
    ? await confirmDialog.show({
      title: t('curve_tool.delete_library_title'),
      message: t('curve_tool.delete_library_message', { name: selectedLibraryEntry.value.name }),
      confirmText: t('dialog.confirm'),
      cancelText: t('dialog.cancel'),
      danger: true,
    })
    : true

  if (!ok) return

  libraryEntries.value = libraryEntries.value.filter((entry) => entry.id !== selectedLibraryEntry.value?.id)
  selectedLibraryId.value = libraryEntries.value[0]?.id || ''
  persistLibrary()
  toast?.show(t('curve_tool.library_deleted'), 'success', 2200)
}

function resetDeadzone() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || isSelectedPolylineBezierBound.value) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return
    curve.innerDeadzone = 0
    curve.outerDeadzone = 0
    syncPolylinePreview(curve)
  })
}

function updatePolylinePoint(index: number, axis: 'x' | 'y', rawValue: number) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline') return
  const editablePoints = basePolylinePoints(selectedCurve.value)
  if (!isEditablePolylinePoint(index, editablePoints.length)) return
  if (isSelectedPolylineBezierBound.value && axis === 'y') return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return

    const points = basePolylinePoints(curve)
    const boundBezier = getBoundBezierCurve(curve.id)
    points[index] = {
      ...points[index],
      x:
        axis === 'x'
          ? clampPolylinePointXBetweenNeighbors(points, index, rawValue)
          : points[index].x,
      y:
        axis === 'y'
          ? Math.min(100, Math.max(0, Number.isFinite(rawValue) ? rawValue : 0))
          : points[index].y,
    }

    const normalized = normalizePolylinePoints(points)
    if (boundBezier) {
      setProjectedPolylinePoints(curve, boundBezier, normalized)
      selectedPointInfo.value = curve.basePoints?.[Math.min(index, (curve.basePoints?.length ?? 1) - 1)] ?? null
      return
    }

    curve.basePoints = normalized.map(clonePoint)
    syncPolylinePreview(curve)
    selectedPointInfo.value = normalized[Math.min(index, normalized.length - 1)] ?? null
  })
}

function updateBezierControlPoint(handle: 'p1' | 'p2', axis: 'x' | 'y', rawValue: number) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'bezier' || !selectedCurve.value.bezier) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'bezier' || !curve.bezier) return

    const nextBezier = {
      p1: clonePoint(curve.bezier.p1),
      p2: clonePoint(curve.bezier.p2),
    }

    nextBezier[handle] = {
      ...nextBezier[handle],
      [axis]: Number.isFinite(rawValue) ? rawValue : 0,
    }

    curve.bezier = normalizeBezierControlPoints(nextBezier)
    selectedPointInfo.value = curve.bezier[handle]
  })
}

function updateSelectedCurvePointFromEditor(row: PointEditorRow, axis: 'x' | 'y', rawValue: number) {
  if (row.kind === 'bezier') {
    updateBezierControlPoint(row.handle, axis, rawValue)
    return
  }

  updatePolylinePoint(row.index, axis, rawValue)
}

function addSelectedPolylinePoint() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || !canAddSelectedPolylinePoint.value) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return

    const points = basePolylinePoints(curve)
    const insertion = createPolylineTailPoint(points)
    points.splice(insertion.index, 0, insertion.point)

    const normalized = normalizePolylinePoints(points)
    const boundBezier = getBoundBezierCurve(curve.id)
    if (boundBezier) {
      setProjectedPolylinePoints(curve, boundBezier, normalized)
      selectedPointInfo.value = curve.basePoints?.[insertion.index] ?? null
      return
    }

    curve.basePoints = normalized.map(clonePoint)
    syncPolylinePreview(curve)
    selectedPointInfo.value = normalized[insertion.index] ?? insertion.point
  })
}

function removeSelectedPolylinePoint() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || !canRemoveSelectedPolylinePoint.value) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return

    const points = basePolylinePoints(curve)
    const removeIndex = Math.max(1, points.length - 2)
    points.splice(removeIndex, 1)

    const normalized = normalizePolylinePoints(points)
    const boundBezier = getBoundBezierCurve(curve.id)
    if (boundBezier) {
      setProjectedPolylinePoints(curve, boundBezier, normalized)
      selectedPointInfo.value = curve.basePoints?.[Math.max(0, removeIndex - 1)] ?? null
      return
    }

    curve.basePoints = normalized.map(clonePoint)
    syncPolylinePreview(curve)
    selectedPointInfo.value = normalized[Math.max(0, removeIndex - 1)] ?? null
  })
}

function removePolylinePointAtIndex(index: number) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || !canRemoveSelectedPolylinePoint.value) return
  const points = basePolylinePoints(selectedCurve.value)
  if (!isEditablePolylinePoint(index, points.length)) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return

    const currentPoints = basePolylinePoints(curve)
    if (!isEditablePolylinePoint(index, currentPoints.length)) return
    currentPoints.splice(index, 1)

    const normalized = normalizePolylinePoints(currentPoints)
    const boundBezier = getBoundBezierCurve(curve.id)
    if (boundBezier) {
      setProjectedPolylinePoints(curve, boundBezier, normalized)
      selectedPointInfo.value = curve.basePoints?.[Math.max(0, index - 1)] ?? null
      return
    }

    curve.basePoints = normalized.map(clonePoint)
    syncPolylinePreview(curve)
    selectedPointInfo.value = normalized[Math.max(0, index - 1)] ?? null
  })
}

function roundSelectedPolylinePoints() {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline' || isSelectedPolylineBezierBound.value) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'polyline') return

    const normalized = roundPolylinePointsToIntegers(basePolylinePoints(curve))
    curve.basePoints = normalized.map(clonePoint)
    syncPolylinePreview(curve)
    selectedPointInfo.value = normalized[normalized.length - 1] ?? null
  })
}

function roundSelectedCurvePoints() {
  if (!selectedCurve.value) return

  if (selectedCurve.value.kind === 'polyline') {
    roundSelectedPolylinePoints()
    return
  }

  if (selectedCurve.value.kind !== 'bezier' || !selectedCurve.value.bezier) return

  updateCurve(selectedCurve.value.id, (curve) => {
    if (curve.kind !== 'bezier' || !curve.bezier) return
    curve.bezier = roundBezierControlPointsToIntegers(curve.bezier)
    selectedPointInfo.value = curve.bezier.p2
  })
}

function startBezierDrag(handle: 'p1' | 'p2', event: PointerEvent) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'bezier') return
  event.preventDefault()
  dragChartRect = svgRef.value?.getBoundingClientRect() ?? null
  dragState.value = {
    curveId: selectedCurve.value.id,
    type: handle === 'p1' ? 'bezier-p1' : 'bezier-p2',
  }
}

function startPolylineDrag(index: number, event: PointerEvent) {
  if (!selectedCurve.value || selectedCurve.value.kind !== 'polyline') return
  const points = basePolylinePoints(selectedCurve.value)
  if (!canDragPolylinePoint(selectedCurve.value, index)) return
  event.preventDefault()
  dragChartRect = svgRef.value?.getBoundingClientRect() ?? null
  const previewPoints = previewPolylinePoints(selectedCurve.value)
  if (index === 0 && previewPoints.length) {
    dragState.value = {
      curveId: selectedCurve.value.id,
      type: 'polyline-first-endpoint',
      startPoint: previewPoints[0],
    }
    return
  }

  if (index === points.length - 1 && previewPoints.length) {
    dragState.value = {
      curveId: selectedCurve.value.id,
      type: 'polyline-last-endpoint',
      startPoint: previewPoints[previewPoints.length - 1],
    }
    return
  }

  dragState.value = {
    curveId: selectedCurve.value.id,
    type: 'polyline-point',
    pointIndex: index,
    startPoint: points[index],
  }
}

function handleSvgPointerMove(event: PointerEvent) {
  const point = eventToChartPoint(event)
  if (point) {
    scheduleHoverPoint(point)
  }
}

function handleSvgPointerLeave() {
  if (!dragState.value) {
    scheduleHoverPoint(null)
  }
}

function handleWindowKeyDown(event: KeyboardEvent) {
  if (event.key === 'Escape') {
    libraryModalOpen.value = false
  }
}

function handleWindowPointerMove(event: PointerEvent) {
  if (!dragState.value) return
  const point = eventToChartPoint(event, dragChartRect)
  if (!point) return
  scheduleHoverPoint(point)
  scheduleDragPoint(point)
}

function handleWindowPointerUp() {
  if (!dragState.value) return
  const currentDrag = dragState.value
  dragState.value = null
  dragChartRect = null
  const finalDragPoint = pendingDragPoint
  pendingDragPoint = null

  if (dragFrameId !== null) {
    cancelAnimationFrame(dragFrameId)
    dragFrameId = null
  }

  if (finalDragPoint) {
    commitDragPoint(currentDrag, finalDragPoint)
  }

  mutateCurveInPlace(currentDrag.curveId, (nextCurve) => {
    nextCurve.updatedAt = new Date().toISOString()
    if (nextCurve.kind !== 'polyline') return

    if (currentDrag.type === 'polyline-point') {
      const normalized = basePolylinePoints(nextCurve)
      nextCurve.basePoints = normalized.map(clonePoint)
      syncPolylinePreview(nextCurve)
      if (currentDrag.pointIndex !== undefined) {
        selectedPointInfo.value = normalized[Math.min(currentDrag.pointIndex, normalized.length - 1)] ?? null
      }
      return
    }

    if (currentDrag.type === 'polyline-first-endpoint') {
      syncPolylinePreview(nextCurve)
      selectedPointInfo.value = innerDeadzoneToPoint(nextCurve.innerDeadzone)
      return
    }

    if (currentDrag.type === 'polyline-last-endpoint') {
      syncPolylinePreview(nextCurve)
      selectedPointInfo.value = outerDeadzoneToPoint(nextCurve.outerDeadzone)
    }
  })
}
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
  transition: transform 0.2s cubic-bezier(0.34, 1.56, 0.64, 1), opacity 0.2s ease;
}

.dialog-leave-active .cs-dialog-panel {
  transition: transform 0.15s ease-in, opacity 0.15s ease;
}

.dialog-enter-from .cs-dialog-panel {
  transform: scale(0.93) translateY(-8px);
  opacity: 0;
}

.dialog-leave-to .cs-dialog-panel {
  transform: scale(0.96) translateY(-4px);
  opacity: 0;
}
</style>
