<template>
  <div v-if="fields.length > 0" class="flex flex-col gap-3.5">
    <div
      v-for="group in groupedFields"
      :key="group.id"
      class="flex flex-col gap-2.5"
    >
      <div
        v-if="groupedFields.length > 1"
        class="text-[11px] font-semibold uppercase tracking-wider text-(--cs-text-secondary)"
      >
        {{ $t(group.labelKey) }}
      </div>

      <!-- 开关类控件采用紧凑双列网格；其余控件按常规行排布 -->
      <div
        v-if="group.switches.length > 0"
        class="grid grid-cols-1 sm:grid-cols-2 gap-2"
      >
        <div
          v-for="field in group.switches"
          :key="field.key"
          class="flex items-center justify-between gap-2 rounded-lg border border-(--cs-border)/70 bg-(--cs-bg-primary)/45 px-3 py-2"
        >
          <div class="flex items-center gap-1.5 min-w-0">
            <span class="text-xs font-medium text-(--cs-text-primary) truncate">
              {{ $t(field.labelKey) }}
            </span>
            <CsTooltip v-if="field.tipKey" :text="$t(field.tipKey)" position="top">
              <CircleQuestionMark class="w-3.5 h-3.5 shrink-0 text-(--cs-text-secondary) hover:text-(--cs-text-primary) transition-colors" />
            </CsTooltip>
          </div>
          <SquishSwitch
            data-gp-focusable
            :model-value="Boolean(modelValue[field.key])"
            @update:model-value="(val: boolean) => updateField(field.key, val)"
          />
        </div>
      </div>

      <div
        v-if="group.controls.length > 0"
        class="grid grid-cols-1 sm:grid-cols-2 gap-2.5"
      >
        <div
          v-for="field in group.controls"
          :key="field.key"
          class="flex flex-col gap-1.5 rounded-lg border border-(--cs-border)/70 bg-(--cs-bg-primary)/45 px-3 py-2"
          :class="{ 'sm:col-span-2': field.type === 'segmented' && (field.options?.length ?? 0) >= 3 && compact }"
        >
          <div class="flex items-center justify-between gap-2">
            <label class="text-xs font-medium text-(--cs-text-secondary)">
              {{ $t(field.labelKey) }}
            </label>
            <span
              v-if="field.type === 'number'"
              class="text-xs font-mono font-semibold text-(--cs-text-primary)"
            >
              {{ modelValue[field.key] }}{{ field.unit ?? '' }}
            </span>
          </div>

          <!-- 分段切换按钮 -->
          <div
            v-if="field.type === 'segmented'"
            class="inline-flex w-full rounded-lg border border-(--cs-border) bg-(--cs-bg-card) p-0.5 gap-0.5"
          >
            <button
              v-for="opt in field.options"
              :key="String(opt.value)"
              data-gp-focusable
              type="button"
              @click="updateField(field.key, opt.value)"
              class="flex-1 rounded-md px-2 py-1 text-xs font-medium transition-colors cursor-pointer"
              :class="String(modelValue[field.key]) === String(opt.value)
                ? 'bg-(--cs-accent-blue) text-white shadow-xs'
                : 'text-(--cs-text-secondary) hover:text-(--cs-text-primary) hover:bg-(--cs-bg-card-hover)'"
            >
              {{ $t(opt.labelKey) }}
            </button>
          </div>

          <!-- 下拉选择 -->
          <CsSelect
            v-else-if="field.type === 'select'"
            :model-value="modelValue[field.key]"
            :options="(field.options ?? []).map(opt => ({ label: $t(opt.labelKey), value: opt.value }))"
            :z-index="130"
            class="w-full"
            @update:model-value="(val: OverlayParamValue) => updateField(field.key, val)"
          />

          <!-- 数值滑块 + 输入 -->
          <div
            v-else-if="field.type === 'number'"
            class="flex items-center gap-2"
          >
            <input
              data-gp-focusable
              type="range"
              :min="field.min"
              :max="field.max"
              :step="field.step ?? 1"
              :value="Number(modelValue[field.key])"
              class="flex-1 accent-(--cs-accent-blue) cursor-pointer h-1.5"
              @input="handleNumberInput(field, ($event.target as HTMLInputElement).value)"
            />
            <input
              data-gp-focusable
              type="number"
              :min="field.min"
              :max="field.max"
              :step="field.step ?? 1"
              :value="Number(modelValue[field.key])"
              class="w-16 rounded-md border border-(--cs-border) bg-(--cs-bg-card) px-2 py-1 text-right text-xs font-mono text-(--cs-text-primary) outline-none focus:border-(--cs-accent-blue)"
              @change="handleNumberInput(field, ($event.target as HTMLInputElement).value)"
            />
          </div>

          <!-- 颜色选择 -->
          <div
            v-else-if="field.type === 'color'"
            class="flex items-center gap-2"
          >
            <input
              data-gp-focusable
              type="color"
              :value="String(modelValue[field.key])"
              class="h-7 w-9 shrink-0 cursor-pointer rounded border border-(--cs-border) bg-transparent p-0.5"
              @input="updateField(field.key, ($event.target as HTMLInputElement).value)"
            />
            <input
              data-gp-focusable
              type="text"
              :value="String(modelValue[field.key])"
              spellcheck="false"
              maxlength="7"
              class="flex-1 min-w-0 rounded-md border border-(--cs-border) bg-(--cs-bg-card) px-2 py-1 text-xs font-mono text-(--cs-text-primary) outline-none focus:border-(--cs-accent-blue)"
              @change="handleColorInput(field, ($event.target as HTMLInputElement).value)"
            />
          </div>
        </div>
      </div>
    </div>
  </div>

  <div
    v-else
    class="rounded-xl border border-dashed border-(--cs-border) px-4 py-4 text-xs text-(--cs-text-secondary) text-center"
  >
    {{ $t('overlay.no_configurable_params') }}
  </div>
</template>

<script setup lang="ts">
import { computed } from 'vue'
import { CircleQuestionMark } from 'lucide-vue-next'
import CsSelect from './CsSelect.vue'
import CsTooltip from './CsTooltip.vue'
import SquishSwitch from './SquishSwitch.vue'
import type { DesktopOverlayTemplateId } from '../types/desktopOverlay'
import {
  getOverlayParamFields,
  normalizeOverlayParams,
  type OverlayParamFieldSchema,
  type OverlayParamValue,
  type OverlayParamValues,
} from '../utils/overlayParamSchemas'

const props = withDefaults(defineProps<{
  templateId: DesktopOverlayTemplateId
  modelValue: OverlayParamValues
  compact?: boolean
}>(), {
  compact: false,
})

const emit = defineEmits<{
  (e: 'update:modelValue', value: OverlayParamValues): void
}>()

const fields = computed(() => getOverlayParamFields(props.templateId))

const GROUP_META: ReadonlyArray<{ id: 'basic' | 'algorithm' | 'display' | 'style'; labelKey: string }> = [
  { id: 'basic', labelKey: 'overlay.params.group_basic' },
  { id: 'algorithm', labelKey: 'overlay.params.group_algorithm' },
  { id: 'display', labelKey: 'overlay.params.group_display' },
  { id: 'style', labelKey: 'overlay.params.group_style' },
]

const groupedFields = computed(() => {
  return GROUP_META.map(meta => {
    const groupItems = fields.value.filter(f => f.group === meta.id)
    return {
      ...meta,
      controls: groupItems.filter(f => f.type !== 'switch'),
      switches: groupItems.filter(f => f.type === 'switch'),
    }
  }).filter(g => g.controls.length > 0 || g.switches.length > 0)
})

function updateField(key: string, value: OverlayParamValue) {
  const next = normalizeOverlayParams(props.templateId, {
    ...props.modelValue,
    [key]: value,
  })
  emit('update:modelValue', next)
}

function handleNumberInput(field: OverlayParamFieldSchema, raw: string) {
  const parsed = Number(raw)
  if (!Number.isFinite(parsed)) return
  updateField(field.key, parsed)
}

function handleColorInput(field: OverlayParamFieldSchema, raw: string) {
  updateField(field.key, raw)
}
</script>
