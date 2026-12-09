import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const repoRoot = path.resolve(__dirname, '../../../..')

function readRepoFile(relativePath: string): string {
  return readFileSync(path.join(repoRoot, relativePath), 'utf8')
}

test('push interval defaults are aligned to 8ms across frontend and backend entry points', () => {
  const settingsView = readRepoFile('frontend/src/views/SettingsView.vue')
  const appVue = readRepoFile('frontend/src/App.vue')
  const controllerMeta = readRepoFile('src/ControllerMeta.cpp')
  const zhLocale = readRepoFile('frontend/src/i18n/locales/zh.json')
  const enLocale = readRepoFile('frontend/src/i18n/locales/en.json')

  assert.match(settingsView, /const PUSH_INTERVAL_OPTIONS = \[8, 4, 2, 1, 0\]/)
  assert.match(settingsView, /const pushIntervalMs = ref\(8\)/)
  assert.match(settingsView, /savedIntervalRaw !== null \? parseInt\(savedIntervalRaw, 10\) : 8/)
  assert.match(settingsView, /PUSH_INTERVAL_OPTIONS\.includes\(savedInterval\) \? savedInterval : 8/)

  assert.match(appVue, /const validPushIntervals = new Set\(\[8, 4, 2, 1, 0\]\)/)
  assert.match(appVue, /parseInt\(savedPushIntervalRaw \|\| '8', 10\)/)
  assert.match(appVue, /validPushIntervals\.has\(parsedPushInterval\)/)
  assert.match(appVue, /\?\s*parsedPushInterval\s*:\s*8/)

  assert.match(controllerMeta, /const UINT TIMER_INTERVAL_MS = 8;/)
  assert.match(zhLocale, /"off_label": "8ms（默认）"/)
  assert.match(enLocale, /"off_label": "8ms \(Default\)"/)
})
