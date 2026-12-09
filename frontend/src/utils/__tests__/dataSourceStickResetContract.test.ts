import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const dashboardPath = path.resolve(__dirname, '../../views/DashboardView.vue')
const ipcPath = path.resolve(__dirname, '../../composables/useIPC.ts')

test('switching devices or data sources resets every dashboard stick plot', () => {
  const source = readFileSync(dashboardPath, 'utf8')

  assert.equal(source.match(/:resetSignal="stickSourceRevision"/g)?.length, 4)
  assert.match(source, /const stickSourceRevision = ref\(0\)/)
  assert.match(source, /activeDeviceDataSource/)
  assert.match(source, /activeStickSourceKey/)
  assert.match(source, /selectedDeviceId/)
  assert.match(source, /watch\(activeStickSourceKey,[\s\S]*stickSourceRevision\.value\+\+/)

  const ipcSource = readFileSync(ipcPath, 'utf8')
  assert.match(
    ipcSource,
    /msg\.type === 'device_list'[\s\S]*applyDeviceListState\(msg\)/,
  )
})
