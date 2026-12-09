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

test('steam builds expose steam user identity only through SteamService', () => {
  const service = readRepoFile('include/ISteamService.h')
  const nullService = readRepoFile('include/SteamServiceNull.h')
  const implHeader = readRepoFile('include/SteamServiceImpl.h')
  const impl = readRepoFile('src/SteamServiceImpl.cpp')

  assert.match(service, /virtual bool IsSteamBuild\(\) const = 0;/)
  assert.match(service, /virtual uint64_t GetSteamId64\(\) const = 0;/)
  assert.match(nullService, /bool IsSteamBuild\(\) const override \{ return false; \}/)
  assert.match(nullService, /uint64_t GetSteamId64\(\) const override \{ return 0; \}/)
  assert.match(implHeader, /bool IsSteamBuild\(\) const override \{ return true; \}/)
  assert.match(implHeader, /uint64_t GetSteamId64\(\) const override;/)
  assert.match(impl, /GetSteamID\(\)\.ConvertToUint64\(\)/)
})

test('steam storage paths are separated by build type and steam user', () => {
  const controllerMeta = readRepoFile('src/ControllerMeta.cpp')

  assert.match(controllerMeta, /struct StorageScope/)
  assert.match(controllerMeta, /bool steamBuild = false;/)
  assert.match(controllerMeta, /uint64_t steamId64 = 0;/)
  assert.match(controllerMeta, /ControllerMetaSteam\\\\users\\\\/)
  assert.match(controllerMeta, /ControllerMetaSteam\\\\offline/)
  assert.match(controllerMeta, /BuildInstanceConfig\(launchParameters\.instanceId, storageScope\)/)
  assert.match(controllerMeta, /SteamService\(\)\.RestartIfNecessary\(\)/)
  assert.match(controllerMeta, /SteamService\(\)\.Init\(\)/)
  assert.match(controllerMeta, /SteamService\(\)\.GetSteamId64\(\)/)
})

test('background image upload keeps originals but rejects files above the cloud limit', () => {
  const router = readRepoFile('src/IpcRouter.cpp')
  const enLocale = readRepoFile('frontend/src/i18n/locales/en.json')
  const zhLocale = readRepoFile('frontend/src/i18n/locales/zh.json')

  assert.match(router, /kMaxBackgroundImageBytes = 32ull \* 1024ull \* 1024ull/)
  assert.match(router, /std::filesystem::file_size\(ofn\.lpstrFile/)
  assert.match(router, /imageSize > kMaxBackgroundImageBytes/)
  assert.match(router, /AppHost::Get\(\)\.ShowToast\("toast\.background_image_too_large", "warn", 3500\)/)
  assert.match(router, /CopyFileW\(ofn\.lpstrFile, bgPath\.c_str\(\), FALSE\)/)
  assert.match(enLocale, /"background_image_too_large": "Background image is too large\. The maximum size is 32 MB\."/)
  assert.match(zhLocale, /"background_image_too_large": "背景图片过大，最大支持 32MB。"/)
})

test('steam builds disable update checks in backend and frontend', () => {
  const updateChecker = readRepoFile('src/UpdateChecker.cpp')
  const dataPipeline = readRepoFile('src/DataPipeline.cpp')
  const appState = readRepoFile('frontend/src/composables/useAppState.ts')
  const ipc = readRepoFile('frontend/src/composables/useIPC.ts')
  const settings = readRepoFile('frontend/src/composables/useSettings.ts')
  const settingsView = readRepoFile('frontend/src/views/SettingsView.vue')
  const appVue = readRepoFile('frontend/src/App.vue')

  assert.match(updateChecker, /SteamService\(\)\.IsSteamBuild\(\)/)
  assert.match(updateChecker, /Skipped update check in Steam build/)
  assert.match(updateChecker, /PostUpdateResult\("idle"\)/)
  assert.match(dataPipeline, /d\.AddMember\("isSteamBuild", SteamService\(\)\.IsSteamBuild\(\), a\);/)
  assert.match(appState, /isSteamBuild: false,/)
  assert.match(ipc, /state\.isSteamBuild = !!msg\.isSteamBuild/)
  assert.match(ipc, /if \(state\.isSteamBuild\) \{/)
  assert.match(settings, /state\.isSteamBuild/)
  assert.match(settingsView, /<template v-if="!globalState\?\.isSteamBuild">/)
  assert.match(appVue, /hasUpdate && !state\.isSteamBuild/)
})
