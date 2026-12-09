import { ref } from 'vue'

export const uiScale = ref<string>(localStorage.getItem('ui-scale-mode') || '100')

function applyZoom(scale: number): void {
  const finalScale = Math.max(0.5, scale)
  document.body.style.transform = `scale(${finalScale})`
  document.body.style.transformOrigin = 'top left'
  document.body.style.width = `${100 / finalScale}%`
  document.body.style.height = `${100 / finalScale}%`
}

interface UiScaleOptions {
  resizeNativeWindow?: boolean
}

export function setUiScale(mode: string, options: UiScaleOptions = {}): void {
  uiScale.value = mode
  localStorage.setItem('ui-scale-mode', mode)

  const val = parseFloat(mode)
  if (!isNaN(val)) {
    const scale = val / 100
    applyZoom(scale)
    
    // Notify backend to resize the native window proportionally
    if (options.resizeNativeWindow !== false && (window as any).chrome && (window as any).chrome.webview) {
      // Base application size at 100% zoom
      const baseW = 1330
      const baseH = 890
      
      const targetW = Math.round(baseW * scale);
      const targetH = Math.round(baseH * scale);
      
      ;((window as any).chrome.webview as any).postMessage(JSON.stringify({ 
        type: 'resize_window', 
        width: targetW, 
        height: targetH 
      }));
    }
  }
}

export function initScaleManager(): void {
  setUiScale(uiScale.value, { resizeNativeWindow: false })
}
