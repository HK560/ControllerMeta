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

test('main window placement is persisted as a backend-managed setting', () => {
  const settingsHeader = readRepoFile('include/SettingsManager.h')
  const settingsImpl = readRepoFile('src/SettingsManager.cpp')

  assert.match(settingsHeader, /struct MainWindowPlacementSettings/)
  assert.match(settingsHeader, /MainWindowPlacementSettings mainWindowPlacement/)

  for (const key of [
    'main_window_placement',
    'x',
    'y',
    'width',
    'height',
    'maximized',
  ]) {
    assert.match(settingsImpl, new RegExp(`"${key}"`))
  }

  assert.match(settingsImpl, /key == "main_window_placement"/)
  assert.match(settingsImpl, /doc\.AddMember\("main_window_placement", mainWindowPlacementObj, a\)/)
  assert.match(settingsImpl, /doc\.HasMember\("main_window_placement"\).*IsObject\(\)/s)
  assert.match(settingsImpl, /void SettingsManager::SaveFrontendSettings[\s\S]*SaveToFile\(\)/)
})

test('main window creation restores and saves validated placement', () => {
  const controllerMeta = readRepoFile('src/ControllerMeta.cpp')

  assert.match(controllerMeta, /ResolveInitialMainWindowPlacement/)
  assert.match(controllerMeta, /ValidateAndClampMainWindowRect/)
  assert.match(controllerMeta, /CaptureMainWindowPlacement\(hwnd\)/)
  assert.match(controllerMeta, /SaveMainWindowPlacement\(hwnd\)/)
  assert.match(controllerMeta, /MonitorFromRect\([^)]*MONITOR_DEFAULTTONULL/)

  const restoreIndex = controllerMeta.indexOf('ResolveInitialMainWindowPlacement')
  const createWindowIndex = controllerMeta.indexOf('CreateWindowExW')
  const saveOnCloseIndex = controllerMeta.indexOf('case WM_CLOSE:')
  const saveCallIndex = controllerMeta.indexOf('SaveMainWindowPlacement(hwnd)', saveOnCloseIndex)

  assert.ok(restoreIndex >= 0 && restoreIndex < createWindowIndex)
  assert.ok(saveOnCloseIndex >= 0 && saveCallIndex > saveOnCloseIndex)
})
