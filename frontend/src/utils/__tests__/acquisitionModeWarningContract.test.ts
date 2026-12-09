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

function readLocale(relativePath: string): any {
  return JSON.parse(readRepoFile(relativePath))
}

test('acquisition mode locales include standard mode overlay warning in zh, en, and ja', () => {
  const zh = readLocale('frontend/src/i18n/locales/zh.json')
  const en = readLocale('frontend/src/i18n/locales/en.json')
  const ja = readLocale('frontend/src/i18n/locales/ja.json')

  assert.ok(zh.settings_acquisition_mode_wm_warning)
  assert.match(zh.settings_acquisition_mode_wm_warning, /外部覆盖层/)

  assert.ok(en.settings_acquisition_mode_wm_warning)
  assert.match(en.settings_acquisition_mode_wm_warning, /external overlays/i)

  assert.ok(ja.settings_acquisition_mode_wm_warning)
  assert.match(ja.settings_acquisition_mode_wm_warning, /外部オーバーレイ/)
})

test('SettingsView is the only entry point that switches acquisition mode and warns on wm_input', () => {
  const settings = readRepoFile('frontend/src/views/SettingsView.vue')

  assert.match(
    settings,
    /mode === 'wm_input' && oldMode !== 'wm_input'[\s\S]*?toast\?\.show\(t\('settings_acquisition_mode_wm_warning'\),\s*'warning',\s*5000\)/
  )

  // Dashboard 曾有一个 DIR/LEG 快切徽标，已随采集模式收敛到设置页一并移除。
  // 这里守住「仪表盘不再直接切换采集模式」，避免复活出第二条写入路径。
  const dashboard = readRepoFile('frontend/src/components/Dashboard.vue')
  assert.doesNotMatch(dashboard, /set_acquisition_mode/)
})
