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

function readFunctionBody(source: string, functionName: string): string {
  const marker = `${functionName}(`
  const signatureIndex = source.indexOf(marker)
  assert.notEqual(signatureIndex, -1, `${functionName} should exist`)

  const bodyStart = source.indexOf('{', signatureIndex)
  assert.notEqual(bodyStart, -1, `${functionName} should have a function body`)

  let depth = 0
  for (let index = bodyStart; index < source.length; index += 1) {
    const char = source[index]
    if (char === '{') {
      depth += 1
    } else if (char === '}') {
      depth -= 1
      if (depth === 0) {
        return source.slice(bodyStart, index + 1)
      }
    }
  }

  assert.fail(`${functionName} body should be balanced`)
}

test('steam input vdf installer stays behind SteamService and persists install state', () => {
  const service = readRepoFile('include/ISteamService.h')
  const nullService = readRepoFile('include/SteamServiceNull.h')
  const implHeader = readRepoFile('include/SteamServiceImpl.h')
  const settingsHeader = readRepoFile('include/SettingsManager.h')
  const settingsImpl = readRepoFile('src/SettingsManager.cpp')

  assert.match(service, /virtual bool EnsureSteamInputVdfInstalled\(\) = 0;/)
  assert.match(nullService, /bool EnsureSteamInputVdfInstalled\(\) override \{ return false; \}/)
  assert.match(implHeader, /bool EnsureSteamInputVdfInstalled\(\) override;/)

  assert.match(settingsHeader, /bool steamInputVdfInstalled = false;/)
  assert.match(settingsHeader, /uint32_t steamInputVdfInstalledAppId = 0;/)
  assert.match(settingsHeader, /uint32_t steamInputVdfInstalledAccountId = 0;/)
  assert.match(settingsHeader, /std::string steamInputVdfInstallSignature;/)

  for (const key of [
    'steam_input_vdf_installed',
    'steam_input_vdf_installed_appid',
    'steam_input_vdf_installed_accountid',
    'steam_input_vdf_install_signature',
  ]) {
    assert.match(settingsImpl, new RegExp(`"${key}"`))
  }
})

test('steam input vdf installer uses Steam-specific path sources and startup order', () => {
  const impl = readRepoFile('src/SteamServiceImpl.cpp')
  const controllerMeta = readRepoFile('src/ControllerMeta.cpp')

  assert.match(impl, /kSteamInputConfigsAppId = 241100/)
  assert.match(impl, /GetSteamClientRootPath/)
  assert.match(impl, /SteamPath/)
  assert.match(impl, /InstallPath/)
  assert.match(impl, /GetSteamControllerConfigsRootPath/)
  assert.match(impl, /GetAppInstallDir\(kSteamInputConfigsAppId/)
  assert.match(impl, /GetAccountID\(\)/)
  assert.match(impl, /steaminputVDF/)
  assert.match(impl, /steam_input/)
  assert.match(impl, /copy_file/)
  assert.match(impl, /steamInputVdfInstallSignature/)

  const loadSettingsIndex = controllerMeta.indexOf('SettingsManager::Get().LoadFromFile();')
  const installIndex = controllerMeta.indexOf('SteamService().EnsureSteamInputVdfInstalled();')
  const pipelineIndex = controllerMeta.indexOf('DataPipeline::Get().Initialize')
  assert.notEqual(loadSettingsIndex, -1)
  assert.notEqual(installIndex, -1)
  assert.notEqual(pipelineIndex, -1)
  assert.ok(loadSettingsIndex < installIndex)
  assert.ok(installIndex < pipelineIndex)
})

test('steam input action manifest loading does not treat IGA files as explicit manifests', () => {
  const impl = readRepoFile('src/SteamServiceImpl.cpp')

  assert.match(impl, /IsSteamInputActionManifestFile/)
  assert.match(impl, /No explicit action manifest override found/)
  assert.match(impl, /SetInputActionManifestFilePath/)

  const actionManifestCandidates = readFunctionBody(impl, 'BuildActionManifestCandidates')
  assert.doesNotMatch(actionManifestCandidates, /game_actions_/)
  assert.doesNotMatch(actionManifestCandidates, /controller_config/)

  const vdfSourceDiscovery = readFunctionBody(impl, 'DiscoverSteamInputVdfSources')
  assert.match(vdfSourceDiscovery, /game_actions_/)
})
