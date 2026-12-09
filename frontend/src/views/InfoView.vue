<template>
  <div data-guide="info-overview" class="info-view animate-fade-in max-w-4xl mx-auto space-y-6 p-6">
    <!-- Header -->
    <div class="flex items-center justify-between mb-6">
      <h2 class="text-2xl font-black tracking-tight text-(--cs-text-primary)">
        <span class="text-(--cs-accent-blue)">{{ $t('about.title').split(' ')[0] }}</span> {{
          $t('about.title').split(' ').slice(1).join(' ') }}
      </h2>
    </div>

    <!-- Project Info Card -->
    <div class="cs-card p-6 rounded-2xl border border-(--cs-border) shadow-sm">
      <div class="flex items-start gap-4">
        <div class="rounded-xl">
          <img :src="appIcon" alt="Logo" class=" w-36 object-contain" />
        </div>
        <div>
          <h3 class="text-lg font-bold text-(--cs-text-primary)">{{ $t('about.title') }} (v{{ version }})</h3>
          <p class="mt-1 text-[10px] text-(--cs-text-secondary) cs-mono opacity-60">{{ $t('about.build_time') }}:
            {{
              buildTime }}</p>
          <p class="mt-1 text-sm text-(--cs-text-secondary) leading-relaxed">
            {{ $t('about.description') }}
          </p>
  


          <!-- Action Buttons -->
          <div class="mt-6 flex flex-wrap gap-3">
            <button data-gp-focusable @click="openLink(APP_CONFIG.official.siteUrl)"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-xl bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-primary) hover:border-(--cs-accent-blue) hover:text-(--cs-accent-blue) transition-all font-bold text-sm group">
              <ExternalLink class="h-4 w-4 transition-transform" />

              {{ $t('about.official_website') }}
            </button>

            <button data-gp-focusable @click="openLink('https://store.steampowered.com/app/4474670/ControllerMeta/')"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-xl bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-primary) hover:border-(--cs-accent-blue) hover:text-(--cs-accent-blue) transition-all font-bold text-sm group">
              <svg class="h-4 w-4 transition-transform shrink-0" viewBox="0 0 24 24" fill="currentColor">
                <path d="M11.979 0C5.678 0 .511 4.86.022 11.037l6.432 2.658c.545-.371 1.203-.59 1.912-.59.063 0 .125.004.188.006l2.861-4.142V8.91c0-2.495 2.028-4.524 4.524-4.524 2.494 0 4.524 2.031 4.524 4.527s-2.03 4.525-4.524 4.525h-.105l-4.076 2.911c0 .052.004.105.004.159 0 1.875-1.515 3.396-3.39 3.396-1.635 0-3.016-1.173-3.331-2.727L.436 14.87C1.905 20.074 6.702 24 12.38 24c6.627 0 12-5.373 12-12S18.605 0 11.979 0zM7.54 18.217l-1.473-.61c.262.543.714.99 1.314 1.25 1.295.562 2.81-.037 3.374-1.334.316-.728.271-1.519-.071-2.164l-1.574.65c.341.673.137 1.504-.492 1.903-.332.21-.734.258-1.078.105zm8.4-11.455c-1.396 0-2.533 1.137-2.533 2.533 0 1.398 1.137 2.535 2.533 2.535 1.398 0 2.535-1.137 2.535-2.535 0-1.396-1.137-2.533-2.535-2.533zm.007.844c.934 0 1.69.756 1.69 1.689 0 .933-.756 1.69-1.69 1.69-.933 0-1.689-.757-1.689-1.69 0-.933.756-1.689 1.689-1.689z"/>
              </svg>
              {{ $t('about.steam_store') }}
            </button>

            <button data-gp-focusable @click="openLink(APP_CONFIG.official.docsUrl)"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-xl bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-primary) hover:border-(--cs-accent-blue) hover:text-(--cs-accent-blue) transition-all font-bold text-sm group">
              <BookOpen class="h-4 w-4 transition-transform" />
              {{ $t('about.docs') }}
            </button>

            <button data-gp-focusable @click="openLink(APP_CONFIG.github.issuesUrl)"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-xl bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-primary) hover:border-(--cs-accent-red) hover:text-(--cs-accent-red) transition-all font-bold text-sm group">
              <Github class="h-4 w-4 transition-transform" />

              {{ $t('about.feedback') }}
            </button>


            <button data-gp-focusable @click="openLink('https://qm.qq.com/q/PSfZ4nbEUW')"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-xl bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-primary) hover:border-(--cs-accent-blue) hover:text-(--cs-accent-blue) transition-all font-bold text-sm group">
              <MessageSquare class="h-4 w-4 transition-transform" />
              {{ $t('about.qq_group') }}
              <!-- <span class="text-[10px] opacity-60 font-normal ml-1">{{ $t('about.qq_group_num') }}</span> -->
            </button>
          </div>
        </div>
      </div>
    </div>

    <!-- Sponsor Modal -->
    <div v-if="showSponsorModal && !state.isSteamBuild" class="fixed inset-0 z-100 flex items-center justify-center p-4">
      <div class="absolute inset-0 bg-black/60 backdrop-blur-sm" @click="showSponsorModal = false"></div>
      <div
        class="relative bg-(--cs-bg-card) border border-(--cs-border) rounded-2xl p-2 max-w-sm w-full shadow-2xl animate-modal-in">
        <button @click="showSponsorModal = false"
          class="absolute -top-3 -right-3 w-8 h-8 rounded-full bg-(--cs-bg-card) border border-(--cs-border) flex items-center justify-center text-(--cs-text-secondary) hover:text-(--cs-text-primary) shadow-lg">
          <X class="h-5 w-5" />

        </button>
        <img :src="sponsorImg" alt="Sponsor" class="w-full rounded-xl" />
        <div class="p-4 text-center">
          <p class="mb-4 text-sm text-(--cs-text-secondary) font-bold">{{ $t('about.sponsor_amount_any') }}</p>
          <button @click="handleIHaveSponsored()"
            class="w-full py-2.5 rounded-xl bg-(--cs-accent-blue) text-white font-bold text-sm hover:brightness-110 active:scale-95 transition-all shadow-lg shadow-blue-500/20">
            {{ $t('about.i_have_sponsored') }}
          </button>
        </div>
      </div>
    </div>

    <!-- Author Card -->
    <div class="cs-card p-6 rounded-2xl border border-(--cs-border) shadow-sm relative overflow-hidden group">
      <!-- Background decoration -->
      <div
        class="absolute top-0 right-0 p-16 bg-(--cs-accent-blue)/5 rounded-full blur-3xl transform translate-x-1/2 -translate-y-1/2 group-hover:bg-(--cs-accent-blue)/10 transition-colors duration-500">
      </div>

      <div class="relative z-10 flex flex-col md:flex-row items-center md:items-start gap-6">
        <!-- Avatar -->
        <div class="relative shrink-0">
          <div class="w-24 h-24 rounded-full p-1 bg-linear-to-br from-(--cs-accent-blue) to-(--cs-accent-purple)">
            <img :src="avatarUrl" alt="HK560"
              class="w-full h-full object-cover rounded-full border-2 border-(--cs-bg-card) bg-(--cs-bg-primary)"
              @error="handleImageError" />
          </div>
          <!-- Status Indicator -->

        </div>

        <!-- Info -->
        <div class="text-center md:text-left flex-1">
          <h3 class="text-xl font-bold text-(--cs-text-primary)">HK560</h3>
          <p class="text-sm font-medium text-(--cs-accent-blue) mb-2">{{ $t('about.author') }}
          </p>
          <p class="text-sm text-(--cs-text-secondary) italic mb-4">手柄爷，就是爷（bushi）</p>



          <div class="flex flex-wrap justify-center md:justify-start gap-3">
            <a data-gp-focusable href="#" @click.prevent="openLink('https://www.elbadaernu.com/')"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-lg bg-(--cs-bg-primary) border border-(--cs-border) hover:border-(--cs-accent-blue) hover:text-(--cs-accent-blue) transition-all group/btn">
              <Globe class="h-4 w-4" />

              <span>{{ $t('about.website') }}</span>
            </a>

            <a data-gp-focusable href="#" @click.prevent="openLink('https://github.com/HK560')"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-lg bg-(--cs-bg-primary) border border-(--cs-border) hover:border-(--cs-text-primary) hover:text-(--cs-text-primary) transition-all">
              <Github class="h-4 w-4" />

              <span>{{ $t('about.github') }}</span>
            </a>

            <a data-gp-focusable href="#" @click.prevent="openLink('https://space.bilibili.com/7342356')"
              class="inline-flex items-center gap-2 px-4 py-2 rounded-lg bg-(--cs-bg-primary) border border-(--cs-border) hover:border-[#FB7299] hover:text-[#FB7299] transition-all">
              <svg class="h-4 w-4" viewBox="0 0 24 24" xmlns="http://www.w3.org/2000/svg" fill="currentColor">
                <g>
                  <path fill="none" d="M0 0h24v24H0z"></path>
                  <path
                    d="M18.223 3.086a1.25 1.25 0 0 1 0 1.768L17.08 5.996h1.17A3.75 3.75 0 0 1 22 9.747v7.5a3.75 3.75 0 0 1-3.75 3.75H5.75A3.75 3.75 0 0 1 2 17.247v-7.5a3.75 3.75 0 0 1 3.75-3.75h1.166L5.775 4.855a1.25 1.25 0 1 1 1.767-1.768l2.652 2.652c.079.079.145.165.198.257h3.213c.053-.092.12-.18.199-.258l2.651-2.652a1.25 1.25 0 0 1 1.768 0zm.027 5.42H5.75a1.25 1.25 0 0 0-1.247 1.157l-.003.094v7.5c0 .659.51 1.199 1.157 1.246l.093.004h12.5a1.25 1.25 0 0 0 1.247-1.157l.003-.093v-7.5c0-.69-.56-1.25-1.25-1.25zm-10 2.5c.69 0 1.25.56 1.25 1.25v1.25a1.25 1.25 0 1 1-2.5 0v-1.25c0-.69.56-1.25 1.25-1.25zm7.5 0c.69 0 1.25.56 1.25 1.25v1.25a1.25 1.25 0 1 1-2.5 0v-1.25c0-.69.56-1.25 1.25-1.25z">
                  </path>
                </g>
              </svg>
              <span>{{ $t('about.bilibili') }}</span>
            </a>
          </div>
        </div>
      </div>
    </div>

    <!-- Premium Sponsor Section -->
    <div v-if="!state.isSteamBuild"
      class="relative overflow-hidden cs-card p-8 rounded-3xl border border-(--cs-accent-blue)/20 flex flex-col items-center text-center group">

      <div class="relative z-10">
        <div
          class="mb-4 inline-flex items-center justify-center w-12 h-12 rounded-2xl bg-(--cs-accent-blue)/10 text-(--cs-accent-blue) shadow-inner">
          <Heart class="h-6 w-6 animate-heart-beat" />

        </div>

        <h3 class="text-xl font-black text-(--cs-text-primary) mb-2 tracking-tight">
          {{ $t('about.sponsor').split('？')[0] }}?
        </h3>
        <p class="text-sm text-(--cs-text-secondary) mb-6  mx-auto leading-relaxed opacity-80">
          {{ $t('about.sponsor_desc') }}
        </p>

        <button data-gp-focusable @click="handleSponsor"
          class="relative overflow-hidden px-10 py-4 rounded-2xl bg-linear-to-r from-(--cs-accent-blue) to-(--cs-accent-purple) text-white font-black text-sm shadow-[0_10px_25px_-5px_rgba(79,140,255,0.4)] hover:shadow-[0_15px_30px_-5px_rgba(79,140,255,0.5)] hover:-translate-y-0.5 active:translate-y-0 active:scale-95 transition-all duration-300 group/btn">
          <!-- Shimmer effect -->
          <div
            class="absolute inset-0 w-full h-full bg-linear-to-r from-transparent via-white/20 to-transparent -translate-x-full group-hover/btn:animate-shimmer">
          </div>

          <div class="relative flex items-center gap-2">
            <Plus class="h-4 w-4" stroke-width="3" />

            {{ $t('about.sponsor').split('？')[1] || $t('about.sponsor') }}
          </div>
        </button>
      </div>
    </div>
    
    <!-- Release History Section -->
    <ReleaseHistoryInfo />

    <!-- Open Source Info Section -->
    <OpenSourceInfo />

    <!-- Backend Diagnostics Card -->
    <div class="cs-card p-6 rounded-2xl border border-(--cs-border) shadow-sm">
      <div class="flex items-center justify-between gap-2 mb-4">
        <div class="flex items-center gap-2">
          <Terminal class="h-5 w-5 text-(--cs-accent-yellow)" />

          <h3 class="text-sm font-bold uppercase tracking-wider text-(--cs-text-primary)">{{
            $t('about.diagnostics') }}
          </h3>
        </div>
        <div class="flex items-center gap-2">
          <button @click="openLogsFolder"
            class="flex items-center gap-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:border-(--cs-accent-blue) transition-colors">
            <FolderOpen class="h-3 w-3" />

            {{ $t('about.open_logs_folder') }}
          </button>
          <button @click="copyLogs"
            class="flex items-center gap-1 px-2 py-1 text-[10px] rounded bg-(--cs-bg-primary) border border-(--cs-border) text-(--cs-text-secondary) hover:text-(--cs-accent-blue) hover:border-(--cs-accent-blue) transition-colors">
            <Copy class="h-3 w-3" />

            {{ copied ? '✓' : 'Copy' }}
          </button>
        </div>
      </div>

      <div
        class="bg-(--cs-log-bg) rounded-xl p-4 text-xs overflow-y-auto max-h-64 space-y-1 shadow-inner border border-(--cs-border)/50">
        <div v-if="logs.length === 0" class="text-(--cs-text-secondary) italic text-center py-4">
          {{ $t('about.no_messages') }}
        </div>
        <div v-for="log in logs" :key="log.id" class="flex gap-2">
          <span class="text-(--cs-text-secondary) opacity-50 cs-mono">{{ formatTime(log.timestamp) }}</span>
          <span :class="levelClass(log.level)" class="cs-mono">[{{ log.level.toUpperCase() }}]</span>
          <span class="text-(--cs-text-primary)">{{ log.message }}</span>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, inject } from 'vue'
import { state } from '../composables/useAppState'
import { ExternalLink, Github, X, Globe, Heart, Plus, Terminal, Copy, FolderOpen, BookOpen, MessageSquare } from 'lucide-vue-next'
import { useI18n } from 'vue-i18n'
import avatarUrl from '../assets/images/avatar_hk560-modified.png'
import appIcon from '../assets/images/ControllerMeta.png'
import sponsorImg from '../assets/images/赞助.jpg'
import OpenSourceInfo from '../components/OpenSourceInfo.vue'
import ReleaseHistoryInfo from '../components/ReleaseHistoryInfo.vue'
import { APP_CONFIG } from '../config'

const { locale } = useI18n()

const props = defineProps({
  logs: { type: Array, default: () => [] }
})

const version = __APP_VERSION__
const buildTime = __BUILD_TIME__
const copied = ref(false)
const showSponsorModal = ref(false)
const toast = inject('toast')

function handleSponsor() {
  if (locale.value.startsWith('zh')) {
    showSponsorModal.value = true
  } else {
    openLink('https://www.patreon.com/posts/buy-me-coffee-151359672?utm_medium=clipboard_copy&utm_source=copyLink&utm_campaign=postshare_creator&utm_content=join_link')
  }
}

function copyLogs() {
  const text = props.logs
    .map(l => `${formatTime(l.timestamp)} [${l.level.toUpperCase()}] ${l.message}`)
    .join('\n')
  navigator.clipboard.writeText(text).then(() => {
    copied.value = true
    setTimeout(() => { copied.value = false }, 2000)
  })
}

function openLogsFolder() {
  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'open_logs_folder'
    }))
  }
}

function formatTime(ts) {
  const d = new Date(ts)
  return d.toLocaleTimeString('en-GB', { hour12: false })
}

function levelClass(level) {
  switch (level) {
    case 'error': return 'text-(--cs-accent-red) font-bold'
    case 'warn': return 'text-(--cs-accent-yellow) font-bold'
    case 'debug': return 'text-(--cs-text-secondary)'
    default: return 'text-(--cs-accent-blue) font-bold'
  }
}

function openLink(url) {
  // Send to parent/native to open
  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.postMessage(JSON.stringify({
      type: 'open_url',
      url: url
    }))
  } else {
    window.open(url, '_blank')
  }
}

function handleIHaveSponsored() {
  toast?.show("我喜欢你呀！❤️", 'success', 5000)
  showSponsorModal.value = false
}

function handleImageError(e) {
  // Silence is golden
}
</script>

<style scoped>
.animate-fade-in {
  animation: fadeIn 0.4s ease-out;
}

@keyframes fadeIn {
  from {
    opacity: 0;
    transform: translateY(10px);
  }

  to {
    opacity: 1;
    transform: translateY(0);
  }
}

@keyframes modalIn {
  from {
    opacity: 0;
    scale: 0.9;
    transform: translateY(20px);
  }

  to {
    opacity: 1;
    scale: 1;
    transform: translateY(0);
  }
}

@keyframes heartBeat {
  0% {
    transform: scale(1);
  }

  14% {
    transform: scale(1.1);
  }

  28% {
    transform: scale(1);
  }

  42% {
    transform: scale(1.1);
  }

  70% {
    transform: scale(1);
  }
}

@keyframes shimmer {
  100% {
    transform: translateX(100%);
  }
}

.animate-heart-beat {
  animation: heartBeat 2s infinite cubic-bezier(0.4, 0, 0.6, 1);
}

.animate-shimmer {
  animation: shimmer 2s infinite;
}
</style>
