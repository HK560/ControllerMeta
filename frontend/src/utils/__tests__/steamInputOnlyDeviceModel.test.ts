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

test('steam input can become a standalone logical device only after matching fails', () => {
  const managerHeader = readRepoFile('include/GamepadManager.h')
  const managerImpl = readRepoFile('src/GamepadManager.cpp')
  const steamDeviceHeader = readRepoFile('include/GamepadSteamInput.h')
  const steamDeviceImpl = readRepoFile('src/GamepadSteamInput.cpp')
  const project = readRepoFile('ControllerMeta.vcxproj')

  assert.match(managerHeader, /m_steamInputDevices/)
  assert.match(managerImpl, /SyncSteamInputDevices/)
  assert.match(managerImpl, /TryFindLocalDeviceForSteamController/)
  assert.match(managerImpl, /m_steamInputDevices\.erase/)

  assert.match(steamDeviceHeader, /class GamepadSteamInput/)
  assert.match(steamDeviceHeader, /GamepadProtocol::SteamInput/)
  assert.match(steamDeviceImpl, /SteamInput\\\\/)
  assert.match(steamDeviceImpl, /steamInputSupported/)
  assert.match(steamDeviceImpl, /steamHandle/)
  assert.match(project, /include\\GamepadSteamInput\.h/)
  assert.match(project, /src\\GamepadSteamInput\.cpp/)
})

test('steam input routing resolves device handle before VID/PID fallback', () => {
  const service = readRepoFile('include/ISteamService.h')
  const nullService = readRepoFile('include/SteamServiceNull.h')
  const implHeader = readRepoFile('include/SteamServiceImpl.h')
  const dataPipeline = readRepoFile('src/DataPipeline.cpp')
  const types = readRepoFile('frontend/src/types/ipc.ts')

  assert.match(service, /virtual SteamControllerInfo FindByHandle\(uint64_t handle\) const = 0;/)
  assert.match(service, /virtual SteamControllerInfo FindByVidPid\(uint16_t vid, uint16_t pid\) const = 0;/)
  assert.match(nullService, /SteamControllerInfo FindByHandle\(uint64_t\) const override/)
  assert.match(implHeader, /SteamControllerInfo FindByHandle\(uint64_t handle\) const override;/)

  assert.match(dataPipeline, /ResolveSteamInputHandle/)
  assert.match(dataPipeline, /GetSteamInputHandle\(\)/)
  assert.match(dataPipeline, /steamInputActive/)
  assert.match(types, /steamInputActive\?: boolean/)
  assert.match(types, /steamHandle\?: string/)
})

test('steam input filters controllers disabled in current Steam session configuration', () => {
  const impl = readRepoFile('src/SteamServiceImpl.cpp')
  const filterHeader = readRepoFile('include/SteamInputSessionFilter.h')

  assert.match(impl, /#include "SteamInputSessionFilter\.h"/)
  assert.match(impl, /GetSessionInputConfigurationSettings\(\)/)
  assert.match(impl, /GetRemotePlaySessionID\(/)
  assert.match(impl, /steam_input::IsControllerEnabledInSession\(/)
  assert.match(filterHeader, /k_ESteamInputConfigurationEnableType_Xbox/)
  assert.match(filterHeader, /k_ESteamInputConfigurationEnableType_Playstation/)
  assert.match(filterHeader, /k_ESteamInputConfigurationEnableType_Switch/)
  assert.match(filterHeader, /k_ESteamInputConfigurationEnableType_Generic/)
})
