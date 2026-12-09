<template>
  <div class="w-full h-full flex flex-col min-h-0 max-w-6xl mx-auto px-2 py-2">
    <!-- 顶部轻量标题区 -->
    <header class="mb-6 shrink-0">
      <h1 class="text-2xl font-bold text-(--cs-text-primary) tracking-tight">
        {{ $t('tools.drawer.title') }}
      </h1>
      <p class="mt-1 text-sm text-(--cs-text-secondary)">
        {{ $t('tools.drawer.subtitle') }}
      </p>
    </header>

    <!-- 分类抽屉网格区，支持上下滚动 -->
    <div class="flex-1 min-h-0 overflow-y-auto pr-1 space-y-8 pb-8">
      <!-- 分类：内置工具 -->
      <section>
        <h2 class="text-xs font-semibold uppercase tracking-wider text-(--cs-text-secondary) mb-3 px-1">
          {{ $t('tools.drawer.categories.tools') }}
        </h2>
        <div
          class="grid gap-6"
          style="grid-template-columns: repeat(auto-fill, minmax(112px, 1fr));"
        >
          <CsTooltip
            v-for="tool in tools"
            :key="tool.id"
            :text="$t(tool.descriptionKey)"
            position="bottom"
            class="w-full justify-center"
          >
            <button
              type="button"
              data-gp-focusable
              @click="handleOpenTool(tool)"
              class="group w-full flex flex-col items-center gap-2.5 p-2 rounded-2xl transition-all duration-150 focus:outline-none hover:bg-(--cs-bg-card-hover)/60 active:scale-95"
            >
              <!-- 圆角方形应用图标容器（Squircle 观感，图标统一使用 currentColor 跟随主题色） -->
              <div
                class="relative w-18 h-18 rounded-[18px] bg-(--cs-bg-card) border border-(--cs-border) flex items-center justify-center text-(--cs-text-primary) shadow-sm transition-all duration-200 group-hover:-translate-y-0.5 group-hover:border-(--cs-accent-blue) group-hover:text-(--cs-accent-blue) group-hover:shadow-md"
              >
                <component
                  :is="tool.icon"
                  class="w-9 h-9 transition-colors duration-200"
                />

                <!-- 已打开运行状态指示点 -->
                <span
                  v-if="isToolOpen(tool.id)"
                  class="absolute -top-1 -right-1 w-3 h-3 rounded-full bg-(--cs-accent-green) ring-2 ring-(--cs-bg-primary)"
                  :aria-label="$t('tools.drawer.running_badge')"
                />
              </div>

              <!-- 工具名称（居中，最多两行截断） -->
              <span
                class="text-xs font-medium text-(--cs-text-primary) text-center leading-snug line-clamp-2 w-full px-1 group-hover:text-(--cs-accent-blue) transition-colors"
              >
                {{ $t(tool.titleKey) }}
              </span>
            </button>
          </CsTooltip>
        </div>
      </section>

      <!-- 分类：快捷跳转 -->
      <section>
        <h2 class="text-xs font-semibold uppercase tracking-wider text-(--cs-text-secondary) mb-3 px-1">
          {{ $t('tools.drawer.categories.quick_links') }}
        </h2>
        <div
          class="grid gap-6"
          style="grid-template-columns: repeat(auto-fill, minmax(112px, 1fr));"
        >
          <CsTooltip
            v-for="link in quickLinks"
            :key="link.id"
            :text="$t(link.descriptionKey)"
            position="bottom"
            class="w-full justify-center"
          >
            <button
              type="button"
              data-gp-focusable
              @click="handleOpenQuickLink(link)"
              class="group w-full flex flex-col items-center gap-2.5 p-2 rounded-2xl transition-all duration-150 focus:outline-none hover:bg-(--cs-bg-card-hover)/60 active:scale-95"
            >
              <!-- 圆角方形网站图标容器 -->
              <div
                class="relative w-18 h-18 rounded-[18px] bg-(--cs-bg-card) border border-(--cs-border) flex items-center justify-center shadow-sm transition-all duration-200 group-hover:-translate-y-0.5 group-hover:border-(--cs-accent-blue) group-hover:shadow-md"
              >
                <img
                  :src="link.iconSrc"
                  :alt="$t(link.titleKey)"
                  class="w-9 h-9 object-contain rounded-md"
                />

                <!-- 外链提示角标 -->
                <ExternalLink
                  class="absolute top-1.5 right-1.5 w-3 h-3 text-(--cs-text-secondary) opacity-50 transition-all duration-200 group-hover:opacity-100 group-hover:text-(--cs-accent-blue)"
                />
              </div>

              <!-- 网站名称（居中，最多两行截断） -->
              <span
                class="text-xs font-medium text-(--cs-text-primary) text-center leading-snug line-clamp-2 w-full px-1 group-hover:text-(--cs-accent-blue) transition-colors"
              >
                {{ $t(link.titleKey) }}
              </span>
            </button>
          </CsTooltip>
        </div>
      </section>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, onMounted } from 'vue'
import { ExternalLink } from 'lucide-vue-next'
import CsTooltip from '../components/CsTooltip.vue'
import { TOOL_REGISTRY } from '../tools/registry'
import { QUICK_LINKS } from '../tools/quickLinks'
import type { QuickLinkItem, ToolManifest } from '../tools/types'
import { state } from '../composables/useAppState'
import { ipcSend, isWebView2 } from '../utils/themeManager'

const tools = computed(() => TOOL_REGISTRY)
const quickLinks = computed(() => QUICK_LINKS)

function isToolOpen(toolId: string): boolean {
  return state.openToolIds.includes(toolId)
}

function handleOpenTool(tool: ToolManifest) {
  if (isWebView2()) {
    ipcSend({
      type: 'tool_open',
      toolId: tool.id,
    })
    return
  }

  // 非 WebView2（纯浏览器开发预览）时，在新标签页直接打开独立工具壳方便调试
  const previewUrl = new URL(window.location.href)
  previewUrl.searchParams.set('tool-window', '1')
  previewUrl.searchParams.set('tool-id', tool.id)
  previewUrl.searchParams.set('window-id', `preview-${tool.id}`)
  window.open(previewUrl.toString(), `cm_tool_${tool.id}`)
}

function handleOpenQuickLink(link: QuickLinkItem) {
  if (isWebView2()) {
    ipcSend({
      type: 'open_url',
      url: link.url,
    })
    return
  }

  window.open(link.url, '_blank', 'noopener,noreferrer')
}

onMounted(() => {
  if (isWebView2()) {
    ipcSend({ type: 'tool_list_open' })
  }
})
</script>
