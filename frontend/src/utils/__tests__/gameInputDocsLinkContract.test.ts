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

function readLocale(language: 'zh' | 'en' | 'ja'): any {
  return JSON.parse(readRepoFile(`frontend/src/i18n/locales/${language}.json`))
}

test('GameInput runtime notice links to the official docs page', () => {
  const config = readRepoFile('frontend/src/config/index.ts')
  const rumble = readRepoFile('frontend/src/components/RumbleControl.vue')

  assert.match(config, /gameInputDocsUrl: `\$\{officialSiteUrl\}\/docs\/gameinput`/)
  assert.match(rumble, /feature_availability\.gameinput_runtime_unsupported_more/)
  assert.match(rumble, /open_url/)
  assert.match(rumble, /data-gp-focusable[\s\S]*@click\.prevent="openGameInputDocs"/)
})

test('GameInput docs page exists in both site locales and is listed in the sitemap', (t) => {
  if (!existsSync(path.join(repoRoot, 'website'))) {
    t.skip('website/ is not present in standalone client repository')
    return
  }
  for (const locale of ['zh', 'en']) {
    const doc = readRepoFile(`website/src/docs/${locale}/gameinput.md`)
    assert.match(doc, /^---[\s\S]*title:[\s\S]*description:[\s\S]*order:\s*8[\s\S]*---/)
    assert.match(doc, /GameInput Redistributable/)
  }
  assert.match(readRepoFile('website/public/sitemap.xml'), /\/docs\/gameinput/)
})

test('the "learn more" label is translated in every locale', () => {
  for (const language of ['zh', 'en', 'ja'] as const) {
    const label = readLocale(language).feature_availability.gameinput_runtime_unsupported_more
    assert.equal(typeof label, 'string', language)
    assert.ok(label.length > 0, language)
  }
})
