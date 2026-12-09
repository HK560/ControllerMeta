import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { dirname, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = dirname(fileURLToPath(import.meta.url))
const repoRoot = resolve(__dirname, '../../../..')

function readRepoFile(relativePath: string): string {
  return readFileSync(resolve(repoRoot, relativePath), 'utf8')
}

function sliceBetween(source: string, startMarker: string, endMarker: string): string {
  const start = source.indexOf(startMarker)
  assert.notEqual(start, -1, `missing marker: ${startMarker}`)
  const end = source.indexOf(endMarker, start)
  assert.notEqual(end, -1, `missing marker: ${endMarker}`)
  return source.slice(start, end)
}

test('HID discovery deduplicates stale handles by normalized DevicePath and stops replaced polls outside lock', () => {
  const impl = readRepoFile('src/GamepadManager.cpp')
  const discover = sliceBetween(impl, 'bool GamepadManager::DiscoverDevice', 'void GamepadManager::SetSelectedDeviceId')

  assert.match(discover, /NormalizeDevicePathForCompare\(device->GetDevicePath\(\)\)/)
  assert.match(discover, /NormalizeDevicePathForCompare\(it->second->GetDevicePath\(\)\)\s*==\s*normalizedNewPath/)
  assert.match(discover, /replacedDevices\.push_back\(std::move\(it->second\)\)/)
  assert.match(discover, /replacedDevices\[i\]->StopDirectPoll\(\)/)
  assert.ok(
    discover.indexOf('m_hidDevices[hDevice] = std::move(device)') < discover.indexOf('replacedDevices[i]->StopDirectPoll()'),
    'replaced HID device DirectPoll must be stopped after releasing m_deviceMutex',
  )
})

test('HID reconciliation prunes stale handles, caches ignored non-gamepad handles, and wires WM_DEVICECHANGE + WM_APP+4', () => {
  const header = readRepoFile('include/GamepadManager.h')
  const manager = readRepoFile('src/GamepadManager.cpp')
  const hid = readRepoFile('src/GamepadHID.cpp')
  const mainWnd = readRepoFile('src/ControllerMeta.cpp')

  assert.match(header, /m_ignoredHidDeviceGenerations/)
  assert.match(header, /void RequestHidReconcile\(\)/)
  assert.match(header, /bool ReconcileHidDevices\(\)/)

  const reconcile = sliceBetween(manager, 'bool GamepadManager::ReconcileHidDevices', 'void GamepadManager::ForceResetDevices')
  assert.match(reconcile, /GetRawInputDeviceList/)
  assert.match(reconcile, /liveHidHandles\.find\(it->first\)\s*==\s*liveHidHandles\.end\(\)/)
  assert.match(reconcile, /m_ignoredHidDeviceGenerations\.erase\(it\)/)
  assert.match(reconcile, /stale\.device->StopDirectPoll\(\)/)

  const stopPoll = sliceBetween(hid, 'void GamepadHID::StopDirectPoll', 'void GamepadHID::DirectPollThreadFunc')
  assert.match(stopPoll, /!m_directPollActive\.load\(\)\s*&&\s*!m_pollThread\.joinable\(\)/)
  assert.match(hid, /PostMessage\(m_notifyHwnd,\s*WM_APP \+ 4,\s*0,\s*0\)/)

  assert.match(mainWnd, /case 0x0219:[\s\S]*?g_gamepadManager\.RequestHidReconcile\(\)/)
  assert.match(mainWnd, /case WM_APP \+ 4:\s*g_gamepadManager\.RequestHidReconcile\(\);/)
})

test('HID reconciliation verifies missing handles outside mutex before pruning to tolerate Steam Input GetRawInputDeviceList hooks', () => {
  const manager = readRepoFile('src/GamepadManager.cpp')
  const helper = sliceBetween(manager, 'bool IsRawInputHidHandleStillAlive', 'bool IsNullGuid')
  const reconcile = sliceBetween(manager, 'bool GamepadManager::ReconcileHidDevices', 'void GamepadManager::ForceResetDevices')

  assert.match(helper, /GetRawInputDeviceInfoW\(hDevice,\s*RIDI_DEVICEINFO/)
  assert.match(helper, /GetRawInputDeviceInfoW\(hDevice,\s*RIDI_DEVICENAME/)
  assert.match(helper, /interfaceCr == CR_NO_SUCH_DEVICE_INTERFACE/)
  assert.match(helper, /CM_Locate_DevNodeW\(&devInst,\s*instanceId,\s*CM_LOCATE_DEVNODE_NORMAL\)/)

  assert.match(reconcile, /IsRawInputHidHandleStillAlive\(/)
  assert.match(reconcile, /liveHidHandles\.insert\(candidate\.handle\)/)
  assert.match(reconcile, /for\s*\(void\* handle : enumeratedHidHandles\)/)

  const probeSection = sliceBetween(reconcile, 'for (const auto& candidate : missingHidCandidates)', 'struct StaleEntry')
  assert.doesNotMatch(probeSection, /m_deviceMutex/, 'secondary HID liveness probe must execute outside m_deviceMutex')
  assert.ok(
    reconcile.indexOf('IsRawInputHidHandleStillAlive(') < reconcile.indexOf('staleDevices.push_back('),
    'missing HID handles must be probed before pruning stale devices',
  )
})

test('force_reset_devices defers list push until MonitorUpdate completes rescan and exposes UI refresh control', () => {
  const manager = readRepoFile('src/GamepadManager.cpp')
  const router = readRepoFile('src/IpcRouter.cpp')
  const selector = readRepoFile('frontend/src/components/DeviceSelector.vue')
  const app = readRepoFile('frontend/src/App.vue')
  const zh = readRepoFile('frontend/src/i18n/locales/zh.json')
  const en = readRepoFile('frontend/src/i18n/locales/en.json')
  const ja = readRepoFile('frontend/src/i18n/locales/ja.json')

  const forceReset = sliceBetween(manager, 'void GamepadManager::ForceResetDevices', 'std::shared_ptr<GamepadHID> GamepadManager::GetHIDDevice')
  assert.match(forceReset, /m_forceListPushPending\.store\(true/)
  assert.doesNotMatch(forceReset, /PostMessage\([^\n]*WM_APP \+ 2/)

  const monitor = sliceBetween(manager, 'void GamepadManager::MonitorUpdate', 'IGamepad* GamepadManager::TryFindLocalDeviceForSteamController')
  assert.match(monitor, /m_forceListPushPending\.exchange\(false/)

  assert.match(router, /\{\s*"force_reset_devices",\s*MessageCategory::Gamepad\s*\}/)
  const routeHandler = sliceBetween(router, 'else if (type == "force_reset_devices")', 'else if (type == "get_device_detail"')
  assert.match(routeHandler, /g_gamepadManager\.ForceResetDevices\(\)/)
  assert.doesNotMatch(routeHandler, /PushDeviceListToFrontend\(\)/)

  assert.match(selector, /RefreshCw/)
  assert.match(selector, /emit\('refresh'\)/)
  assert.match(selector, /device_inspector\.force_reset_devices/)
  assert.match(app, /@refresh="handleForceResetDevices"/)
  assert.match(app, /type:\s*'force_reset_devices'/)
  assert.match(zh, /"force_reset_devices":/)
  assert.match(en, /"force_reset_devices":/)
  assert.match(ja, /"force_reset_devices":/)
})
