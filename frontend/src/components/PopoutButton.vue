<template>
  <button
    class="popout-btn group relative"
    @click="$emit('popout')"
    :title="$t('stick.popout')"
  >
    <!-- PiP icon (inline SVG to avoid extra dependency) -->
    <svg width="14" height="14" viewBox="0 0 24 24" fill="none"
      stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
      <rect x="2" y="3" width="20" height="14" rx="2" />
      <rect x="12" y="9" width="10" height="10" rx="2" />
    </svg>

    <!-- Tooltip -->
    <span class="popout-btn__tip">{{ $t('stick.popout') }}</span>
  </button>
</template>

<script setup>
defineEmits(['popout'])
</script>

<style scoped>
.popout-btn {
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 4px; /* match p-1 style */
  font-size: 10px;
  border-radius: 4px;
  background: transparent;
  color: var(--cs-text-secondary);
  border: 1px solid transparent;
  cursor: pointer;
  transition: all 0.15s;
}

.popout-btn:hover {
  background: var(--cs-bg-card-hover);
  color: var(--cs-accent-blue);
}

.popout-btn__tip {
  position: absolute;
  bottom: calc(100% + 6px);
  right: 0;
  padding: 4px 8px;
  background: var(--cs-bg-tooltip);
  color: var(--cs-text-tooltip);
  font-size: 10px;
  border-radius: 6px;
  border: 1px solid var(--cs-border);
  white-space: nowrap;
  pointer-events: none;
  opacity: 0;
  transition: opacity 0.15s;
  z-index: 50;
}

.popout-btn:hover .popout-btn__tip {
  opacity: 1;
}
</style>
