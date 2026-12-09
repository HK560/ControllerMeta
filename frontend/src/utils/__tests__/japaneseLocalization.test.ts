import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

type LocaleRecord = Record<string, unknown>

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const repoRoot = path.resolve(__dirname, '../../../..')

function readLocale(language: 'en' | 'ja'): LocaleRecord {
  const localePath = path.join(repoRoot, `frontend/src/i18n/locales/${language}.json`)
  return JSON.parse(readFileSync(localePath, 'utf8')) as LocaleRecord
}

function flattenLocale(
  value: LocaleRecord,
  prefix = '',
  output: Record<string, string> = {},
): Record<string, string> {
  for (const [key, entry] of Object.entries(value)) {
    const fullKey = prefix.length > 0 ? `${prefix}.${key}` : key
    if (entry !== null && typeof entry === 'object' && !Array.isArray(entry)) {
      flattenLocale(entry as LocaleRecord, fullKey, output)
    } else {
      output[fullKey] = String(entry)
    }
  }
  return output
}

function placeholders(value: string): readonly string[] {
  return [...value.matchAll(/\{([A-Za-z0-9_]+)\}/g)]
    .map(match => match[1])
    .sort()
}

const en = readLocale('en') as any
const ja = readLocale('ja') as any

test('Japanese locale preserves the English key and interpolation contract', () => {
  const flatEn = flattenLocale(en)
  const flatJa = flattenLocale(ja)

  assert.deepEqual(Object.keys(flatJa).sort(), Object.keys(flatEn).sort())
  for (const key of Object.keys(flatEn)) {
    assert.deepEqual(placeholders(flatJa[key]), placeholders(flatEn[key]), key)
  }
})

test('Japanese locale uses the reviewed UI wording', () => {
  assert.equal(ja.update.download_complete, 'ダウンロードが完了しました。再起動して更新を適用できます。')
  assert.equal(ja.dashboard.uniqueValue, '異なる値')
  assert.equal(ja.tests.unique_values, '異なる値の数')
  assert.equal(ja.latency.nav_title, 'ポーリングレートと遅延解析')
  assert.equal(ja.curve_tool.library_title, 'カーブライブラリ')
  assert.equal(ja.curve_tool.transfer_curve, 'カーブを入出力')
  assert.equal(ja.curve_tool.transfer_title, 'カーブのインポート／エクスポート')
  assert.equal(ja.curve_tool.community_submit_confirm, '送信する')
  assert.equal(ja.button_detection.released, '解放')
  assert.equal(ja.button_detection.stat_frequency, '入力変化頻度')
  assert.equal(ja.button_detection.stat_report_rate, 'ポーリングレート')
  assert.equal(ja.push_interval.title, 'データ送信間隔')
  assert.equal(ja.motion.title, 'モーションセンサー（IMU）')
})

test('Japanese diagnostic copy retains the context needed to interpret results', () => {
  assert.match(ja.motion.sample_rate_tooltip, /0x30[\s\S]*3 個[\s\S]*3000 Hz/)
  assert.match(ja.steam_input_warning.native_blocked_message, /HID[\s\S]*振動[\s\S]*トリガー軸/)
  assert.match(ja.stick.circularity_help, /品質を判断することはできません/)
  assert.match(ja.report_window.desc, /変動[\s\S]*OS キュー[\s\S]*公称値/)
  assert.match(ja.hid_monitor.buttons_hex_hint, /生の Usage[\s\S]*マッピング結果/)
  assert.match(ja.hid_monitor.trigger_pair_hint, /プロトコル層[\s\S]*0～255/)
  assert.match(ja.gameinput_mode.desc, /GameInput ランタイム[\s\S]*コールバック/)
})

test('Japanese locale does not contain the reviewed mistranslations', () => {
  const serialized = JSON.stringify(ja)
  assert.doesNotMatch(serialized, /固有値|カーブラブラリ|コミュニティ庫|同源項目|中心にから|Dualsense 5/)
})
