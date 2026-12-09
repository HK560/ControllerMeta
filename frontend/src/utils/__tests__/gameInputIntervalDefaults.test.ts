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

test('gameinput polling interval defaults are aligned to 0.1ms across frontend and backend', () => {
  const settingsView = readRepoFile('frontend/src/views/SettingsView.vue')
  const settingsManager = readRepoFile('include/SettingsManager.h')
  const providerHeader = readRepoFile('include/protocols/GameInputDataProvider.h')

  assert.match(settingsView, /const gameInputIntervalUs = ref\(100\)/)
  assert.match(settingsView, /localStorage\.getItem\('gameinput-interval-us'\) \|\| '100'/)
  assert.match(settingsView, /validIntervals\.includes\(savedGameInputInterval\) \? savedGameInputInterval : 100/)

  assert.match(settingsManager, /uint32_t gameInputIntervalUs = 100; \/\/ 默认 0\.1ms/)
  assert.match(providerHeader, /Polling:\s+独立后台线程以 0\.1ms \(10000Hz\) 间隔轮询 GameInput API/)
  assert.match(providerHeader, /例如：100us = 0\.1ms = 10000Hz, 1000us = 1ms = 1000Hz/)
})
