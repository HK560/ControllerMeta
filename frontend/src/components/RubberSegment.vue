<script setup lang="ts">
import { HugeiconsIcon, type IconArray } from '@hugeicons/vue';
import { animate, motion, motionValue, useReducedMotion, useTransform, type MotionValue } from 'motion-v';
import { computed, nextTick, onMounted, onUnmounted, ref, watch, type Component, type CSSProperties } from 'vue';
import { uiScale } from '../utils/scaleManager';

defineOptions({
  inheritAttrs: false
});

export type RubberSegmentSize = 'sm' | 'md' | 'lg';
export type RubberSegmentValue = string | number;

export type RubberSegmentItem<T extends RubberSegmentValue = RubberSegmentValue> =
  | T
  | {
      value: T;
      label: string;
      hint?: string;
      sublabel?: string;
      icon?: IconArray | Component;
      color?: string;
    };

export interface RubberSegmentProps<T extends RubberSegmentValue = RubberSegmentValue> {
  items: RubberSegmentItem<T>[];
  modelValue?: T;
  value?: T;
  defaultValue?: T;
  trackColor?: string;
  thumbColor?: string;
  textColor?: string;
  activeTextColor?: string;
  size?: RubberSegmentSize;
  height?: number;
  fontSize?: number;
  padding?: number;
  radius?: number;
  inset?: number;
  equalSlots?: boolean;
  fullWidth?: boolean;
  stretch?: number;
  squash?: number;
  speed?: number;
  glide?: number;
  draggable?: boolean;
  disabled?: boolean;
  gpFocusable?: boolean;
  className?: string;
  ariaLabel?: string;
}

type Slot = { l: number; r: number };
type Sample = [number, number];
type Drag = {
  id: number;
  x0: number;
  slot: number;
  onThumb: boolean;
  live: boolean;
  offset: number;
  w: number;
  hist: Sample[];
};

const EASE_OUT: [number, number, number, number] = [0.23, 1, 0.32, 1];
const SPRING_UI = { type: 'spring' as const, duration: 0.3, bounce: 0 };
const SPRING_MOMENTUM = { type: 'spring' as const, duration: 0.4, bounce: 0.2 };
const SPRING_RELAX = { type: 'spring' as const, duration: 0.16, bounce: 0 };
const DILATE = 0.19;
const HANDOFF = 0.15;
const FLICK = 110;
const MAX_VELOCITY = 2000;
const DEADZONE = 4;
const SLOP = 10;
const RUBBER = 0.55;
const SIZES: Record<RubberSegmentSize, { height: number; font: number; pad: number; min: number }> = {
  sm: { height: 32, font: 12, pad: 12, min: 40 },
  md: { height: 42, font: 14, pad: 16, min: 54 },
  lg: { height: 50, font: 15, pad: 20, min: 64 }
};
const CELL_CLASS =
  'inline-flex h-[calc(var(--rs-h)-var(--rs-inset)*2)] min-w-[var(--rs-min)] items-center justify-center gap-1.5 m-0 border-0 bg-transparent px-[var(--rs-pad)] py-0 rounded-[var(--rs-thumb-radius)] font-sans text-[length:var(--rs-font)] font-medium leading-none whitespace-nowrap [transition:opacity_160ms_ease,transform_160ms_var(--rs-ease-out)] motion-reduce:[transition:opacity_160ms_ease]';

const clamp = (value: number, min: number, max: number) => Math.min(max, Math.max(min, value));
const rubber = (over: number, dim: number) => (over * dim * RUBBER) / (dim + RUBBER * Math.abs(over));
const project = (v: number, glide: number) => {
  const d = 1 - 0.1 * Math.pow(0.05, glide / 100);
  return ((v / 1000) * d) / (1 - d);
};
const velocityOf = (hist: Sample[], now: number) => {
  const recent = hist.filter(([t]) => now - t <= 100);
  if (recent.length < 2) return 0;
  const [t0, x0] = recent[0];
  const [t1, x1] = recent[recent.length - 1];
  return t1 - t0 >= 8 ? ((x1 - x0) / (t1 - t0)) * 1000 : 0;
};
const nearestSlot = (slots: Slot[], x: number) => {
  let best = 0;
  for (let i = 1; i < slots.length; i++) {
    if (Math.abs((slots[i].l + slots[i].r) / 2 - x) < Math.abs((slots[best].l + slots[best].r) / 2 - x)) best = i;
  }
  return best;
};
const isIconData = (icon: IconArray | Component): icon is IconArray => Array.isArray(icon);

const props = withDefaults(defineProps<RubberSegmentProps>(), {
  modelValue: undefined,
  value: undefined,
  defaultValue: undefined,
  trackColor: 'var(--cs-bg-primary, #0f1117)',
  thumbColor: 'var(--cs-accent-blue, #4f8cff)',
  textColor: 'var(--cs-text-secondary, #8b8fa3)',
  activeTextColor: '#ffffff',
  size: 'md',
  height: undefined,
  fontSize: undefined,
  padding: undefined,
  radius: 8,
  inset: 3,
  equalSlots: true,
  fullWidth: false,
  stretch: 100,
  squash: 3,
  speed: 1,
  glide: 75,
  draggable: false,
  disabled: false,
  gpFocusable: true,
  className: '',
  ariaLabel: 'Segmented control'
});

const emit = defineEmits<{
  'update:modelValue': [value: any, index: number];
  change: [value: any, index: number];
}>();

const list = computed(() =>
  props.items.map(item => {
    if (typeof item === 'string' || typeof item === 'number') {
      return { value: item, label: String(item), hint: undefined, sublabel: undefined, icon: undefined, color: undefined };
    }
    return item;
  })
);
const hasHint = computed(() => list.value.some(item => !!(item.hint || item.sublabel)));

const inner = ref<RubberSegmentValue | undefined>(props.defaultValue ?? list.value[0]?.value);
const current = computed(() => {
  if (props.modelValue !== undefined) return props.modelValue;
  if (props.value !== undefined) return props.value;
  return inner.value;
});
const index = computed(() => {
  const idx = list.value.findIndex(item => String(item.value) === String(current.value));
  return Math.max(0, idx >= 0 ? idx : 0);
});
const activeThumbColor = computed(() => {
  const selectedItem = list.value[index.value];
  if (selectedItem && typeof selectedItem === 'object' && selectedItem.color) {
    return selectedItem.color;
  }
  return props.thumbColor;
});
const reduce = useReducedMotion();

const trackRef = ref<HTMLDivElement | null>(null);
const itemEls: (HTMLButtonElement | null)[] = [];
let slots: Slot[] = [];
let box: DOMRect | null = null;
let currentScale = 1;
let committed = index.value;
let handoff: ReturnType<typeof setTimeout> | undefined;
let drag: Drag | null = null;
let gen = 0;
let observer: ResizeObserver | null = null;

const edgeL = motionValue(0);
const edgeR = motionValue(0);
const innerW = motionValue(0);
// The corner radius comes from a CSS variable so a radius change never leaves the clip stale
const clipPath = useTransform(
  [edgeL, edgeR, innerW] as MotionValue<number>[],
  ([l, r, w]: number[]) => `inset(0 ${Math.max(0, w - r)}px 0 ${Math.max(0, l)}px round var(--rs-thumb-radius))`
);

const t = (seconds: number) => seconds / props.speed;

const jumpTo = (i: number) => {
  const s = slots[i];
  if (!s) return;
  clearTimeout(handoff);
  gen += 1;
  edgeL.jump(s.l);
  edgeR.jump(s.r);
};

const measure = () => {
  const track = trackRef.value;
  if (!track) return;
  const rect = track.getBoundingClientRect();
  box = rect;
  // 计算当前有效缩放因子 (Viewport 物理像素宽度 / CSS 本地未缩放像素宽度)
  const scale = track.offsetWidth > 0 ? rect.width / track.offsetWidth : 1;
  currentScale = scale > 0 ? scale : 1;

  slots = list.value.map((_, i) => {
    const el = itemEls[i];
    if (!el) return { l: 0, r: 0 };
    const r = el.getBoundingClientRect();
    // 消除父级 CSS transform: scale 影响，还原为本地 CSS 像素空间
    return {
      l: (r.left - rect.left) / currentScale - props.inset,
      r: (r.right - rect.left) / currentScale - props.inset
    };
  });
  innerW.set(rect.width / currentScale - props.inset * 2);
  jumpTo(committed);
};

const listKey = computed(() => list.value.map(item => `${item.value}:${item.label}:${item.hint || ''}`).join('|'));
onMounted(() => {
  measure();
  observer = new ResizeObserver(measure);
  if (trackRef.value) observer.observe(trackRef.value);
  if (typeof document !== 'undefined' && document.fonts) document.fonts.ready.then(measure);
  if (typeof window !== 'undefined') window.addEventListener('resize', measure);
});
watch([listKey, () => props.size, () => props.inset, () => props.equalSlots, () => props.fullWidth], measure, { flush: 'post' });

watch(uiScale, () => {
  requestAnimationFrame(measure);
});

watch(
  index,
  next => {
    if (!drag && committed !== next) {
      committed = next;
      jumpTo(next);
    }
  },
  { flush: 'post' }
);

onUnmounted(() => {
  observer?.disconnect();
  if (typeof window !== 'undefined') window.removeEventListener('resize', measure);
  clearTimeout(handoff);
  edgeL.stop();
  edgeR.stop();
});

const commit = (i: number) => {
  committed = i;
  if (i === index.value) return;
  const selected = list.value[i];
  if (!selected) return;
  if (props.modelValue === undefined && props.value === undefined) {
    inner.value = selected.value;
  }
  emit('update:modelValue', selected.value, i);
  emit('change', selected.value, i);
};

const land = (to: number, v: number | null, flick: boolean, withSquash: boolean) => {
  const b = slots[to];
  if (!b) return;
  const g = ++gen;
  const dir = Math.sign((b.l + b.r) / 2 - (edgeL.get() + edgeR.get()) / 2) || 1;
  const [lead, leadTo, trail, trailTo] = dir > 0 ? [edgeR, b.r, edgeL, b.l] : [edgeL, b.l, edgeR, b.r];
  const velocityFor = (mv: MotionValue<number>) =>
    clamp(v === null ? mv.getVelocity() : v, -MAX_VELOCITY, MAX_VELOCITY);
  animate(lead, leadTo, {
    ...(flick ? SPRING_MOMENTUM : SPRING_UI),
    duration: t(flick ? 0.4 : 0.3),
    velocity: velocityFor(lead)
  });
  const trailVelocity = velocityFor(trail);
  if (!withSquash || props.squash <= 0) {
    animate(trail, trailTo, { ...SPRING_UI, duration: t(0.3), velocity: trailVelocity });
    return;
  }
  animate(trail, trailTo + dir * props.squash, { ...SPRING_UI, duration: t(0.3), velocity: trailVelocity }).then(() => {
    if (gen === g) animate(trail, trailTo, { ...SPRING_RELAX, duration: t(0.16) });
  });
};

const travel = (from: number, to: number) => {
  const a = slots[from];
  const b = slots[to];
  if (!a || !b) return;
  clearTimeout(handoff);
  gen += 1;
  if (reduce.value) {
    edgeL.jump(b.l);
    edgeR.jump(b.r);
    return;
  }
  const u = props.stretch / 100;
  const tween = { duration: t(DILATE), ease: EASE_OUT };
  animate(edgeL, b.l + (Math.min(a.l, b.l) - b.l) * u, tween);
  animate(edgeR, b.r + (Math.max(a.r, b.r) - b.r) * u, tween);
  handoff = setTimeout(() => land(to, null, false, true), t(HANDOFF) * 1000);
};

const localX = (e: { clientX: number }) => ((e.clientX - (box ? box.left : 0)) / currentScale) - props.inset;

const handlePointerDown = (e: PointerEvent, i: number) => {
  if (props.disabled || drag || e.button !== 0) return;
  const track = trackRef.value;
  if (track) {
    box = track.getBoundingClientRect();
    const scale = track.offsetWidth > 0 ? box.width / track.offsetWidth : 1;
    currentScale = scale > 0 ? scale : 1;
  } else {
    box = null;
  }
  const el = e.currentTarget as HTMLElement;
  try {
    el.setPointerCapture(e.pointerId);
  } catch {
    // capture unavailable
  }
  const x = localX(e);
  const onThumb = props.draggable && x >= edgeL.get() && x <= edgeR.get();
  drag = { id: e.pointerId, x0: x, slot: i, onThumb, live: false, offset: 0, w: 0, hist: [[e.timeStamp, x]] };
  if (onThumb) {
    clearTimeout(handoff);
    gen += 1;
    edgeL.stop();
    edgeR.stop();
  } else if (!reduce.value) {
    el.dataset.pressed = '';
  }
};

const handlePointerMove = (e: PointerEvent) => {
  const d = drag;
  if (!d || e.pointerId !== d.id || !d.onThumb) return;
  const x = localX(e);
  d.hist.push([e.timeStamp, x]);
  if (d.hist.length > 8) d.hist.shift();
  if (!d.live) {
    if (Math.abs(x - d.x0) < DEADZONE) return;
    d.live = true;
    d.offset = x - edgeL.get();
    d.w = edgeR.get() - edgeL.get();
    if (trackRef.value) trackRef.value.dataset.held = '';
  }
  const width = innerW.get();
  const l = x - d.offset;
  const maxL = width - d.w;
  if (reduce.value) {
    const c = clamp(l, 0, maxL);
    edgeL.set(c);
    edgeR.set(c + d.w);
  } else if (l < 0) {
    edgeL.set(0);
    edgeR.set(d.w - rubber(-l, d.w));
  } else if (l > maxL) {
    edgeR.set(width);
    edgeL.set(maxL + rubber(l - maxL, d.w));
  } else {
    edgeL.set(l);
    edgeR.set(l + d.w);
  }
};

const release = () => {
  const d = drag as Drag;
  drag = null;
  if (trackRef.value) delete trackRef.value.dataset.held;
  const el = itemEls[d.slot];
  if (el) delete el.dataset.pressed;
  return d;
};

const handlePointerUp = (e: PointerEvent) => {
  const d = drag;
  if (!d || e.pointerId !== d.id) return;
  release();
  const x = localX(e);
  if (!d.live) {
    if (Math.abs(x - d.x0) <= SLOP && d.slot !== committed) {
      const from = committed;
      commit(d.slot);
      travel(from, d.slot);
    }
    return;
  }
  const v = velocityOf(d.hist, e.timeStamp);
  const flick = Math.abs(v) > FLICK;
  let to = nearestSlot(slots, (edgeL.get() + edgeR.get()) / 2 + project(v, props.glide));
  if (flick && to === committed) to = clamp(to + Math.sign(v), 0, list.value.length - 1);
  commit(to);
  if (reduce.value) jumpTo(to);
  else land(to, v, flick, flick);
};

const handlePointerCancel = (e: PointerEvent) => {
  const d = drag;
  if (!d || e.pointerId !== d.id) return;
  release();
  if (!d.live) return;
  if (reduce.value) jumpTo(committed);
  else land(committed, null, false, false);
};

const handleKeyDown = (e: KeyboardEvent) => {
  if (props.disabled) return;
  const count = list.value.length;
  if (count === 0) return;
  const last = count - 1;
  let next: number | null = null;

  if (e.key === 'ArrowRight' || e.key === 'ArrowDown') {
    next = (index.value + 1) % count;
  } else if (e.key === 'ArrowLeft' || e.key === 'ArrowUp') {
    next = (index.value - 1 + count) % count;
  } else if (e.key === 'Home') {
    next = 0;
  } else if (e.key === 'End') {
    next = last;
  } else if (e.key === ' ' || e.key === 'Enter') {
    const activeEl = typeof document !== 'undefined' ? (document.activeElement as HTMLElement | null) : null;
    const activeIdx = itemEls.findIndex(el => el === activeEl);
    if (activeIdx >= 0 && activeIdx !== committed) {
      next = activeIdx;
    }
  }

  if (next === null) return;
  e.preventDefault();
  e.stopPropagation();

  if (next !== committed) {
    const from = committed;
    commit(next);
    travel(from, next);
  }

  itemEls[next]?.focus();
  nextTick(() => {
    itemEls[next!]?.focus();
  });
};

const handleClick = (i: number) => {
  if (props.disabled) return;
  itemEls[i]?.focus();
  if (i !== committed) {
    const from = committed;
    commit(i);
    travel(from, i);
  }
};

const preset = computed(() => {
  const base = SIZES[props.size] || SIZES.md;
  const defaultHeight = hasHint.value ? Math.max(48, base.height + 6) : base.height;
  return {
    height: props.height ?? defaultHeight,
    font: props.fontSize ?? base.font,
    pad: props.padding ?? base.pad,
    min: base.min
  };
});
const thumbRadius = computed(() => Math.max(0, props.radius - props.inset));

const rootStyle = computed(
  () =>
    ({
      '--rs-track': props.trackColor,
      '--rs-thumb': activeThumbColor.value,
      '--rs-ink': props.textColor,
      '--rs-ink-active': props.activeTextColor,
      '--rs-radius': `${props.radius}px`,
      '--rs-inset': `${props.inset}px`,
      '--rs-thumb-radius': `${thumbRadius.value}px`,
      '--rs-h': `${preset.value.height}px`,
      '--rs-font': `${preset.value.font}px`,
      '--rs-pad': `${preset.value.pad}px`,
      '--rs-min': `${preset.value.min}px`,
      '--rs-ease-out': 'cubic-bezier(0.23, 1, 0.32, 1)'
    }) as CSSProperties
);
</script>

<template>
  <div
    ref="trackRef"
    v-bind="$attrs"
    role="radiogroup"
    :aria-label="ariaLabel"
    :aria-disabled="disabled || undefined"
    :data-equal="equalSlots ? '' : undefined"
    :data-draggable="draggable && !disabled ? '' : undefined"
    class="group relative grid-flow-col auto-cols-auto data-[equal]:auto-cols-[minmax(0,1fr)] aria-disabled:opacity-50 p-[var(--rs-inset)] rounded-[var(--rs-radius)] align-middle [-webkit-touch-callout:none] touch-pan-y data-[draggable]:data-[held]:cursor-grabbing aria-disabled:pointer-events-none select-none font-sans [-webkit-tap-highlight-color:transparent] [background:var(--rs-track)] border border-(--cs-border)/50"
    :class="[fullWidth ? 'grid w-full' : 'inline-grid', className]"
    :style="rootStyle"
    @pointermove="handlePointerMove"
    @pointerup="handlePointerUp"
    @pointercancel="handlePointerCancel"
    @lostpointercapture="handlePointerCancel"
    @keydown="handleKeyDown"
    @click.self="itemEls[index]?.focus()"
  >
    <button
      v-for="(item, i) in list"
      :key="String(item.value)"
      :ref="el => (itemEls[i] = el as HTMLButtonElement | null)"
      type="button"
      role="radio"
      :aria-checked="i === index"
      :tabindex="i === index ? 0 : -1"
      :disabled="disabled"
      :data-gp-focusable="gpFocusable ? '' : undefined"
      :class="[
        CELL_CLASS,
        'cursor-pointer [color:var(--rs-ink)] opacity-70 aria-checked:cursor-default group-data-[draggable]:aria-checked:cursor-grab group-data-[held]:cursor-grabbing data-[pressed]:[transform:scale(0.96)] focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-[var(--rs-thumb)] focus-visible:ring-offset-2 focus-visible:ring-offset-[var(--rs-track)] focus-visible:z-20 [@media(hover:hover)_and_(pointer:fine)]:[&[aria-checked=false]:hover]:opacity-90'
      ]"
      @pointerdown="handlePointerDown($event, i)"
      @click="handleClick(i)"
      @keydown="handleKeyDown"
    >
      <div v-if="item.hint || item.sublabel" class="flex flex-col items-center justify-center gap-0.5 leading-tight text-center">
        <span class="inline-flex items-center gap-1.5 font-medium">
          <template v-if="item.icon">
            <HugeiconsIcon v-if="isIconData(item.icon)" :icon="item.icon" :size="15" :stroke-width="2" />
            <component :is="item.icon" v-else class="h-3.5 w-3.5" />
          </template>
          <span>{{ item.label }}</span>
        </span>
        <span class="text-[10px] opacity-70 leading-none font-normal">{{ item.hint || item.sublabel }}</span>
      </div>
      <template v-else>
        <template v-if="item.icon">
          <HugeiconsIcon v-if="isIconData(item.icon)" :icon="item.icon" :size="15" :stroke-width="2" />
          <component :is="item.icon" v-else class="h-3.5 w-3.5" />
        </template>
        <span>{{ item.label }}</span>
      </template>
    </button>
    <motion.div
      class="absolute inset-[var(--rs-inset)] grid grid-flow-col auto-cols-auto group-data-[equal]:auto-cols-[minmax(0,1fr)] pointer-events-none [background:var(--rs-thumb)] [color:var(--rs-ink-active)] shadow-sm transition-[background-color] duration-300 ease-out"
      aria-hidden="true"
      :style="{ clipPath }"
    >
      <span v-for="item in list" :key="String(item.value)" :class="[CELL_CLASS, 'cursor-default [color:inherit]']">
        <div v-if="item.hint || item.sublabel" class="flex flex-col items-center justify-center gap-0.5 leading-tight text-center">
          <span class="inline-flex items-center gap-1.5 font-medium">
            <template v-if="item.icon">
              <HugeiconsIcon v-if="isIconData(item.icon)" :icon="item.icon" :size="15" :stroke-width="2" />
              <component :is="item.icon" v-else class="h-3.5 w-3.5" />
            </template>
            <span>{{ item.label }}</span>
          </span>
          <span class="text-[10px] opacity-80 leading-none font-normal">{{ item.hint || item.sublabel }}</span>
        </div>
        <template v-else>
          <template v-if="item.icon">
            <HugeiconsIcon v-if="isIconData(item.icon)" :icon="item.icon" :size="15" :stroke-width="2" />
            <component :is="item.icon" v-else class="h-3.5 w-3.5" />
          </template>
          <span>{{ item.label }}</span>
        </template>
      </span>
    </motion.div>
  </div>
</template>
