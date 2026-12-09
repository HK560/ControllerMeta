<template>
  <div class="advanced-rumble-control flex flex-col justify-between h-full space-y-2.5">
    <!-- Header: Back Icon + Title + Import Button & Format Info -->
    <div class="flex items-center justify-between shrink-0">
      <div class="flex items-center gap-1.5">
        <CsTooltip :text="$t('vibration.back_to_basic')" position="bottom">
          <button
            data-gp-focusable
            type="button"
            @click="handleBack"
            class="p-1 rounded text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer flex items-center justify-center"
            :aria-label="$t('vibration.back_to_basic')"
          >
            <ArrowLeft class="w-4 h-4" />
          </button>
        </CsTooltip>

        <span class="text-xs font-bold uppercase tracking-wider text-(--cs-text-secondary) ml-0.5">
          {{ $t('vibration.advanced_title') }}
        </span>
      </div>

      <!-- Import Icon Button & Info Icon with Tooltip/Link -->
      <div class="flex items-center gap-0.5">
        <input
          ref="fileInputRef"
          type="file"
          accept=".json,.ezrumble.json"
          class="hidden"
          @change="handleFileChange"
        />

        <CsTooltip :text="$t('vibration.import_file')" position="bottom">
          <button
            data-gp-focusable
            type="button"
            @click="triggerImport"
            class="p-1 rounded text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer flex items-center justify-center"
            :aria-label="$t('vibration.import_file')"
          >
            <Upload class="w-3.5 h-3.5" />
          </button>
        </CsTooltip>

        <!-- EZVG Info Exclamation Icon Button -->
        <CsTooltip :text="$t('vibration.ezvg_info_tooltip')" position="bottom">
          <button
            data-gp-focusable
            type="button"
            @click="openEzvgLink"
            class="p-1 rounded text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover) transition-colors cursor-pointer flex items-center justify-center"
            :aria-label="$t('vibration.ezvg_info_tooltip')"
          >
            <AlertCircle class="w-3.5 h-3.5" />
          </button>
        </CsTooltip>
      </div>
    </div>

    <!-- Clip Selector & Delete Icon Action -->
    <div class="flex items-center gap-2 shrink-0">
      <div class="flex-1 min-w-0">
        <CsSelect
          v-model="selectedClipId"
          :options="clipSelectOptions"
          size="sm"
          class="w-full"
          @change="onClipSelected"
        />
      </div>

      <!-- Delete Icon Button -->
      <CsTooltip
        :text="currentClip?.isPreset ? $t('vibration.preset_readonly') : $t('vibration.delete_clip')"
        position="top"
      >
        <button
          data-gp-focusable
          type="button"
          @click="handleDeleteCurrentClip"
          :disabled="currentClip?.isPreset"
          class="shrink-0 w-7 h-7 rounded border transition-colors flex items-center justify-center cursor-pointer disabled:opacity-40 disabled:cursor-not-allowed"
          :class="currentClip?.isPreset
            ? 'border-(--cs-border) text-(--cs-text-secondary) bg-(--cs-bg-primary)/40'
            : 'border-(--cs-border) text-(--cs-text-secondary) hover:text-(--cs-accent-red) hover:border-(--cs-accent-red)/40 hover:bg-(--cs-accent-red)/10'"
          :aria-label="$t('vibration.delete_clip')"
        >
          <Trash2 class="w-3.5 h-3.5" />
        </button>
      </CsTooltip>
    </div>

    <!-- Signal Waveform Canvas -->
    <div class="relative w-full rounded-md border border-(--cs-border) bg-(--cs-bg-primary)/70 overflow-hidden shrink-0 select-none">
      <!-- Waveform Legends -->
      <div class="absolute top-1 left-2 flex items-center gap-2.5 text-[9px] font-mono pointer-events-none z-10">
        <span class="flex items-center gap-1 text-(--cs-accent-purple)">
          <span class="w-1.5 h-1.5 rounded-full bg-(--cs-accent-purple)"></span>
          {{ $t('vibration.left_motor') }}
        </span>
        <span class="flex items-center gap-1 text-(--cs-accent-orange)">
          <span class="w-1.5 h-1.5 rounded-full bg-(--cs-accent-orange)"></span>
          {{ $t('vibration.right_motor') }}
        </span>
        <template v-if="hasTrigger">
          <span class="flex items-center gap-1 text-(--cs-accent-blue)">
            <span class="w-1.5 h-1.5 rounded-full bg-(--cs-accent-blue)"></span>
            {{ $t('vibration.trigger_left_short') }}
          </span>
          <span class="flex items-center gap-1 text-(--cs-accent-green)">
            <span class="w-1.5 h-1.5 rounded-full bg-(--cs-accent-green)"></span>
            {{ $t('vibration.trigger_right_short') }}
          </span>
        </template>
      </div>

      <!-- Waveform Canvas -->
      <canvas
        ref="canvasRef"
        class="w-full block cursor-crosshair"
        :class="hasTrigger ? 'h-[88px]' : 'h-[68px]'"
        @pointerdown="handleCanvasPointerDown"
        @pointermove="handleCanvasPointerMove"
        @pointerup="handleCanvasPointerUp"
        @pointercancel="handleCanvasPointerUp"
      ></canvas>

      <!-- Current Position Line -->
      <div
        class="absolute top-0 bottom-0 pointer-events-none z-10 w-[1.5px] bg-white shadow-[0_0_6px_rgba(255,255,255,0.8)]"
        :style="{ left: `${progressPercent}%` }"
      ></div>
    </div>

    <!-- Timeline & Playback Progress Slider -->
    <div class="space-y-1 shrink-0">
      <div class="flex items-center justify-between text-[10px] font-mono text-(--cs-text-secondary)">
        <span class="text-(--cs-accent-blue)">{{ formattedCurrentTime }}</span>
        <span
          class="text-[9px] text-(--cs-text-secondary)/70 truncate max-w-[220px]"
          :class="currentClip?.provenance ? 'cursor-help' : ''"
          :title="currentClip?.provenance"
        >{{ currentClip?.name || '' }}</span>
        <span>{{ formattedTotalTime }}</span>
      </div>

      <input
        data-gp-focusable
        type="range"
        min="0"
        :max="currentClip?.duration_us || 1"
        :value="cursorUs"
        @input="handleSliderSeek"
        class="cs-slider cs-slider-blue w-full h-1"
        :style="{
          background: `linear-gradient(90deg, var(--cs-accent-blue) ${progressPercent}%, var(--cs-border) ${progressPercent}%)`
        }"
      />
    </div>

    <p v-if="!canPlay" class="text-[11px] leading-relaxed text-(--cs-text-secondary)" role="status">{{ $t('feature_availability.clip_unavailable') }}</p>
    <p v-else-if="hasUnsupportedChannels" class="text-[11px] leading-relaxed text-(--cs-text-secondary)">{{ $t('feature_availability.clip_partial') }}</p>
    <!-- Transport Controls & Live Output Indicators -->
    <div class="flex items-center justify-between gap-2 pt-0.5 shrink-0">
      <div class="flex items-center gap-1.5">
        <!-- Play / Pause Button with Label -->
        <button
          data-gp-focusable
          type="button"
          @click="togglePlayPause"
          :disabled="!canPlay"
          class="flex items-center gap-1.5 px-3 py-1 text-[11px] font-medium rounded border transition-all cursor-pointer shadow-sm disabled:opacity-40 disabled:cursor-not-allowed"
          :class="isPlaying
            ? 'bg-(--cs-accent-orange)/20 text-(--cs-accent-orange) border-(--cs-accent-orange)/40 hover:bg-(--cs-accent-orange)/30'
            : 'bg-(--cs-accent-blue) text-white hover:bg-(--cs-accent-blue)/90 border-(--cs-accent-blue)'"
        >
          <Pause v-if="isPlaying" class="w-3.5 h-3.5 fill-current" />
          <Play v-else class="w-3.5 h-3.5 fill-current" />
          <span>{{ isPlaying ? $t('vibration.pause') : $t('vibration.play') }}</span>
        </button>

        <!-- Stop Icon Button -->
        <CsTooltip :text="$t('vibration.stop')" position="top">
          <button
            data-gp-focusable
            type="button"
            @click="stopPlayback()"
            class="w-7 h-7 rounded bg-(--cs-bg-primary)/80 text-(--cs-text-secondary) hover:text-(--cs-accent-red) hover:bg-(--cs-accent-red)/10 border border-(--cs-border) hover:border-(--cs-accent-red)/30 transition-colors cursor-pointer flex items-center justify-center"
            :aria-label="$t('vibration.stop')"
          >
            <Square class="w-3.5 h-3.5 fill-current" />
          </button>
        </CsTooltip>

        <!-- Loop Icon Button -->
        <CsTooltip :text="$t('vibration.loop_playback')" position="top">
          <button
            data-gp-focusable
            type="button"
            @click="isLooping = !isLooping"
            class="w-7 h-7 rounded transition-colors cursor-pointer border flex items-center justify-center"
            :class="isLooping
              ? 'bg-(--cs-accent-purple)/20 text-(--cs-accent-purple) border-(--cs-accent-purple)/40 font-semibold'
              : 'bg-(--cs-bg-primary)/80 text-(--cs-text-secondary) border-(--cs-border) hover:text-(--cs-text-primary)'"
            :aria-label="$t('vibration.loop_playback')"
          >
            <Repeat class="w-3.5 h-3.5" />
          </button>
        </CsTooltip>
      </div>

      <!-- Realtime Motor Intensity Monitors (Compact Gray Text) -->
      <div class="flex items-center gap-2.5 text-[10px] font-mono text-(--cs-text-secondary) tabular-nums select-none">
        <!-- Left Motor -->
        <CsTooltip :text="$t('vibration.left_motor')" position="top">
          <span class="cursor-default hover:text-(--cs-text-primary) transition-colors flex items-center gap-0.5">
            <span class="text-[9px] opacity-70 font-semibold">L:</span>
            <span class="min-w-[14px] text-right">{{ currentMotors.large_motor }}</span>
          </span>
        </CsTooltip>

        <!-- Right Motor -->
        <CsTooltip :text="$t('vibration.right_motor')" position="top">
          <span class="cursor-default hover:text-(--cs-text-primary) transition-colors flex items-center gap-0.5">
            <span class="text-[9px] opacity-70 font-semibold">R:</span>
            <span class="min-w-[14px] text-right">{{ currentMotors.small_motor }}</span>
          </span>
        </CsTooltip>

        <!-- Impulse Trigger Realtime (only when the clip carries trigger channels) -->
        <template v-if="hasTrigger">
          <CsTooltip :text="$t('vibration.trigger_left')" position="top">
            <span class="cursor-default hover:text-(--cs-text-primary) transition-colors flex items-center gap-0.5">
              <span class="text-[9px] opacity-70 font-semibold">LT:</span>
              <span class="min-w-[14px] text-right">{{ currentMotors.left_trigger }}</span>
            </span>
          </CsTooltip>

          <CsTooltip :text="$t('vibration.trigger_right')" position="top">
            <span class="cursor-default hover:text-(--cs-text-primary) transition-colors flex items-center gap-0.5">
              <span class="text-[9px] opacity-70 font-semibold">RT:</span>
              <span class="min-w-[14px] text-right">{{ currentMotors.right_trigger }}</span>
            </span>
          </CsTooltip>
        </template>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, computed, onMounted, onUnmounted, watch, nextTick, inject } from 'vue'
import { useI18n } from 'vue-i18n'
import {
  ArrowLeft,
  Upload,
  AlertCircle,
  Play,
  Pause,
  Square,
  Repeat,
  Trash2
} from 'lucide-vue-next'
import CsSelect from './CsSelect.vue'
import CsTooltip from './CsTooltip.vue'
import {
  type EzvgClip,
  type EzvgChannels,
  type RumbleFrame,
  parseEzvgRumbleClip,
  sampleRumble4At,
  ezvgToGamepadRumble4,
  formatTimeMMSS
} from '../utils/ezvgRumble.ts'
import {
  getAllClips,
  saveCustomClip,
  deleteCustomClip
} from '../utils/ezvgPresets.ts'
import { shouldEmitManualRumble } from '../utils/rumbleCadence.ts'
import { useDeviceFeatures } from '../composables/useDeviceFeatures'
import { state } from '../composables/useAppState'
import { canPlayRumbleClip, filterRumbleFrame } from '../utils/deviceFeatures'

const props = defineProps<{ gripEnabled: boolean; triggerEnabled: boolean }>()
const { features } = useDeviceFeatures()
const outputFeatures = computed(() => ({
  ...features.value,
  gripRumble: props.gripEnabled ? features.value.gripRumble : false,
  leftTriggerRumble: props.triggerEnabled ? features.value.leftTriggerRumble : false,
  rightTriggerRumble: props.triggerEnabled ? features.value.rightTriggerRumble : false
}))
let outputSession = ''

const emit = defineEmits<{
  (e: 'back'): void
  (e: 'rumble', data: RumbleFrame): void
}>()

const { t } = useI18n()
const confirm = inject<any>('confirm', null)
const toast = inject<any>('toast', null)

const fileInputRef = ref<HTMLInputElement | null>(null)
const canvasRef = ref<HTMLCanvasElement | null>(null)

// Clips Data
const clips = ref<EzvgClip[]>(getAllClips())
const selectedClipId = ref<string>(clips.value[0]?.id || '')

const currentClip = computed<EzvgClip | null>(() => {
  return clips.value.find(c => c.id === selectedClipId.value) || clips.value[0] || null
})
const canPlay = computed(() => canPlayRumbleClip(currentClip.value, outputFeatures.value))
const hasUnsupportedChannels = computed(() => {
  const clip = currentClip.value
  if (!clip) return false
  const unsupported = {
    ...outputFeatures.value,
    gripRumble: outputFeatures.value.gripRumble === false,
    leftTriggerRumble: outputFeatures.value.leftTriggerRumble === false,
    rightTriggerRumble: outputFeatures.value.rightTriggerRumble === false
  }
  return canPlayRumbleClip(clip, unsupported)
})

const clipSelectOptions = computed(() => {
  return clips.value.map(c => {
    const durationSec = (c.duration_us / 1_000_000).toFixed(1)
    const prefix = c.isPreset ? `[${t('vibration.preset_clip')}]` : `[${t('vibration.custom_clip')}]`
    let displayName = c.name
    if (c.id === 'preset_forza_horizon_5') displayName = 'Forza Horizon 5'
    else if (c.id === 'preset_daytona_usa') displayName = 'Daytona USA'
    return {
      value: c.id,
      label: `${prefix} ${displayName} (${durationSec}s)`
    }
  })
})

// Playback State
const isPlaying = ref(false)
const isLooping = ref(true)
const cursorUs = ref(0)
const currentMotors = ref<EzvgChannels>({
  large_motor: 0,
  small_motor: 0,
  left_trigger: 0,
  right_trigger: 0
})

/** 当前片段是否携带独立扳机通道（决定多画两条轨与是否下发扳机）。 */
const hasTrigger = computed(() => currentClip.value?.hasTrigger === true)

let animFrameId: number | null = null
let playbackStartTime = 0
let lastSentTime = 0
let isDraggingCanvas = false
let resizeObserver: ResizeObserver | null = null

const progressPercent = computed(() => {
  if (!currentClip.value || currentClip.value.duration_us <= 0) return 0
  return Math.min(100, Math.max(0, (cursorUs.value / currentClip.value.duration_us) * 100))
})

const formattedCurrentTime = computed(() => formatTimeMMSS(cursorUs.value))
const formattedTotalTime = computed(() => formatTimeMMSS(currentClip.value?.duration_us || 0))

function openEzvgLink() {
  const url = 'https://github.com/HK560/EZVG'
  if ((window as any).chrome && (window as any).chrome.webview) {
    (window as any).chrome.webview.postMessage(JSON.stringify({
      type: 'open_url',
      url
    }))
  } else {
    window.open(url, '_blank')
  }
}

function emitRumble(frame: RumbleFrame, force = false) {
  const now = performance.now()
  if (shouldEmitManualRumble({
    now,
    lastSentAt: lastSentTime,
    force
  })) {
    outputSession = state.rumbleSession
    emit('rumble', filterRumbleFrame(frame, outputFeatures.value))
    lastSentTime = now
  }
}

function stopRumbleOutput(sendOutput = true) {
  currentMotors.value = {
    large_motor: 0,
    small_motor: 0,
    left_trigger: 0,
    right_trigger: 0
  }
  // 显式下发四路 0，避免扳机残留震动。
  if (sendOutput) emitRumble({ left: 0, right: 0, triggerLeft: 0, triggerRight: 0 }, true)
}

function stopPlayback(sendOutput = true) {
  if (animFrameId) {
    cancelAnimationFrame(animFrameId)
    animFrameId = null
  }
  isPlaying.value = false
  cursorUs.value = 0
  stopRumbleOutput(sendOutput)
  drawWaveform()
}

function pausePlayback() {
  if (animFrameId) {
    cancelAnimationFrame(animFrameId)
    animFrameId = null
  }
  isPlaying.value = false
  stopRumbleOutput()
}

function startPlayback() {
  if (!currentClip.value || !canPlay.value) return
  if (cursorUs.value >= currentClip.value.duration_us) {
    cursorUs.value = 0
  }
  isPlaying.value = true
  playbackStartTime = performance.now() - (cursorUs.value / 1000)

  const tick = (now: number) => {
    if (!isPlaying.value || !currentClip.value) return

    const elapsedUs = Math.round((now - playbackStartTime) * 1000)

    if (elapsedUs >= currentClip.value.duration_us) {
      if (isLooping.value) {
        playbackStartTime = now
        cursorUs.value = 0
      } else {
        stopPlayback()
        return
      }
    } else {
      cursorUs.value = elapsedUs
    }

    // Sample all four channels at the current playhead
    const channels = sampleRumble4At(currentClip.value, cursorUs.value)
    const output = filterRumbleFrame(ezvgToGamepadRumble4(channels), outputFeatures.value)
    currentMotors.value = {
      large_motor: output.left / 257, small_motor: output.right / 257,
      left_trigger: output.triggerLeft / 257, right_trigger: output.triggerRight / 257
    }

    // 文件没有扳机数据时显式输出 0，禁止把主电机镜像冒充录制的扳机信号。
    emitRumble(ezvgToGamepadRumble4(channels))

    drawWaveform()
    animFrameId = requestAnimationFrame(tick)
  }

  animFrameId = requestAnimationFrame(tick)
}

function togglePlayPause() {
  if (isPlaying.value) {
    pausePlayback()
  } else {
    startPlayback()
  }
}

function seekToUs(us: number) {
  if (!currentClip.value) return
  const boundedUs = Math.max(0, Math.min(currentClip.value.duration_us, us))
  cursorUs.value = boundedUs

  if (isPlaying.value) {
    playbackStartTime = performance.now() - (boundedUs / 1000)
  } else {
    // 预览当前点的静态强度
    currentMotors.value = sampleRumble4At(currentClip.value, boundedUs)
  }

  drawWaveform()
}

function handleSliderSeek(e: Event) {
  const target = e.target as HTMLInputElement
  seekToUs(Number(target.value))
}

function onClipSelected(newId: string) {
  selectedClipId.value = newId
  stopPlayback()
  nextTick(() => {
    drawWaveform()
  })
}

// Canvas Waveform Drawing
function drawWaveform() {
  const canvas = canvasRef.value
  if (!canvas) return
  const ctx = canvas.getContext('2d')
  if (!ctx) return

  const dpr = window.devicePixelRatio || 1
  const width = canvas.clientWidth
  const height = canvas.clientHeight

  if (canvas.width !== width * dpr || canvas.height !== height * dpr) {
    canvas.width = width * dpr
    canvas.height = height * dpr
  }

  ctx.save()
  ctx.scale(dpr, dpr)
  ctx.clearRect(0, 0, width, height)

  const clip = currentClip.value
  if (!clip || clip.duration_us <= 0) {
    ctx.restore()
    return
  }

  const duration = clip.duration_us
  const withTrigger = clip.hasTrigger === true

  /*
   * 轨道布局：
   *  - 双通道片段：主电机各占一半高度（与旧版一致）。
   *  - 四通道片段：主电机各 30%，扳机各 20%，让扳机细轨也看得清。
   */
  type TrackField = 'large_motor' | 'small_motor' | 'left_trigger' | 'right_trigger'
  interface Track {
    field: TrackField
    color: string
    fillColor: string
    top: number
    bottom: number
  }

  const tracks: Track[] = withTrigger
    ? [
        { field: 'large_motor', color: '#a78bfa', fillColor: 'rgba(167, 139, 250, 0.18)', top: 0, bottom: height * 0.3 },
        { field: 'small_motor', color: '#fb923c', fillColor: 'rgba(251, 146, 60, 0.18)', top: height * 0.3, bottom: height * 0.6 },
        { field: 'left_trigger', color: '#60a5fa', fillColor: 'rgba(96, 165, 250, 0.16)', top: height * 0.6, bottom: height * 0.8 },
        { field: 'right_trigger', color: '#34d399', fillColor: 'rgba(52, 211, 153, 0.16)', top: height * 0.8, bottom: height }
      ]
    : [
        { field: 'large_motor', color: '#a78bfa', fillColor: 'rgba(167, 139, 250, 0.18)', top: 0, bottom: height / 2 },
        { field: 'small_motor', color: '#fb923c', fillColor: 'rgba(251, 146, 60, 0.18)', top: height / 2, bottom: height }
      ]

  // 基线：每条轨道的 0 值位置（轨道底部），分隔线取轨道顶部
  ctx.strokeStyle = 'rgba(255, 255, 255, 0.08)'
  ctx.lineWidth = 1
  for (const track of tracks) {
    const lineY = Math.round(track.top) + 0.5
    if (lineY > 0.5) {
      ctx.beginPath()
      ctx.moveTo(0, lineY)
      ctx.lineTo(width, lineY)
      ctx.stroke()
    }
  }

  for (const track of tracks) {
    const { field, color, fillColor, top, bottom } = track
    const baseY = bottom - 1
    const maxH = Math.max(4, bottom - top - 4)
    const getY = (val: number) => baseY - (val / 255) * maxH

    ctx.strokeStyle = color
    ctx.fillStyle = fillColor
    ctx.lineWidth = 1.5

    ctx.beginPath()
    let currentVal = clip.initial_state[field] ?? 0
    let evIdx = 0

    // Step-wise render
    ctx.moveTo(0, getY(currentVal))

    for (let px = 0; px <= width; px++) {
      const curUs = (px / width) * duration
      // Advance events
      while (evIdx < clip.events.length && clip.events[evIdx].t_us <= curUs) {
        currentVal = clip.events[evIdx][field] ?? 0
        evIdx++
      }
      ctx.lineTo(px, getY(currentVal))
    }

    // Stroke line
    ctx.stroke()

    // Fill area under curve
    ctx.lineTo(width, baseY)
    ctx.lineTo(0, baseY)
    ctx.closePath()
    ctx.fill()
  }

  // Draw Cursor Line
  const cursorX = (cursorUs.value / duration) * width
  ctx.strokeStyle = '#ffffff'
  ctx.lineWidth = 1.5
  ctx.beginPath()
  ctx.moveTo(cursorX, 0)
  ctx.lineTo(cursorX, height)
  ctx.stroke()

  ctx.restore()
}

// Canvas Pointer Events for Direct Seek
function getCanvasSeekUs(event: PointerEvent): number {
  const canvas = canvasRef.value
  if (!canvas || !currentClip.value) return 0
  const rect = canvas.getBoundingClientRect()
  const fraction = Math.max(0, Math.min(1, (event.clientX - rect.left) / rect.width))
  return Math.round(fraction * currentClip.value.duration_us)
}

function handleCanvasPointerDown(event: PointerEvent) {
  isDraggingCanvas = true
  ;(event.currentTarget as HTMLElement).setPointerCapture(event.pointerId)
  seekToUs(getCanvasSeekUs(event))
}

function handleCanvasPointerMove(event: PointerEvent) {
  if (!isDraggingCanvas) return
  seekToUs(getCanvasSeekUs(event))
}

function handleCanvasPointerUp(event: PointerEvent) {
  if (!isDraggingCanvas) return
  isDraggingCanvas = false
  try {
    ;(event.currentTarget as HTMLElement).releasePointerCapture(event.pointerId)
  } catch {}
}

// Import File
function triggerImport() {
  fileInputRef.value?.click()
}

async function handleFileChange(e: Event) {
  const input = e.target as HTMLInputElement
  const file = input.files?.[0]
  if (!file) return

  try {
    const text = await file.text()
    const fileNameWithoutExt = file.name.replace(/\.(ezrumble\.)?json$/i, '')
    const parsed = parseEzvgRumbleClip(text)
    if (!parsed.name || parsed.name === 'Custom Rumble Clip') {
      parsed.name = fileNameWithoutExt
    }

    const updatedList = saveCustomClip(parsed)
    clips.value = updatedList
    selectedClipId.value = parsed.id

    stopPlayback()
    nextTick(() => {
      drawWaveform()
    })

    toast?.show(t('vibration.import_success'), 'success', 3000)
  } catch (err: any) {
    console.error('Failed to parse EZVG rumble clip:', err)
    toast?.show(t('vibration.import_error'), 'error', 4000)
  } finally {
    input.value = ''
  }
}

// Delete Clip
async function handleDeleteCurrentClip() {
  if (!currentClip.value || currentClip.value.isPreset) return

  let confirmed = true
  if (confirm) {
    confirmed = await confirm.show({
      title: t('vibration.delete_clip'),
      message: t('vibration.delete_confirm'),
      danger: true,
      confirmText: t('dialog.confirm'),
      cancelText: t('dialog.cancel')
    })
  } else {
    confirmed = window.confirm(t('vibration.delete_confirm'))
  }

  if (confirmed) {
    const idToDelete = currentClip.value.id
    const updated = deleteCustomClip(idToDelete)
    clips.value = updated
    selectedClipId.value = updated[0]?.id || ''
    stopPlayback()
    nextTick(() => {
      drawWaveform()
    })
  }
}

function handleBack() {
  stopPlayback()
  emit('back')
}

// Device or parent reset
function reset() {
  // 设备切换由后端停止旧端点，此处只清理界面，不能向新会话补发停止包。
  stopPlayback(false)
}

watch(currentClip, () => {
  nextTick(() => {
    drawWaveform()
  })
})

watch(() => JSON.stringify(outputFeatures.value), () => stopPlayback(false), { flush: 'sync' })

onMounted(() => {
  if (canvasRef.value) {
    resizeObserver = new ResizeObserver(() => {
      drawWaveform()
    })
    resizeObserver.observe(canvasRef.value)
  }
  nextTick(() => {
    drawWaveform()
  })
})

onUnmounted(() => {
  stopPlayback(outputSession === state.rumbleSession)
  if (resizeObserver) {
    resizeObserver.disconnect()
    resizeObserver = null
  }
})

defineExpose({
  reset
})
</script>

<style scoped>
.cs-slider-blue {
  accent-color: var(--cs-accent-blue);
}
</style>
