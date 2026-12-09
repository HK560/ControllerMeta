import { resolveOverlayRuntimeContext } from './overlayContext.ts'

export interface StorageLike {
  readonly length: number
  key(index: number): string | null
  getItem(key: string): string | null
  setItem(key: string, value: string): void
  removeItem(key: string): void
}

const FRONTEND_SETTINGS_VERSION = 1
const FRONTEND_LOCAL_STORAGE_KEY = 'frontend_local_storage'

const PERSISTED_EXACT_KEYS = new Set([
  'acquisition-mode',
  'auto-check-update',
  'background-push',
  'calculation-method',
  'cm_remote_curve_library_url_v1',
  'data-source',
  'display-metrics-refresh-ms',
  'dpad-crosstalk-include-diagonals',
  'dpad-crosstalk-target',
  'gameinput-acquisition-mode',
  'gameinput-interval-us',
  'latency-algorithm',
  'minimize-to-tray',
  'overlay-enabled',
  'overlay-port',
  'push-interval-ms',
  'report-window-samples',
  'ui-scale-mode',
])

const PERSISTED_PREFIXES = [
  'cm_guide_',
  'cs_',
  'user-',
]

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value)
}

export function shouldPersistFrontendSettingsKey(key: string): boolean {
  if (key === 'user-bg-image') return false
  return PERSISTED_EXACT_KEYS.has(key) || PERSISTED_PREFIXES.some((prefix) => key.startsWith(prefix))
}

export function removeLegacyFrontendSettings(storage: Pick<StorageLike, 'getItem' | 'removeItem'>): boolean {
  if (storage.getItem('user-bg-image') === null) return false
  storage.removeItem('user-bg-image')
  return true
}

export function collectPersistedFrontendSettings(storage: StorageLike): Record<string, string> {
  const entries: Array<[string, string]> = []

  for (let index = 0; index < storage.length; index += 1) {
    const key = storage.key(index)
    if (!key || !shouldPersistFrontendSettingsKey(key)) continue

    const value = storage.getItem(key)
    if (value === null) continue

    entries.push([key, value])
  }

  entries.sort(([left], [right]) => left.localeCompare(right))
  return Object.fromEntries(entries)
}

export function buildFrontendSettingsPayload(storage: StorageLike): string {
  return JSON.stringify({
    frontend_settings_version: FRONTEND_SETTINGS_VERSION,
    [FRONTEND_LOCAL_STORAGE_KEY]: collectPersistedFrontendSettings(storage),
  })
}

export function parseFrontendSettingsPayload(raw: string): Record<string, string> {
  try {
    const parsed = JSON.parse(raw) as unknown
    if (!isRecord(parsed)) return {}

    const storageData = parsed[FRONTEND_LOCAL_STORAGE_KEY]
    if (!isRecord(storageData)) return {}

    const entries: Array<[string, string]> = Object.entries(storageData)
      .filter((entry): entry is [string, string] => {
        const [key, value] = entry
        return shouldPersistFrontendSettingsKey(key) && typeof value === 'string'
      })
      .sort(([left], [right]) => left.localeCompare(right))

    return Object.fromEntries(entries)
  } catch {
    return {}
  }
}

export function restorePersistedFrontendSettings(
  storage: Pick<StorageLike, 'getItem' | 'setItem'>,
  values: Record<string, string>,
  options: { overwrite?: boolean } = {},
): number {
  let restored = 0
  const overwrite = options.overwrite === true

  for (const key of Object.keys(values).sort((left, right) => left.localeCompare(right))) {
    if (!shouldPersistFrontendSettingsKey(key)) continue

    if (!overwrite && storage.getItem(key) !== null) {
      continue
    }

    storage.setItem(key, values[key])
    restored += 1
  }

  return restored
}

function hasWindowContext(): boolean {
  return typeof window !== 'undefined'
}

function isPrimaryWebViewHost(): boolean {
  if (!hasWindowContext()) return false

  const hasWebView2 = !!window.chrome?.webview
  if (!hasWebView2) return false

  const runtimeContext = resolveOverlayRuntimeContext({
    href: window.location.href,
    hasWebView2,
    inIframe: window !== window.parent,
  })

  return !runtimeContext.isOverlayServerClient
}

function requestFrontendSettingsPayload(timeoutMs: number): Promise<string> {
  return new Promise((resolve) => {
    if (!isPrimaryWebViewHost()) {
      resolve('')
      return
    }

    const webview = window.chrome?.webview
    if (!webview) {
      resolve('')
      return
    }

    let settled = false
    const cleanup = () => {
      webview.removeEventListener('message', handleMessage)
      window.clearTimeout(timeoutHandle)
    }
    const finish = (payload: string) => {
      if (settled) return
      settled = true
      cleanup()
      resolve(payload)
    }
    const handleMessage = (event: unknown) => {
      const rawMessage = typeof event === 'object' && event !== null && 'data' in event
        ? (event as { data: unknown }).data
        : null
      const message = typeof rawMessage === 'string'
        ? (() => {
            try {
              return JSON.parse(rawMessage) as unknown
            } catch {
              return rawMessage
            }
          })()
        : rawMessage

      if (!isRecord(message)) return
      if (message.type !== 'settings_data' || typeof message.data !== 'string') return

      finish(message.data)
    }
    const timeoutHandle = window.setTimeout(() => finish(''), timeoutMs)

    webview.addEventListener('message', handleMessage)
    webview.postMessage(JSON.stringify({ type: 'load_settings' }))
  })
}

export async function preloadPersistedFrontendSettingsFromBackend(timeoutMs = 800): Promise<number> {
  if (!isPrimaryWebViewHost()) return 0

  removeLegacyFrontendSettings(window.localStorage)
  const payload = await requestFrontendSettingsPayload(timeoutMs)
  if (!payload) return 0

  const persistedSettings = parseFrontendSettingsPayload(payload)
  return restorePersistedFrontendSettings(window.localStorage, persistedSettings, { overwrite: true })
}

function postFrontendSettingsSnapshot(): void {
  if (!isPrimaryWebViewHost()) return

  window.chrome?.webview?.postMessage(JSON.stringify({
    type: 'save_settings',
    data: buildFrontendSettingsPayload(window.localStorage),
  }))
}

let autoSaveInstalled = false
let saveTimer: number | null = null

function scheduleFrontendSettingsSave(): void {
  if (!isPrimaryWebViewHost()) return

  if (saveTimer !== null) {
    window.clearTimeout(saveTimer)
  }

  saveTimer = window.setTimeout(() => {
    saveTimer = null
    postFrontendSettingsSnapshot()
  }, 120)
}

export function savePersistedFrontendSettingsNow(): void {
  if (saveTimer !== null) {
    window.clearTimeout(saveTimer)
    saveTimer = null
  }
  postFrontendSettingsSnapshot()
}

export function installPersistedFrontendSettingsAutoSave(): void {
  if (!isPrimaryWebViewHost() || autoSaveInstalled || typeof Storage === 'undefined') {
    return
  }

  autoSaveInstalled = true

  const originalSetItem = Storage.prototype.setItem
  const originalRemoveItem = Storage.prototype.removeItem

  Storage.prototype.setItem = function patchedSetItem(this: Storage, key: string, value: string): void {
    originalSetItem.call(this, key, value)

    if (this === window.localStorage && shouldPersistFrontendSettingsKey(key)) {
      scheduleFrontendSettingsSave()
    }
  }

  Storage.prototype.removeItem = function patchedRemoveItem(this: Storage, key: string): void {
    originalRemoveItem.call(this, key)

    if (this === window.localStorage && shouldPersistFrontendSettingsKey(key)) {
      scheduleFrontendSettingsSave()
    }
  }

  window.addEventListener('pagehide', savePersistedFrontendSettingsNow)
  window.addEventListener('beforeunload', savePersistedFrontendSettingsNow)
  postFrontendSettingsSnapshot()
}
