import test from 'node:test'
import assert from 'node:assert/strict'
import { existsSync, readFileSync } from 'node:fs'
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

test('consumer-control descriptors cannot control an unbounded allocation or overflow loop', () => {
  const header = readRepoFile('include/GamepadHID.h')
  const impl = readRepoFile('src/GamepadHID.cpp')

  assert.match(header, /ULONG m_consumerControlUsageCapacity\s*=\s*0/)
  assert.match(impl, /kMaxConsumerControlUsages\s*=\s*64/)
  assert.match(impl, /HidP_MaxUsageListLength\(HidP_Input,\s*0x000C/)
  assert.match(impl, /HIDP_STATUS_BUFFER_TOO_SMALL/)
  assert.doesNotMatch(impl, /for\s*\(\s*USAGE\s+\w+\s*=.*<=/)
})

test('deprecated SDL controller integration is absent from runtime and build paths', () => {
  const removedPaths = [
    'include/SDLMappingHelper.h',
    'src/SDLMappingHelper.cpp',
    'include/GamepadMappings.h',
    'src/GamepadMappings.cpp',
    'assets/gamecontrollerdb.txt',
    'thirdparty/SDL3-3.4.2',
  ]
  for (const relativePath of removedPaths) {
    assert.equal(existsSync(path.join(repoRoot, relativePath)), false, `${relativePath} must be removed`)
  }

  const integrationFiles = [
    'include/GamepadHID.h',
    'src/GamepadHID.cpp',
    'src/GamepadManager.cpp',
    'src/ControllerMeta.cpp',
    'ControllerMeta.vcxproj',
    'ControllerMeta.vcxproj.filters',
    'ControllerMeta.rc',
    'include/resource.h',
    'scripts/gen_compile_commands.py',
    'frontend/src/components/DeviceInspector.vue',
  ]
  for (const relativePath of integrationFiles) {
    if (relativePath === 'scripts/gen_compile_commands.py' && !existsSync(path.join(repoRoot, relativePath))) {
      continue
    }
    assert.doesNotMatch(
      readRepoFile(relativePath),
      /\bSDL(?:2|3)?\b|SDLMappingHelper|GamepadMappings|gamecontrollerdb/i,
      `${relativePath} still contains deprecated SDL controller integration`,
    )
  }
})

test('all HID discovery paths queue work instead of initializing drivers on the UI thread', () => {
  const header = readRepoFile('include/GamepadManager.h')
  const impl = readRepoFile('src/GamepadManager.cpp')
  const register = sliceBetween(impl, 'bool GamepadManager::Register', 'bool GamepadManager::ProcessInput')
  const input = sliceBetween(impl, 'bool GamepadManager::ProcessInput', 'void GamepadManager::ProcessArrival')
  const arrival = sliceBetween(impl, 'void GamepadManager::ProcessArrival', 'bool GamepadManager::DiscoverDevice')
  const monitor = sliceBetween(impl, 'void GamepadManager::MonitorUpdate', 'IGamepad* GamepadManager::TryFindLocalDeviceForSteamController')

  assert.match(register, /m_initialHidScanPending\s*=\s*true/)
  assert.doesNotMatch(register, /DiscoverDevice\(dev\.hDevice\)/)
  assert.match(arrival, /QueueInitialHidScan\([\s\S]*QueueDeviceDiscovery\(dev\.hDevice\)/)
  assert.match(input, /QueueDeviceDiscovery\(hDevice\)/)
  assert.doesNotMatch(input, /DiscoverDevice\(hDevice\)/)
  assert.match(arrival, /QueueDeviceDiscovery\(hDevice\)/)
  assert.doesNotMatch(arrival, /DiscoverDevice\(hDevice\)/)
  assert.match(monitor, /ProcessPendingDeviceDiscovery\(\)/)
  assert.match(header, /DiscoverDevice\(HANDLE hDevice, uint64_t expectedGeneration\)/)
  assert.match(impl, /\+\+m_hidDiscoveryGenerations\[hDevice\]/)
  assert.match(impl, /m_hidDiscoveryGenerations\[hDevice\]\s*!=\s*expectedGeneration/)

  const endMarker = impl.includes('std::shared_ptr<GamepadHID> GamepadManager::GetHIDDevice')
    ? 'std::shared_ptr<GamepadHID> GamepadManager::GetHIDDevice'
    : 'GamepadHID* GamepadManager::GetHIDDevice'
  const discover = sliceBetween(impl, 'bool GamepadManager::DiscoverDevice', endMarker)
  assert.ok(discover.indexOf('device->StartDirectPoll()') < discover.indexOf('m_hidDevices[hDevice] = std::move(device)'))
})

test('worker messages are marshalled before touching WebView2', () => {
  const header = readRepoFile('include/AppHost.h')
  const impl = readRepoFile('src/AppHost.cpp')

  assert.match(header, /void SetUiDispatcher\(HWND hwnd, DWORD threadId\)/)
  assert.match(header, /std::mutex\s+m_logQueueMutex/)
  assert.match(impl, /m_uiThreadId[\s\S]*GetCurrentThreadId\(\)/)
  assert.match(impl, /PostMessage\([^\n]*WM_APP \+ 50/)
})

test('active-device lookup shares the existing WM_INPUT lock', () => {
  const header = readRepoFile('include/GamepadManager.h')
  const impl = readRepoFile('src/GamepadManager.cpp')
  const input = sliceBetween(impl, 'bool GamepadManager::ProcessInput', 'void GamepadManager::ProcessArrival')

  assert.match(header, /(std::shared_ptr<IGamepad>|IGamepad\*)\s+GetActiveDeviceLocked\(\)/)
  assert.match(input, /GetActiveDeviceLocked\(\)(\.get\(\))?\s*==\s*device(\.get\(\))?/)
  assert.doesNotMatch(input, /GetActiveDevice\(\)(\.get\(\))?\s*==\s*device/)
})

test('device lifecycle logs cover protocols without adding per-report logging', () => {
  const manager = readRepoFile('src/GamepadManager.cpp')
  const hid = readRepoFile('src/GamepadHID.cpp')
  const xinput = readRepoFile('src/GamepadXInput.cpp')
  const gameInput = readRepoFile('src/GameInputHelper.cpp')
  const dinput = readRepoFile('src/GamepadDInput.cpp')

  assert.match(manager, /\[HID\]\[Scan\][\s\S]*\[HID\]\[Binding\]/)
  assert.match(manager, /\[XInput\]\[Match\][\s\S]*method=%s/)
  assert.match(manager, /std::unordered_map<GamepadHID\*, int> prevPairings/)
  assert.match(readRepoFile('include/GamepadHID.h'), /if \(index < 0\) m_xcPairingMethod = "None"/)
  assert.match(manager, /\[SteamInput\]\[Binding\]/)
  assert.match(hid, /\[HID\]\[Recognition\][\s\S]*\[HID\]\[Handshake\]/)
  assert.match(xinput, /\[XInput\]\[Scan\] API loaded/)
  assert.match(xinput, /std::mutex s_xInputApiMutex[\s\S]*InitializeAPI\(\)[\s\S]*lock\(s_xInputApiMutex\)/)
  assert.match(gameInput, /\[GameInput\]\[Scan\][\s\S]*\[GameInput\]\[Binding\]/)
  assert.match(dinput, /\[DirectInput\]\[Recognition\][\s\S]*\[DirectInput\]\[Handshake\]/)

  const processInput = sliceBetween(manager, 'bool GamepadManager::ProcessInput', 'void GamepadManager::ProcessArrival')
  const queueDiscovery = sliceBetween(manager, 'void GamepadManager::QueueDeviceDiscovery', 'void GamepadManager::ProcessPendingDeviceDiscovery')
  assert.doesNotMatch(processInput, /\[(?:HID|XInput|GameInput|SteamInput|DirectHID)\]\[(?:Scan|Recognition|Handshake|Match|Binding)\]/)
  assert.doesNotMatch(queueDiscovery, /LogToFrontend/)
  assert.match(manager, /m_loggedHidDiscoveryFailureGenerations\.emplace/)

  const parseReports = sliceBetween(hid, 'void GamepadHID::ParseHidReport', 'void GamepadHID::OverrideTriggers')
  assert.doesNotMatch(parseReports, /\[(?:HID|XInput|GameInput|SteamInput)\]\[(?:Scan|Recognition|Handshake|Match|Binding)\]/)
})

test('startup settings handshake and persistence avoid redundant blocking I/O', () => {
  const controller = readRepoFile('src/ControllerMeta.cpp')
  const router = readRepoFile('src/IpcRouter.cpp')
  const settings = readRepoFile('src/SettingsManager.cpp')

  const ready = sliceBetween(controller, 'void OnWebViewReady()', '// ─── Data Push to Frontend')
  assert.ok(ready.indexOf('SetWebView(g_webview)') < ready.indexOf('Navigate('))

  const frontendReady = sliceBetween(router, 'if (type == "frontend_ready")', 'else if (type == "open_url")')
  assert.doesNotMatch(frontendReady, /SetWebView/)

  const loadSettings = sliceBetween(router, 'else if (type == "load_settings")', 'else if (type == "save_user_device")')
  assert.match(loadSettings, /LoadFrontendSettings\(\)/)
  assert.doesNotMatch(loadSettings, /LoadFromFile\(\)/)

  const saveFrontend = sliceBetween(settings, 'void SettingsManager::SaveFrontendSettings', 'std::string SettingsManager::LoadFrontendSettings')
  assert.match(saveFrontend, /nextMirror\s*==\s*m_frontendSettingsMirrorJson/)
  assert.match(saveFrontend, /m_frontendSettingsNeedsRewrite/)
  assert.match(saveFrontend, /SaveToFile\(\)/)
  assert.doesNotMatch(saveFrontend, /std::ofstream/)

  const loadFrontend = sliceBetween(settings, 'std::string SettingsManager::LoadFrontendSettings', '// ─── 陀螺仪零偏管理实现')
  assert.match(loadFrontend, /return m_frontendSettingsMirrorJson/)
  assert.doesNotMatch(loadFrontend, /std::ifstream/)
  assert.match(settings, /frontend_local_storage[\s\S]*user-bg-image/)

})
