import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'

test('ReleaseHistoryInfo component exists and fulfills requirements', () => {
  const compPath = path.resolve(process.cwd(), 'src/components/ReleaseHistoryInfo.vue')
  assert.ok(fs.existsSync(compPath), 'ReleaseHistoryInfo.vue must exist')
  const content = fs.readFileSync(compPath, 'utf8')

  // Check collapsible pattern matching OpenSourceInfo
  assert.match(content, /<details[^>]*class="group"/)
  assert.match(content, /<summary[^>]*>/)
  assert.match(content, /cs-card/)

  // Check dynamic fetch logic
  assert.match(content, /api\.github\.com\/repos\/HK560\/ControllerMeta\/releases/)
  assert.match(content, /fetchReleases/)
  assert.match(content, /handleToggle/)
  assert.match(content, /hasLoaded/)
  assert.match(content, /loading/)
  assert.match(content, /error/)

  // Check key release metadata display
  assert.match(content, /tag_name/)
  assert.match(content, /published_at/)
  assert.match(content, /body/)
  assert.match(content, /html_url/)
  assert.match(content, /prerelease/)
})

test('InfoView incorporates ReleaseHistoryInfo component and Steam store button', () => {
  const viewPath = path.resolve(process.cwd(), 'src/views/InfoView.vue')
  const content = fs.readFileSync(viewPath, 'utf8')

  assert.match(content, /import ReleaseHistoryInfo from '\.\.\/components\/ReleaseHistoryInfo\.vue'/)
  assert.match(content, /<ReleaseHistoryInfo\s*\/>/)
  assert.match(content, /https:\/\/store\.steampowered\.com\/app\/4474670\/ControllerMeta\//)
  assert.match(content, /\$t\('about\.steam_store'\)/)
})

test('All locale files contain release_info strings', () => {
  const locales = ['zh', 'en', 'ja']
  for (const loc of locales) {
    const p = path.resolve(process.cwd(), `src/i18n/locales/${loc}.json`)
    assert.ok(fs.existsSync(p), `Locale file ${loc}.json must exist`)
    const json = JSON.parse(fs.readFileSync(p, 'utf8'))

    assert.ok(json.release_info, `release_info must exist in ${loc}.json`)
    assert.ok(json.release_info.title, `release_info.title must exist in ${loc}.json`)
    assert.ok(json.release_info.loading, `release_info.loading must exist in ${loc}.json`)
    assert.ok(json.release_info.error, `release_info.error must exist in ${loc}.json`)
    assert.ok(json.release_info.retry, `release_info.retry must exist in ${loc}.json`)
    assert.ok(json.release_info.view_on_github, `release_info.view_on_github must exist in ${loc}.json`)
    assert.ok(json.release_info.latest, `release_info.latest must exist in ${loc}.json`)
  }
})
