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

function sliceBetween(source: string, startNeedle: string, endNeedle: string): string {
  const start = source.indexOf(startNeedle)
  assert.notEqual(start, -1, `Missing start marker: ${startNeedle}`)

  const end = source.indexOf(endNeedle, start + startNeedle.length)
  assert.notEqual(end, -1, `Missing end marker: ${endNeedle}`)

  return source.slice(start, end)
}

test('realtime WM_INPUT push is gated to the active HID device', () => {
  const controllerMeta = readRepoFile('src/ControllerMeta.cpp')
  const managerHeader = readRepoFile('include/GamepadManager.h')
  const managerImpl = readRepoFile('src/GamepadManager.cpp')

  const wmInput = sliceBetween(
    controllerMeta,
    'case WM_INPUT:',
    'case WM_INPUT_DEVICE_CHANGE:',
  )
  assert.match(wmInput, /case WM_INPUT:\s*\{/)
  assert.match(wmInput, /return DefWindowProc\(hwnd, WM_INPUT, wParam, lParam\);\s*\}/)
  assert.match(wmInput, /const bool activeInputDevice\s*=\s*g_gamepadManager\.ProcessInput\(lParam\);/)
  assert.match(
    wmInput,
    /if \(activeInputDevice && DataPipeline::Get\(\)\.IsRealtimePush\(\)/,
  )

  assert.match(managerHeader, /bool ProcessInput\(LPARAM lParam\);/)

  const processInput = sliceBetween(
    managerImpl,
    'bool GamepadManager::ProcessInput(LPARAM lParam)',
    'void GamepadManager::ProcessArrival',
  )
  assert.match(processInput, /activeInputDevice\s*=\s*\(GetActiveDeviceLocked\(\)(\.get\(\))?\s*==\s*device(\.get\(\))?\);/)
  assert.match(processInput, /return activeInputDevice;\s*\/\/\s*Direct HID/)
  assert.match(processInput, /return activeInputDevice;\s*\}\s*$/)
})
