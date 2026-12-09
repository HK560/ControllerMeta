import { ref, type Ref } from 'vue'

const overlayEnabled: Ref<boolean> = ref(false)
const overlayPort: Ref<number> = ref(0)
const isInitialized: Ref<boolean> = ref(false)

type WebView2Host = NonNullable<NonNullable<Window['chrome']>['webview']>

function getWebView2Host(): WebView2Host | null {
  return window.chrome?.webview ?? null
}

export function initOverlay(): void {
  if (isInitialized.value) return
  isInitialized.value = true

  // Load from local storage
  try {
    overlayEnabled.value = localStorage.getItem('overlay-enabled') === 'true'
  } catch (e) {
    console.error(e)
  }

  // Listen for overlay_info response from backend
  const webview = getWebView2Host()
  if (webview) {
    webview.addEventListener('message', (event: { data: unknown }) => {
      let data = event.data
      if (typeof data === 'string') {
        try { data = JSON.parse(data) } catch {}
      }
      if (data && typeof data === 'object' && (data as { type?: string }).type === 'overlay_info') {
        const info = data as { running?: boolean; port?: number }
        overlayEnabled.value = !!info.running
        overlayPort.value = info.port || 0
      }
    })
  }

  requestOverlayInfo()
}

export function requestOverlayInfo(): void {
  const webview = getWebView2Host()
  if (webview) {
    webview.postMessage(JSON.stringify({ type: 'get_overlay_info' }))
  }
}

export function setOverlayEnabled(val: boolean, port: number | string | null = null): void {
  overlayEnabled.value = val
  try {
    localStorage.setItem('overlay-enabled', val ? 'true' : 'false')
  } catch (e) {
    console.error(e)
  }
  
  const webview = getWebView2Host()
  if (webview) {
    const msg: { type: string; enabled: boolean; port?: number } = { type: 'set_overlay_server', enabled: val }
    if (port !== null) {
      msg.port = typeof port === 'number' ? port : parseInt(port, 10)
      try { localStorage.setItem('overlay-port', String(port)) } catch {}
    }
    webview.postMessage(JSON.stringify(msg))
  }
}

export interface UseOverlayReturn {
  overlayEnabled: Ref<boolean>
  overlayPort: Ref<number>
  setOverlayEnabled: (val: boolean, port?: number | string | null) => void
  requestOverlayInfo: () => void
}

export function useOverlay(): UseOverlayReturn {
  if (!isInitialized.value) {
    initOverlay()
  }
  return { overlayEnabled, overlayPort, setOverlayEnabled, requestOverlayInfo }
}
