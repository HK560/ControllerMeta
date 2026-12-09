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

function assertUsesEffectiveSource(source: string, functionName: string, nextFunctionName: string): void {
  const impl = sliceBetween(
    source,
    `void DataPipeline::${functionName}`,
    `void DataPipeline::${nextFunctionName}`,
  )
  assert.match(
    impl,
    /const bool allowCrossProtocolAssists\s*=\s*m_gamepadManager->AreCrossProtocolAssistsEnabled\(\);/,
  )
  assert.match(impl, /DataSource source = ResolveEffectiveDataSource\(\*device,\s*allowCrossProtocolAssists\);/)
}

test('unified device recognition is a backend-managed persisted setting', () => {
  const header = readRepoFile('include/SettingsManager.h')
  const impl = readRepoFile('src/SettingsManager.cpp')
  assert.match(header, /bool unifiedDeviceRecognitionEnabled\s*=\s*true;/)
  assert.match(impl, /key == "unified_device_recognition_enabled"/)
  assert.match(impl, /doc\.AddMember\("unified_device_recognition_enabled", unifiedDeviceRecognitionEnabled, a\)/)
  assert.match(impl, /doc\.HasMember\("unified_device_recognition_enabled"\).*IsBool\(\)/s)
  assert.match(impl, /void SettingsManager::SaveFrontendSettings[\s\S]*SaveToFile\(\)/)
})

test('unified device recognition has an IPC setter and device list payload field', () => {
  const router = readRepoFile('src/IpcRouter.cpp')
  const types = readRepoFile('frontend/src/types/ipc.ts')
  assert.match(router, /set_unified_device_recognition/)
  assert.match(router, /SetUnifiedDeviceRecognitionEnabled\(enabled\)/)
  assert.match(types, /unifiedDeviceRecognitionEnabled\?: boolean/)
})

test('gamepad manager exposes split-mode control and skips pairing when disabled', () => {
  const header = readRepoFile('include/GamepadManager.h')
  const impl = readRepoFile('src/GamepadManager.cpp')
  const controllerMeta = readRepoFile('src/ControllerMeta.cpp')
  assert.match(header, /void SetUnifiedDeviceRecognitionEnabled\(bool enabled\)/)
  assert.match(header, /bool IsUnifiedDeviceRecognitionEnabled\(\) const/)
  assert.match(impl, /if \(!m_unifiedDeviceRecognitionEnabled\)/)
  assert.match(impl, /SetXInputIndex\(-1\)/)
  assert.match(impl, /m_pairedSlots\[i\] = false/)
  assert.match(controllerMeta, /SetUnifiedDeviceRecognitionEnabled\(\s*SettingsManager::Get\(\)\.unifiedDeviceRecognitionEnabled\s*\)/s)
})

test('steam input handles stay independent in split mode', () => {
  const managerImpl = readRepoFile('src/GamepadManager.cpp')
  const syncStart = managerImpl.indexOf('bool GamepadManager::SyncSteamInputDevices')
  assert.notEqual(syncStart, -1)
  const activeLookupStart = managerImpl.indexOf('std::shared_ptr<IGamepad> GamepadManager::GetActiveDevice', syncStart)
  assert.notEqual(activeLookupStart, -1)
  const syncImpl = managerImpl.slice(syncStart, activeLookupStart)

  assert.match(syncImpl, /if \(unifiedRecognitionEffective\)[\s\S]*TryFindLocalDeviceForSteamController/)
  assert.match(syncImpl, /if \(!unifiedRecognitionEffective\)[\s\S]*m_steamInputDevices\.emplace/)
  assert.match(syncImpl, /clearStaleSteamHandle\(\*pair\.second\)/)
})

test('unified recognition refuses ambiguous cross-protocol identity fallbacks', () => {
  const managerImpl = readRepoFile('src/GamepadManager.cpp')
  const xinputHeader = readRepoFile('include/GamepadXInput.h')
  const xinputImpl = readRepoFile('src/GamepadXInput.cpp')
  const hidImpl = readRepoFile('src/GamepadHID.cpp')
  const steamImpl = readRepoFile('src/SteamServiceImpl.cpp')

  assert.doesNotMatch(xinputHeader, /ResolveUserIndexFromHidPath/)
  assert.doesNotMatch(xinputImpl, /ResolveUserIndexFromHidPath|ResolveXInputContainerId|SetupDiGetClassDevsW/)
  assert.doesNotMatch(managerImpl, /PathIdentifier|ResolveUserIndexFromHidPath/)
  assert.doesNotMatch(hidImpl, /ResolveUserIndexFromHidPath/)
  assert.match(
    hidImpl,
    /btnStatus == HIDP_STATUS_SUCCESS && m_profile[\s\S]*hidButtonsValid = true;/,
  )

  const pairingFallback = sliceBetween(
    managerImpl,
    'Pair by elimination only when the entire system',
    'const bool degraded',
  )
  assert.match(pairingFallback, /xinputHids\.size\(\) == 1/)
  assert.match(pairingFallback, /liveSlots == 1/)
  assert.doesNotMatch(pairingFallback, /SetPairingMethod\("Sequential"\)/)

  assert.match(managerImpl, /m_unifiedRecognitionDegraded/)
  assert.match(managerImpl, /!unmatchedHids\.empty\(\) && !unmatchedSlots\.empty\(\)/)
  assert.match(managerImpl, /UpdateEffectiveRecognitionStateLocked\(\)/)

  const resolvedIndex = sliceBetween(
    hidImpl,
    'int GamepadHID::GetResolvedXInputIndex() const',
    'std::string GamepadHID::GetStateJSON()',
  )
  assert.match(resolvedIndex, /return m_xinputIndex;/)
  assert.doesNotMatch(resolvedIndex, /GetState|devicePath|inferred/)

  const steamFallback = sliceBetween(
    steamImpl,
    'SteamControllerInfo SteamServiceImpl::FindByVidPid',
    'SteamMotionData SteamServiceImpl::GetMotionData',
  )
  assert.match(steamFallback, /SteamControllerInfo uniqueMatch/)
  assert.match(steamFallback, /if \(uniqueMatch\.IsValid\(\)\) return \{\};/)
  assert.doesNotMatch(steamFallback, /if \(match\) return c;/)
  assert.doesNotMatch(steamFallback, /m_controllers\.size\(\) == 1/)
})

test('gameinput devices have a value snapshot and logical wrapper', () => {
  const interfaceHeader = readRepoFile('include/IGamepad.h')
  const helperHeader = readRepoFile('include/GameInputHelper.h')
  const managerHeader = readRepoFile('include/GamepadManager.h')
  const gameInputHeader = readRepoFile('include/GamepadGameInput.h')
  const gameInputImpl = readRepoFile('src/GamepadGameInput.cpp')
  const project = readRepoFile('ControllerMeta.vcxproj')

  assert.match(interfaceHeader, /GameInput/)
  assert.match(helperHeader, /struct DeviceSnapshot/)
  assert.match(helperHeader, /std::vector<DeviceSnapshot> GetDeviceSnapshots\(\) const/)
  assert.match(managerHeader, /m_gameInputDevices/)
  assert.match(gameInputHeader, /class GamepadGameInput final : public IGamepad/)
  assert.match(gameInputImpl, /GameInput\\/)
  assert.match(project, /include\\GamepadGameInput\.h/)
  assert.match(project, /src\\GamepadGameInput\.cpp/)
})

test('split mode disables HID cross-protocol assists', () => {
  const hidHeader = readRepoFile('include/GamepadHID.h')
  const hidImpl = readRepoFile('src/GamepadHID.cpp')
  const pipeline = readRepoFile('src/DataPipeline.cpp')
  const router = readRepoFile('src/IpcRouter.cpp')

  assert.match(hidHeader, /bool SupportsXInput\(\) const override;/)
  assert.match(
    hidImpl,
    /bool GamepadHID::SupportsXInput\(\) const\s*\{[\s\S]*!s_crossProtocolAssistsEnabled\.load[\s\S]*return false;[\s\S]*return m_xinputIndex != -1;[\s\S]*\}/,
  )

  const resolvedIndex = sliceBetween(
    hidImpl,
    'int GamepadHID::GetResolvedXInputIndex() const',
    'std::string GamepadHID::GetStateJSON()',
  )
  const splitModeGuard = resolvedIndex.indexOf('!s_crossProtocolAssistsEnabled.load')
  assert.notEqual(splitModeGuard, -1)
  assert.match(resolvedIndex.slice(splitModeGuard), /return -1;[\s\S]*return m_xinputIndex;/)

  const gameInputTriggerAssist = sliceBetween(
    hidImpl,
    'GameInput 触发器覆盖',
    '摇杆采样记录',
  )
  assert.match(
    gameInputTriggerAssist,
    /crossProtocolAssistsEnabled[\s\S]*m_isGInputIG[\s\S]*GameInputHelper::Instance\(\)\.GetTriggers/,
  )

  const xinputButtonFallback = sliceBetween(
    hidImpl,
    'XInput IG Fallback',
    '统计更新与回报率计算',
  )
  assert.match(xinputButtonFallback, /crossProtocolAssistsEnabled && m_isXInputIG/)

  const resolveSteamInputHandle = sliceBetween(
    pipeline,
    'SteamControllerInfo ResolveSteamInputHandle',
    'DataSource ResolveEffectiveDataSource',
  )
  assert.match(resolveSteamInputHandle, /device\.GetSteamInputHandle\(\)/)
  assert.match(resolveSteamInputHandle, /SteamService\(\)\.FindByHandle\(handle\)/)
  assert.doesNotMatch(resolveSteamInputHandle, /FindByVidPid|allowVidPidFallback/)

  const effectiveDataSource = sliceBetween(
    pipeline,
    'DataSource ResolveEffectiveDataSource',
    'void UpdateHidTriggerOverrideState',
  )
  assert.match(effectiveDataSource, /if \(allowCrossProtocolAssists\)[\s\S]*return device\.GetDataSource\(\)/)
  assert.match(effectiveDataSource, /case GamepadProtocol::HID:[\s\S]*return DataSource::Auto/)
  assert.match(effectiveDataSource, /case GamepadProtocol::XInput:[\s\S]*return DataSource::XInput/)
  assert.match(effectiveDataSource, /case GamepadProtocol::GameInput:[\s\S]*return DataSource::GameInput/)
  assert.match(effectiveDataSource, /case GamepadProtocol::SteamInput:[\s\S]*return DataSource::SteamInput/)

  const rumbleRouting = sliceBetween(
    pipeline,
    'void DataPipeline::InternalSetVibration',
    'void DataPipeline::SetRumbleChannels',
  )
  assert.match(
    rumbleRouting,
    /const bool allowCrossProtocolAssists\s*=\s*m_gamepadManager->AreCrossProtocolAssistsEnabled\(\);/,
  )
  assert.match(rumbleRouting, /DataSource source = ResolveEffectiveDataSource\(\*active,\s*allowCrossProtocolAssists\);/)
  assert.match(
    rumbleRouting,
    /source == DataSource::SteamInput \|\| \(allowCrossProtocolAssists && m_steamInputDataMode\)/,
  )
  assert.match(rumbleRouting, /ResolveSteamInputHandle\(\*active\)/)
  assert.match(rumbleRouting, /active->GetProtocol\(\) == GamepadProtocol::GameInput \|\|[\s\S]*IsUnifiedDeviceRecognitionEnabled\(\)/)
  assert.match(rumbleRouting, /allowGameInputOutput && containerId != GUID_NULL && m_rumbleGameInputGeneration != 0/)

  const flushGamepadData = sliceBetween(
    pipeline,
    'void DataPipeline::FlushGamepadData()',
    'void DataPipeline::FlushIMUData()',
  )
  assert.match(
    flushGamepadData,
    /const bool allowCrossProtocolAssists\s*=\s*m_gamepadManager->AreCrossProtocolAssistsEnabled\(\);/,
  )
  assert.match(flushGamepadData, /DataSource source = ResolveEffectiveDataSource\(\*device,\s*allowCrossProtocolAssists\);/)
  assert.match(
    flushGamepadData,
    /const bool xinputActive\s*=[\s\S]*device->GetProtocol\(\) == GamepadProtocol::XInput[\s\S]*allowCrossProtocolAssists && device->SupportsXInput\(\)/,
  )
  assert.match(
    flushGamepadData,
    /const bool isHardwareGameInputSupported\s*=[\s\S]*device->GetProtocol\(\) == GamepadProtocol::GameInput[\s\S]*allowCrossProtocolAssists && \(device->GetContainerId\(\) != GUID_NULL\)/,
  )
  assert.match(flushGamepadData, /ResolveSteamInputHandle\(\*device\)/)
  assert.match(
    flushGamepadData,
    /source == DataSource::Auto[\s\S]*allowCrossProtocolAssists &&[\s\S]*TryResolveIndependentTriggers/,
  )

  const flushIMUData = sliceBetween(
    pipeline,
    'void DataPipeline::FlushIMUData()',
    'void DataPipeline::PushDeviceListToFrontend()',
  )
  assert.match(
    flushIMUData,
    /const bool allowCrossProtocolAssists\s*=\s*m_gamepadManager->AreCrossProtocolAssistsEnabled\(\);/,
  )
  assert.match(flushIMUData, /DataSource source = ResolveEffectiveDataSource\(\*device,\s*allowCrossProtocolAssists\);/)
  assert.match(
    flushIMUData,
    /source == DataSource::SteamInput \|\| \(allowCrossProtocolAssists && m_steamInputDataMode\)/,
  )
  assert.match(flushIMUData, /if \(source == DataSource::GameInput\)/)

  assertUsesEffectiveSource(pipeline, 'SetActiveSourceRawLatency', 'SetLatencyRecording')
  assertUsesEffectiveSource(pipeline, 'SetLatencyRecording', 'SetLatencyOnlyOnStickChange')
  assertUsesEffectiveSource(pipeline, 'SetLatencyOnlyOnStickChange', 'ClearLatencyHistory')
  assertUsesEffectiveSource(pipeline, 'ClearLatencyHistory', 'SetLatencyAlgorithm')
  assertUsesEffectiveSource(pipeline, 'SetLatencyAlgorithm', 'UpdateTriggerLinkageState')

  const pushDeviceList = sliceBetween(
    pipeline,
    'void DataPipeline::PushDeviceListToFrontend()',
    'void DataPipeline::PostSteamStatus()',
  )
  assert.match(pushDeviceList, /const bool unifiedDeviceRecognitionEnabled\s*=\s*SettingsManager::Get\(\)\.unifiedDeviceRecognitionEnabled;/)
  assert.match(pushDeviceList, /const bool unifiedRecognitionDegraded\s*=\s*m_gamepadManager->IsUnifiedDeviceRecognitionDegraded\(\);/)
  assert.match(pushDeviceList, /const bool allowCrossProtocolAssists\s*=\s*m_gamepadManager->AreCrossProtocolAssistsEnabled\(\);/)
  assert.match(pushDeviceList, /d\.AddMember\("unifiedDeviceRecognitionEnabled",\s*unifiedDeviceRecognitionEnabled,\s*a\)/)
  assert.match(pushDeviceList, /d\.AddMember\("unifiedRecognitionDegraded",\s*unifiedRecognitionDegraded,\s*a\)/)
  assert.match(pushDeviceList, /entry\.AddMember\("dataSourceLocked",\s*!allowCrossProtocolAssists,\s*a\)/)
  assert.match(pushDeviceList, /entry\.AddMember\("protocol",\s*Value\(dev->GetProtocolString\(\)\.c_str\(\),\s*a\),\s*a\)/)
  assert.match(pushDeviceList, /GamepadProtocol::XInput[\s\S]*protocolLabel \+= " " \+ std::to_string\(dev->GetPlayerIndex\(\)\)/)
  assert.match(pushDeviceList, /entry\.AddMember\("protocolLabel",\s*Value\(protocolLabel\.c_str\(\),\s*a\),\s*a\)/)
  assert.match(pushDeviceList, /const DataSource dataSource = ResolveEffectiveDataSource\(\*dev,\s*allowCrossProtocolAssists\);/)
  assert.match(pushDeviceList, /DataSourceToString\(dataSource\)/)
  assert.match(pushDeviceList, /const bool xinputSelectable\s*=\s*allowCrossProtocolAssists && xinputPaired;/)
  assert.match(pushDeviceList, /entry\.AddMember\("xinputSelectable",\s*xinputSelectable,\s*a\)/)
  assert.match(pushDeviceList, /ResolveSteamInputHandle\(\*dev\)/)

  const setDataSourceRoute = sliceBetween(
    router,
    'else if (type == "set_device_data_source")',
    'void IpcRouter::HandleSettingsMessage',
  )
  assert.match(
    setDataSourceRoute,
    /if \(!g_gamepadManager\.AreCrossProtocolAssistsEnabled\(\)\)\s*\{[\s\S]*LogToFrontend[\s\S]*DataPipeline::Get\(\)\.PushDeviceListToFrontend\(\);[\s\S]*return;[\s\S]*\}/,
  )
})

test('frontend exposes unified recognition setting and locked data source UI', () => {
  const types = readRepoFile('frontend/src/types/ipc.ts')
  const appState = readRepoFile('frontend/src/composables/useAppState.ts')
  const ipc = readRepoFile('frontend/src/composables/useIPC.ts')
  const selector = readRepoFile('frontend/src/components/DeviceSelector.vue')
  const inspector = readRepoFile('frontend/src/components/DeviceInspector.vue')
  const settings = readRepoFile('frontend/src/views/SettingsView.vue')
  const en = readRepoFile('frontend/src/i18n/locales/en.json')
  const zh = readRepoFile('frontend/src/i18n/locales/zh.json')

  assert.match(types, /protocolLabel\?: string/)
  assert.match(types, /dataSourceLocked\?: boolean/)
  assert.match(types, /unifiedDeviceRecognitionEnabled: boolean/)
  assert.match(types, /unifiedRecognitionDegraded\?: boolean/)
  assert.match(appState, /unifiedDeviceRecognitionEnabled: true/)
  assert.match(ipc, /state\.unifiedDeviceRecognitionEnabled = msg\.unifiedDeviceRecognitionEnabled !== false/)
  assert.match(ipc, /msg\.unifiedRecognitionDegraded[\s\S]*showAutoBindingUnavailableDialog/)
  assert.match(selector, /dev\?\.protocolLabel/)
  assert.match(inspector, /isDataSourceLocked/)
  assert.match(inspector, /data_source_locked/)
  assert.match(settings, /set_unified_device_recognition/)
  assert.match(settings, /globalState\?\.unifiedDeviceRecognitionEnabled !== false/)
  assert.doesNotMatch(settings, /localStorage\.(?:setItem|getItem)\('unified-device-recognition'/)
  assert.match(en, /settings_unified_device_recognition/)
  assert.match(zh, /settings_unified_device_recognition/)
  assert.match(en, /auto_binding_unavailable/)
  assert.match(zh, /auto_binding_unavailable/)
})
