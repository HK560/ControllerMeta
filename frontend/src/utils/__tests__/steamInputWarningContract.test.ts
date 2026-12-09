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

function readLocale(relativePath: string): any {
  return JSON.parse(readRepoFile(relativePath))
}

test('steam status exposes active SteamInput controller state for warning dialogs', () => {
  const pipeline = readRepoFile('src/DataPipeline.cpp')
  const types = readRepoFile('frontend/src/types/ipc.ts')

  assert.match(pipeline, /d\.AddMember\("steamInputActive",\s*!controllers\.empty\(\),\s*a\)/)
  assert.match(pipeline, /d\.AddMember\("controllerCount",\s*static_cast<int>\(controllers\.size\(\)\),\s*a\)/)
  assert.match(types, /steamInputActive\?: boolean/)
  assert.match(types, /controllerCount\?: number/)
})

test('frontend shows modal warnings for active or unavailable SteamInput', () => {
  const app = readRepoFile('frontend/src/App.vue')
  const config = readRepoFile('frontend/src/config/index.ts')
  const ipc = readRepoFile('frontend/src/composables/useIPC.ts')
  const inspector = readRepoFile('frontend/src/components/DeviceInspector.vue')
  const dialog = readRepoFile('frontend/src/components/ConfirmDialog.vue')
  const zh = readLocale('frontend/src/i18n/locales/zh.json')
  const en = readLocale('frontend/src/i18n/locales/en.json')
  const ja = readLocale('frontend/src/i18n/locales/ja.json')

  assert.match(app, /handleBackendMessage\([\s\S]*confirmDialogRef/)
  assert.match(ipc, /showSteamInputWarningDialog/)
  assert.match(ipc, /steam_input_warning\.native_blocked_title/)
  assert.match(ipc, /steam_input_warning\.native_blocked_message/)
  assert.match(ipc, /steamInputActive/)

  assert.match(inspector, /steamInputUnavailable/)
  assert.match(inspector, /steam_input_warning\.enable_required_title/)
  assert.match(inspector, /steam_input_warning\.enable_required_message/)
  assert.match(inspector, /setDataSource\(opt\)/)

  assert.match(dialog, /hideCancel/)
  assert.match(zh.steam_input_warning.native_blocked_message, /HID[\s\S]*震动[\s\S]*扳机合轴/)
  assert.match(en.steam_input_warning.native_blocked_message, /HID[\s\S]*vibration[\s\S]*merged trigger/)

  // 弹窗里的“查看指南”链接必须指向已发布的 Steam Input 文档。
  assert.match(config, /steamInputDocsUrl: `\$\{officialSiteUrl\}\/docs\/steam-input-setup`/)
  assert.match(ipc, /steam_input_warning\.docs_link/)
  assert.match(ipc, /APP_CONFIG\.official\.steamInputDocsUrl/)
  assert.match(inspector, /steam_input_warning\.docs_link/)
  assert.match(inspector, /APP_CONFIG\.official\.steamInputDocsUrl/)
  assert.match(dialog, /opts\.linkUrl/)
  assert.match(dialog, /open_url/)

  for (const locale of [zh, en, ja]) {
    assert.equal(typeof locale.steam_input_warning.docs_link, 'string')
    assert.ok(locale.steam_input_warning.docs_link.length > 0)
  }
})

test('Steam Input guide is published in both site locales and listed in the sitemap', (t) => {
  if (!existsSync(path.join(repoRoot, 'website'))) {
    t.skip('website/ is not present in standalone client repository')
    return
  }
  for (const locale of ['zh', 'en']) {
    const doc = readRepoFile(`website/src/docs/${locale}/steam-input-setup.md`)
    assert.match(doc, /^---[\s\S]*order:\s*6[\s\S]*---/)
    assert.match(doc, /Steam Input/)
  }
  assert.match(readRepoFile('website/public/sitemap.xml'), /\/docs\/steam-input-setup/)
})
