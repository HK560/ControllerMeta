<template>
  <Teleport to="body">
    <Transition name="dialog">
      <div
        v-if="visible"
        class="fixed inset-0 z-100 flex items-center justify-center"
        tabindex="-1"
        ref="overlayRef"
        @keydown.esc="handleEsc"
      >
        <!-- Backdrop -->
        <div class="absolute inset-0 bg-black/50" @click="handleEsc" />

        <!-- Panel -->
        <div
          data-gp-zone="modal"
          class="cs-dialog-panel relative z-10 w-full max-w-lg mx-4 rounded-2xl border shadow-2xl overflow-hidden bg-(--cs-bg-card) border-(--cs-border)"
          :style="panelStyle"
          @click.stop
        >
          <!-- Header -->
          <div class="px-6 pt-6 pb-4 flex items-start gap-4">
            <div class="shrink-0 w-10 h-10 rounded-full flex items-center justify-center bg-(--cs-accent-blue)/15">
              <svg class="w-5 h-5 text-(--cs-accent-blue)" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="2">
                <path stroke-linecap="round" stroke-linejoin="round"
                      d="M4 16v1a3 3 0 003 3h10a3 3 0 003-3v-1m-4-4l-4 4m0 0l-4-4m4 4V4" />
              </svg>
            </div>
            <div class="flex-1 min-w-0">
              <h3 class="text-base font-semibold text-(--cs-text-primary) leading-snug">
                {{ $t('update.title') }}
              </h3>
              <p class="mt-1.5 text-sm text-(--cs-text-secondary) leading-relaxed">
                {{ $t('update.version_info', { current: info.currentVersion, latest: info.latestVersion }) }}
              </p>
            </div>
          </div>

          <!-- Release Notes -->
          <div
            v-if="info.releaseNotes && status === 'idle'"
            class="mx-6 mb-4 max-h-44 overflow-y-auto rounded-lg bg-(--cs-bg-primary) border border-(--cs-border) px-4 py-3"
          >
            <p class="text-xs text-(--cs-text-secondary) whitespace-pre-wrap leading-relaxed">{{ info.releaseNotes }}</p>
          </div>

          <!-- Download Progress / Status Section -->
          <div v-if="status !== 'idle'" class="mx-6 mb-5 px-4 py-3.5 rounded-xl bg-(--cs-bg-primary) border border-(--cs-border)">
            <!-- Downloading -->
            <div v-if="status === 'downloading' || status === 'cancelling'" class="space-y-2.5">
              <div class="flex items-center justify-between text-xs font-medium">
                <span class="text-(--cs-text-primary) flex items-center gap-2">
                  <RefreshCw class="h-3.5 w-3.5 animate-spin text-(--cs-accent-blue)" />
                  {{ status === 'cancelling' ? $t('update.cancelling') : $t('update.downloading') }}
                </span>
                <span class="text-(--cs-text-secondary) tabular-nums font-mono">
                  {{ progressText }}
                </span>
              </div>
              <!-- Progress Bar -->
              <div class="w-full h-2 rounded-full bg-(--cs-bg-card) overflow-hidden border border-(--cs-border)/50">
                <div
                  class="h-full bg-(--cs-accent-blue) transition-all duration-200 ease-out rounded-full"
                  :style="{ width: `${downloadProgress.percent}%` }"
                ></div>
              </div>
            </div>

            <!-- Complete -->
            <div v-else-if="status === 'complete'" class="flex items-center gap-3 text-sm text-emerald-500 font-medium">
              <svg class="w-5 h-5 shrink-0" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="2">
                <path stroke-linecap="round" stroke-linejoin="round" d="M9 12l2 2 4-4m6 2a9 9 0 11-18 0 9 9 0 0118 0z" />
              </svg>
              <span>{{ $t('update.download_complete') }}</span>
            </div>

            <!-- Error -->
            <div v-else-if="status === 'error'" class="flex items-start gap-2.5 text-xs text-rose-400">
              <svg class="w-4 h-4 shrink-0 mt-0.5" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="2">
                <path stroke-linecap="round" stroke-linejoin="round" d="M12 8v4m0 4h.01M21 12a9 9 0 11-18 0 9 9 0 0118 0z" />
              </svg>
              <div class="flex-1">
                <p class="font-medium text-rose-500">
                  {{ isBlockedByOtherInstances ? $t('update.install_blocked_title') : $t('update.download_failed') }}
                </p>
                <p class="mt-1 text-(--cs-text-secondary) opacity-90">
                  {{ isBlockedByOtherInstances ? $t('update.other_instances_running') : downloadError }}
                </p>
              </div>
            </div>
          </div>

          <!-- Footer Buttons -->
          <div class="px-6 pb-6 flex justify-end gap-2.5 flex-wrap">
            <!-- Idle buttons -->
            <template v-if="status === 'idle'">
              <button
                data-gp-focusable
                @click="close"
                class="cs-btn-cancel px-3.5 py-2 text-xs font-medium rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('update.later') }}
              </button>
              <button
                data-gp-focusable
                @click="openBrowserDownload"
                class="px-3.5 py-2 text-xs font-medium rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('update.browser_download') }}
              </button>
              <button
                v-if="info.autoUpdateAvailable"
                data-gp-focusable
                @click="startAutoUpdate"
                class="px-4 py-2 text-xs font-medium rounded-lg bg-(--cs-accent-blue) text-white hover:opacity-85 transition-opacity shadow-sm flex items-center gap-1.5"
              >
                <svg class="w-4 h-4" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="2">
                  <path stroke-linecap="round" stroke-linejoin="round" d="M4 16v1a3 3 0 003 3h10a3 3 0 003-3v-1m-4-4l-4 4m0 0l-4-4m4 4V4" />
                </svg>
                {{ $t('update.auto_update') }}
              </button>
            </template>

            <!-- Downloading buttons -->
            <template v-else-if="status === 'downloading' || status === 'cancelling'">
              <button
                data-gp-focusable
                @click="cancelDownload"
                :disabled="status === 'cancelling'"
                class="px-4 py-2 text-xs font-medium rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('update.cancel_download') }}
              </button>
            </template>

            <!-- Complete buttons -->
            <template v-else-if="status === 'complete'">
              <button
                data-gp-focusable
                @click="close"
                class="px-3.5 py-2 text-xs font-medium rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('update.later') }}
              </button>
              <button
                data-gp-focusable
                @click="applyUpdate"
                class="px-4 py-2 text-xs font-medium rounded-lg bg-emerald-600 text-white hover:opacity-90 transition-opacity shadow-sm flex items-center gap-1.5"
              >
                <svg class="w-4 h-4" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="2">
                  <path stroke-linecap="round" stroke-linejoin="round" d="M4 4v5h.582m15.356 2A8.001 8.001 0 004.582 9m0 0H9m11 11v-5h-.581m0 0a8.003 8.003 0 01-15.357-2m15.357 2H15" />
                </svg>
                {{ $t('update.restart_and_update') }}
              </button>
            </template>

            <!-- Error buttons -->
            <template v-else-if="status === 'error'">
              <button
                data-gp-focusable
                @click="close"
                class="px-3.5 py-2 text-xs font-medium rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('update.later') }}
              </button>
              <button
                data-gp-focusable
                @click="openBrowserDownload"
                class="px-3.5 py-2 text-xs font-medium rounded-lg border border-(--cs-border) text-(--cs-text-secondary) hover:bg-(--cs-bg-card-hover) hover:text-(--cs-text-primary) transition-colors"
              >
                {{ $t('update.browser_download') }}
              </button>
              <button
                v-if="isBlockedByOtherInstances"
                data-gp-focusable
                @click="applyUpdate"
                class="px-4 py-2 text-xs font-medium rounded-lg bg-emerald-600 text-white hover:opacity-90 transition-opacity shadow-sm"
              >
                {{ $t('update.restart_and_update') }}
              </button>
              <button
                v-else-if="info.autoUpdateAvailable"
                data-gp-focusable
                @click="startAutoUpdate"
                class="px-4 py-2 text-xs font-medium rounded-lg bg-(--cs-accent-blue) text-white hover:opacity-85 transition-opacity shadow-sm"
              >
                {{ $t('update.retry_download') }}
              </button>
            </template>
          </div>
        </div>
      </div>
    </Transition>
  </Teleport>
</template>

<script setup lang="ts">
import { ref, nextTick, computed } from 'vue'
import { useI18n } from 'vue-i18n'
import { RefreshCw } from 'lucide-vue-next'
import { useTheme } from '../utils/themeManager'
import { APP_CONFIG } from '../config'
import type {
  UpdateDownloadErrorPayload,
  UpdateDownloadProgressPayload,
} from '../types/ipc'

type DownloadStatus = 'idle' | 'downloading' | 'cancelling' | 'complete' | 'error'

interface UpdateDialogInfo {
  currentVersion: string
  latestVersion: string
  releaseUrl: string
  releaseNotes: string
  downloadUrl: string
  autoUpdateAvailable: boolean
}

interface DownloadProgress {
  downloaded: number
  total: number
  percent: number
}

const { locale } = useI18n()
const { bgImage, glassEnabled, glassOpacity, glassBlur } = useTheme()

const glassActive = computed(() => glassEnabled.value && !!bgImage.value)

const panelStyle = computed(() => {
  if (!glassActive.value) return {}
  const isLight = document.documentElement.getAttribute('data-theme') === 'light'
  return {
    background: `rgba(var(--cs-card-rgb), ${glassOpacity.value})`,
    backdropFilter: `blur(${glassBlur.value}px) saturate(1.4)`,
    WebkitBackdropFilter: `blur(${glassBlur.value}px) saturate(1.4)`,
    borderColor: isLight ? 'rgba(0, 0, 0, 0.08)' : 'rgba(255, 255, 255, 0.12)',
  }
})

const visible = ref(false)
const overlayRef = ref<HTMLElement | null>(null)
const status = ref<DownloadStatus>('idle')
let debugTimer: ReturnType<typeof setInterval> | null = null

const info = ref<UpdateDialogInfo>({
  currentVersion: '',
  latestVersion: '',
  releaseUrl: '',
  releaseNotes: '',
  downloadUrl: '',
  autoUpdateAvailable: false,
})

const downloadProgress = ref<DownloadProgress>({
  downloaded: 0,
  total: 0,
  percent: 0,
})

const downloadError = ref('')
const downloadErrorCode = ref('')
const isBlockedByOtherInstances = computed(() => downloadErrorCode.value === 'other_instances_running')

function clearDownloadError() {
  downloadError.value = ''
  downloadErrorCode.value = ''
}

function formatBytes(bytes: number): string {
  if (!bytes || bytes === 0) return '0 B'
  const k = 1024
  const sizes = ['B', 'KB', 'MB', 'GB']
  const i = Math.floor(Math.log(bytes) / Math.log(k))
  return parseFloat((bytes / Math.pow(k, i)).toFixed(1)) + ' ' + sizes[i]
}

const progressText = computed(() => {
  if (downloadProgress.value.total > 0) {
    return `${formatBytes(downloadProgress.value.downloaded)} / ${formatBytes(downloadProgress.value.total)} (${downloadProgress.value.percent}%)`
  }
  return `${formatBytes(downloadProgress.value.downloaded)}`
})

function show(updateInfo: UpdateDialogInfo) {
  if (debugTimer) {
    clearInterval(debugTimer)
    debugTimer = null
  }
  info.value = { ...updateInfo }
  status.value = 'idle'
  downloadProgress.value = { downloaded: 0, total: 0, percent: 0 }
  clearDownloadError()
  visible.value = true
  nextTick(() => overlayRef.value?.focus())
}

function handleEsc() {
  if (status.value === 'downloading') {
    cancelDownload()
  } else if (status.value === 'cancelling') {
    return
  } else {
    close()
  }
}

function close() {
  visible.value = false
}

function openBrowserDownload() {
  const isZh = locale.value === 'zh'
  const targetUrl = info.value.downloadUrl || APP_CONFIG.github.latestDownloadUrl
  const mirrorPrefix = APP_CONFIG.github.mirrorUrl.endsWith('/')
    ? APP_CONFIG.github.mirrorUrl
    : `${APP_CONFIG.github.mirrorUrl}/`
  const finalUrl = isZh ? `${mirrorPrefix}${targetUrl}` : targetUrl

  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'open_url', url: finalUrl }))
  } else {
    window.open(finalUrl, '_blank')
  }
  close()
}

function startAutoUpdate() {
  status.value = 'downloading'
  downloadProgress.value = { downloaded: 0, total: 0, percent: 0 }
  clearDownloadError()

  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'start_download_update',
      useMirror: locale.value === 'zh',
    }))
  } else {
    // 调试模式下模拟下载
    let p = 0
    debugTimer = setInterval(() => {
      p += 10
      downloadProgress.value = { downloaded: p * 100000, total: 1000000, percent: p }
      if (p >= 100) {
        if (debugTimer) clearInterval(debugTimer)
        debugTimer = null
        status.value = 'complete'
      }
    }, 200)
  }
}

function cancelDownload() {
  if (status.value !== 'downloading') return
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'cancel_download_update' }))
    status.value = 'cancelling'
  } else {
    if (debugTimer) clearInterval(debugTimer)
    debugTimer = null
    status.value = 'idle'
  }
}

function applyUpdate() {
  if (window.chrome?.webview) {
    window.chrome.webview.postMessage(JSON.stringify({ type: 'apply_update' }))
  }
}

function onDownloadProgress(msg: UpdateDownloadProgressPayload) {
  status.value = 'downloading'
  downloadProgress.value = {
    downloaded: msg.downloaded || 0,
    total: msg.total || 0,
    percent: msg.progress || 0,
  }
}

function onDownloadComplete() {
  status.value = 'complete'
  clearDownloadError()
}

function onDownloadCancelled() {
  status.value = 'idle'
  downloadProgress.value = { downloaded: 0, total: 0, percent: 0 }
  clearDownloadError()
}

function onDownloadError(msg: UpdateDownloadErrorPayload) {
  status.value = 'error'
  downloadErrorCode.value = msg.code || ''
  downloadError.value = msg.error || 'Unknown error'
}

defineExpose({
  show,
  onDownloadProgress,
  onDownloadComplete,
  onDownloadCancelled,
  onDownloadError,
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
