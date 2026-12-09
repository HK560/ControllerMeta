import test from 'node:test'
import assert from 'node:assert/strict'

import {
  buildFrontendSettingsPayload,
  collectPersistedFrontendSettings,
  parseFrontendSettingsPayload,
  removeLegacyFrontendSettings,
  restorePersistedFrontendSettings,
} from '../frontendSettingsPersistence.ts'

class MemoryStorage {
  private readonly data = new Map<string, string>()

  constructor(initial?: Record<string, string>) {
    if (!initial) return
    for (const [key, value] of Object.entries(initial)) {
      this.data.set(key, value)
    }
  }

  get length() {
    return this.data.size
  }

  key(index: number) {
    return Array.from(this.data.keys())[index] ?? null
  }

  getItem(key: string) {
    return this.data.get(key) ?? null
  }

  setItem(key: string, value: string) {
    this.data.set(key, value)
  }

  removeItem(key: string) {
    this.data.delete(key)
  }
}

test('collects only the frontend settings keys we want mirrored into settings.json', () => {
  const storage = new MemoryStorage({
    'auto-check-update': 'true',
    'background-push': 'true',
    'display-metrics-refresh-ms': '250',
    'dpad-crosstalk-target': '120',
    'dpad-crosstalk-include-diagonals': 'false',
    'user-bg-image': `data:image/png;base64,${'A'.repeat(2 * 1024 * 1024)}`,
    'user-theme': 'dark',
    'cs_motion_autoreset': 'true',
    'cm_remote_curve_library_url_v1': 'https://example.com/library.json',
    'cm_curve_tool_library_v1': '[{\"huge\":true}]',
    'cm_curve_tool_session_v1': '{\"draft\":true}',
    'cm_sse_url': 'http://localhost:24560/events',
    'random-key': 'ignore-me',
  })

  assert.deepEqual(collectPersistedFrontendSettings(storage), {
    'auto-check-update': 'true',
    'background-push': 'true',
    'display-metrics-refresh-ms': '250',
    'dpad-crosstalk-include-diagonals': 'false',
    'dpad-crosstalk-target': '120',
    'cm_remote_curve_library_url_v1': 'https://example.com/library.json',
    'cs_motion_autoreset': 'true',
    'user-theme': 'dark',
  })
})

test('round-trips the persisted frontend settings payload', () => {
  const storage = new MemoryStorage({
    'user-theme': 'light',
    'ui-scale-mode': '125',
  })

  const payload = buildFrontendSettingsPayload(storage)

  assert.deepEqual(parseFrontendSettingsPayload(payload), {
    'ui-scale-mode': '125',
    'user-theme': 'light',
  })
})

test('drops legacy background image data from backend mirrors', () => {
  const values = parseFrontendSettingsPayload(JSON.stringify({
    frontend_local_storage: {
      'user-bg-image': `data:image/png;base64,${'A'.repeat(1024)}`,
      'user-theme': 'light',
    },
  }))

  assert.deepEqual(values, { 'user-theme': 'light' })
})

test('removes only the legacy background image key during startup migration', () => {
  const storage = new MemoryStorage({
    'user-bg-image': 'data:image/png;base64,legacy',
    'user-theme': 'dark',
  })

  assert.equal(removeLegacyFrontendSettings(storage), true)
  assert.equal(storage.getItem('user-bg-image'), null)
  assert.equal(storage.getItem('user-theme'), 'dark')
  assert.equal(removeLegacyFrontendSettings(storage), false)
})

test('restores missing keys without clobbering existing local storage by default', () => {
  const storage = new MemoryStorage({
    'user-theme': 'light',
  })

  const restored = restorePersistedFrontendSettings(storage, {
    'background-push': 'true',
    'user-theme': 'dark',
  })

  assert.equal(restored, 1)
  assert.equal(storage.getItem('background-push'), 'true')
  assert.equal(storage.getItem('user-theme'), 'light')
})

test('can overwrite existing local storage when the backend mirror should win', () => {
  const storage = new MemoryStorage({
    'user-theme': 'light',
  })

  const restored = restorePersistedFrontendSettings(storage, {
    'user-theme': 'dark',
  }, {
    overwrite: true,
  })

  assert.equal(restored, 1)
  assert.equal(storage.getItem('user-theme'), 'dark')
})

test('ignores malformed or unrelated settings payloads', () => {
  assert.deepEqual(parseFrontendSettingsPayload('{not-json}'), {})
  assert.deepEqual(
    parseFrontendSettingsPayload(JSON.stringify({ hello: 'world' })),
    {},
  )
})

test('drops non-string values from persisted frontend settings', () => {
  assert.deepEqual(parseFrontendSettingsPayload(JSON.stringify({
    frontend_local_storage: {
      'auto-check-update': true,
      'background-push': 1,
      'user-theme': 'dark',
      'ui-scale-mode': '125',
    },
  })), {
    'ui-scale-mode': '125',
    'user-theme': 'dark',
  })
})
