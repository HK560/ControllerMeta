<template>
  <div class="desktop-overlay-frame">
    <slot />

    <!-- 编辑模式遮罩层：解锁时全窗可拖拽并给出清晰视觉提示；锁定时完全移除，保持零遮挡与鼠标穿透 -->
    <div
      v-if="enabled && isEditing"
      class="desktop-overlay-edit-layer"
    >
      <div class="desktop-overlay-edit-badge">
        <Move class="h-3.5 w-3.5 shrink-0" />
        <span>{{ $t('overlay.edit_mode_drag_hint') }}</span>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { onMounted, onUnmounted, ref } from 'vue'
import { Move } from 'lucide-vue-next'

const props = defineProps<{
  enabled?: boolean
  initialEditing?: boolean
}>()

const isEditing = ref(Boolean(props.initialEditing))

function handleHostMessage(event: MessageEvent) {
  let data = event.data
  if (typeof data === 'string') {
    try {
      data = JSON.parse(data)
    } catch {
      return
    }
  }
  if (!data || typeof data !== 'object') return
  if ((data as { type?: string }).type === 'desktop_overlay_edit_mode') {
    isEditing.value = Boolean((data as { editing?: boolean }).editing)
  }
}

onMounted(() => {
  if (!props.enabled) return
  const webview = (window as any).chrome?.webview
  webview?.addEventListener?.('message', handleHostMessage)
})

onUnmounted(() => {
  if (!props.enabled) return
  const webview = (window as any).chrome?.webview
  webview?.removeEventListener?.('message', handleHostMessage)
})
</script>

<style scoped>
.desktop-overlay-frame {
  position: fixed;
  inset: 0;
  background: transparent;
}

.desktop-overlay-edit-layer {
  position: absolute;
  inset: 0;
  z-index: 40;
  display: flex;
  align-items: center;
  justify-content: center;
  border-radius: 12px;
  border: 2px dashed rgba(59, 130, 246, 0.85);
  background: rgba(59, 130, 246, 0.12);
  box-shadow: inset 0 0 0 1px rgba(255, 255, 255, 0.18);
  user-select: none;
  cursor: move;
  app-region: drag;
  -webkit-app-region: drag;
  transition: background-color 0.15s ease, border-color 0.15s ease;
}

.desktop-overlay-edit-layer:hover {
  background: rgba(59, 130, 246, 0.18);
  border-color: rgba(96, 165, 250, 0.98);
}

.desktop-overlay-edit-badge {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  padding: 5px 12px;
  border-radius: 999px;
  background: rgba(15, 23, 42, 0.82);
  color: #f8fafc;
  font-size: 12px;
  font-weight: 600;
  letter-spacing: 0.01em;
  white-space: nowrap;
  box-shadow: 0 4px 14px rgba(0, 0, 0, 0.35), 0 0 0 1px rgba(255, 255, 255, 0.14);
  pointer-events: none;
}
</style>
