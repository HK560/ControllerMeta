<template>
  <div class="release-history-info">
    <div class="cs-card p-5 rounded-2xl border border-(--cs-border) shadow-sm">
      <details ref="detailsRef" class="group" @toggle="handleToggle">
        <summary class="flex items-center justify-between cursor-pointer list-none outline-none select-none">
          <div class="flex items-center gap-2">
            <Tag class="h-5 w-5 text-(--cs-accent-blue)" />
            <h3 class="text-sm font-bold text-(--cs-text-primary)">{{ t('release_info.title') }}</h3>
            <span v-if="releases.length > 0" class="px-2 py-0.5 text-xs font-semibold rounded-full bg-(--cs-accent-blue)/10 text-(--cs-accent-blue) border border-(--cs-accent-blue)/20">
              {{ releases.length }}
            </span>
          </div>
          <div class="flex items-center gap-2">
            <button
              v-if="hasLoaded"
              data-gp-focusable
              type="button"
              class="p-1 rounded-lg text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:bg-(--cs-bg-card-hover) transition-colors"
              :title="t('release_info.refresh')"
              @click.stop="fetchReleases(true)"
            >
              <RefreshCw class="h-4 w-4" :class="{ 'animate-spin': loading }" />
            </button>
            <ChevronDown class="h-5 w-5 text-(--cs-text-secondary) transition-transform duration-300 group-open:rotate-180" />
          </div>
        </summary>
        
        <div class="mt-4 pt-4 border-t border-(--cs-border)">
          <!-- Loading 状态 -->
          <div v-if="loading && releases.length === 0" class="flex flex-col items-center justify-center py-8 gap-3 text-(--cs-text-secondary)">
            <RefreshCw class="h-6 w-6 animate-spin text-(--cs-accent-blue)" />
            <p class="text-xs">{{ t('release_info.loading') }}</p>
          </div>

          <!-- Error 状态 -->
          <div v-else-if="error && releases.length === 0" class="flex flex-col items-center justify-center py-6 gap-3 text-center">
            <p class="text-xs text-(--cs-accent-red)">{{ error }}</p>
            <div class="flex items-center gap-3">
              <button
                data-gp-focusable
                type="button"
                @click="fetchReleases(true)"
                class="px-3 py-1.5 rounded-xl bg-(--cs-bg-primary) border border-(--cs-border) text-xs font-bold text-(--cs-text-primary) hover:border-(--cs-accent-blue) hover:text-(--cs-accent-blue) transition-all"
              >
                {{ t('release_info.retry') }}
              </button>
              <button
                data-gp-focusable
                type="button"
                @click="openLink(APP_CONFIG.github.releasesPageUrl)"
                class="inline-flex items-center gap-1.5 px-3 py-1.5 rounded-xl bg-(--cs-accent-blue)/10 border border-(--cs-accent-blue)/30 text-xs font-bold text-(--cs-accent-blue) hover:bg-(--cs-accent-blue)/20 transition-all"
              >
                <ExternalLink class="h-3.5 w-3.5" />
                {{ t('release_info.view_on_github') }}
              </button>
            </div>
          </div>

          <!-- Empty 状态 -->
          <div v-else-if="releases.length === 0" class="text-center py-6 text-xs text-(--cs-text-secondary)">
            {{ t('release_info.no_releases') }}
          </div>

          <!-- Releases 列表 -->
          <div v-else class="space-y-4 max-h-[30rem] overflow-y-auto pr-1">
            <div
              v-for="(rel, idx) in releases"
              :key="rel.id"
              class="p-4 rounded-xl bg-(--cs-bg-primary)/60 border border-(--cs-border)/70 space-y-2.5 transition-all hover:border-(--cs-border)"
            >
              <div class="flex flex-wrap items-center justify-between gap-2">
                <div class="flex items-center gap-2 flex-wrap">
                  <span class="text-sm font-bold text-(--cs-text-primary) font-mono">
                    {{ rel.name || rel.tag_name }}
                  </span>
                  <span v-if="idx === 0 && !rel.prerelease" class="px-2 py-0.5 text-[10px] font-bold rounded-full bg-(--cs-accent-green)/10 text-(--cs-accent-green) border border-(--cs-accent-green)/30">
                    {{ t('release_info.latest') }}
                  </span>
                  <span v-if="rel.prerelease" class="px-2 py-0.5 text-[10px] font-bold rounded-full bg-(--cs-accent-orange)/10 text-(--cs-accent-orange) border border-(--cs-accent-orange)/30">
                    {{ t('release_info.prerelease') }}
                  </span>
                </div>
                <div class="flex items-center gap-3">
                  <span class="text-[11px] text-(--cs-text-secondary) opacity-70 font-mono">
                    {{ formatDate(rel.published_at) }}
                  </span>
                  <button
                    data-gp-focusable
                    type="button"
                    class="inline-flex items-center gap-1 text-[11px] text-(--cs-accent-blue) hover:underline"
                    @click="openLink(rel.html_url)"
                  >
                    <ExternalLink class="h-3 w-3" />
                    <span>GitHub</span>
                  </button>
                </div>
              </div>

              <!-- Release Body -->
              <pre
                v-if="rel.body && rel.body.trim()"
                class="bg-(--cs-bg-card)/70 p-3 rounded-lg text-xs text-(--cs-text-secondary) font-mono whitespace-pre-wrap leading-relaxed max-h-48 overflow-y-auto border border-(--cs-border)/40"
              >{{ rel.body.trim() }}</pre>
            </div>
          </div>
        </div>
      </details>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref } from 'vue'
import { Tag, ChevronDown, RefreshCw, ExternalLink } from 'lucide-vue-next'
import { useI18n } from 'vue-i18n'
import { APP_CONFIG } from '../config'

export interface GitHubRelease {
  id: number
  tag_name: string
  name: string
  published_at: string
  body: string
  html_url: string
  prerelease: boolean
  draft: boolean
}

const { t } = useI18n()
const detailsRef = ref<HTMLDetailsElement | null>(null)

const releases = ref<GitHubRelease[]>([])
const loading = ref(false)
const error = ref('')
const hasLoaded = ref(false)

function handleToggle(e: Event) {
  const target = e.target as HTMLDetailsElement
  if (target.open && !hasLoaded.value && !loading.value) {
    fetchReleases()
  }
}

async function fetchReleases(force = false) {
  if (loading.value) return
  if (hasLoaded.value && !force && releases.value.length > 0) return

  loading.value = true
  error.value = ''

  try {
    // Default endpoint: https://api.github.com/repos/HK560/ControllerMeta/releases?per_page=30
    const res = await fetch(APP_CONFIG.github.releasesApiUrl, {
      headers: {
        Accept: 'application/vnd.github.v3+json'
      },
      signal: AbortSignal.timeout(10000)
    })

    if (!res.ok) {
      throw new Error(`HTTP ${res.status}: ${res.statusText}`)
    }

    const data: GitHubRelease[] = await res.json()
    // 过滤草稿发布
    releases.value = (Array.isArray(data) ? data : []).filter(r => !r.draft)
    hasLoaded.value = true
  } catch (err: any) {
    error.value = err?.message || t('release_info.error')
  } finally {
    loading.value = false
  }
}

function formatDate(dateStr: string) {
  if (!dateStr) return ''
  try {
    const d = new Date(dateStr)
    return d.toLocaleDateString(undefined, { year: 'numeric', month: '2-digit', day: '2-digit' })
  } catch {
    return dateStr.split('T')[0] || dateStr
  }
}

function openLink(url: string) {
  if (!url) return
  if ((window as any).chrome && (window as any).chrome.webview) {
    (window as any).chrome.webview.postMessage(JSON.stringify({
      type: 'open_url',
      url: url
    }))
  } else {
    window.open(url, '_blank')
  }
}
</script>

<style scoped>
details summary::-webkit-details-marker {
  display: none;
}
</style>
