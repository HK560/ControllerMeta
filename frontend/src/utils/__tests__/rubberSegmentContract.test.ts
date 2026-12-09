import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'

test('RubberSegment component exists and satisfies Vue Bits interface and enhancements', () => {
  const compPath = path.resolve(process.cwd(), 'src/components/RubberSegment.vue')
  assert.ok(fs.existsSync(compPath), 'RubberSegment.vue component must exist')
  const content = fs.readFileSync(compPath, 'utf8')

  assert.match(content, /@hugeicons\/vue/)
  assert.match(content, /HugeiconsIcon/)
  assert.match(content, /motion-v/)
  assert.match(content, /items:\s*RubberSegmentItem<T>\[\]/)
  assert.match(content, /modelValue\?: T/)
  assert.match(content, /value\?: T/)
  assert.match(content, /update:modelValue/)
  assert.match(content, /role="radiogroup"/)
  assert.match(content, /role="radio"/)
  assert.match(content, /data-gp-focusable/)
  assert.match(content, /fullWidth\?: boolean/)
  assert.match(content, /hint\?: string/)
  assert.match(content, /sublabel\?: string/)
})

test('SettingsView uses RubberSegment for all segmented controls including dual-line options', () => {
  const filePath = path.resolve(process.cwd(), 'src/views/SettingsView.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import RubberSegment from '\.\.\/components\/RubberSegment\.vue'/)
  assert.match(content, /:items="languageOptions"/)
  assert.match(content, /:items="themeOptions"/)
  assert.match(content, /:items="pollingModeOptions"/)
  assert.match(content, /:items="calculationMethodOptions"/)
  assert.match(content, /:items="gameInputAcquisitionModeOptions"/)
  assert.match(content, /:items="reportWindowOptions"/)
  assert.match(content, /:items="gameInputIntervalOptions"/)
  assert.match(content, /:items="displayMetricsOptions"/)
  assert.match(content, /:items="pushIntervalOptions"/)
})

test('LatencyView uses RubberSegment for algorithm mode selection', () => {
  const filePath = path.resolve(process.cwd(), 'src/views/LatencyView.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import RubberSegment from '\.\.\/components\/RubberSegment\.vue'/)
  assert.match(content, /<RubberSegment[^>]+:model-value="algorithm"/)
})

test('Dashboard uses RubberSegment for sampling limit with clear tooltip button', () => {
  const filePath = path.resolve(process.cwd(), 'src/components/Dashboard.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import RubberSegment from '\.\/RubberSegment\.vue'/)
  assert.match(content, /<RubberSegment[^>]+:items="samplingLimitOptions"/)
  assert.match(content, /<CsTooltip[^>]+:text="\$t\('dashboard\.clear_history'\)"/)
  assert.match(content, /<Trash2/)
})

test('RubberSegment supports dynamic UI scaling and eliminates transform scale distortion', () => {
  const compPath = path.resolve(process.cwd(), 'src/components/RubberSegment.vue')
  const content = fs.readFileSync(compPath, 'utf8')

  assert.match(content, /import\s*\{\s*uiScale\s*\}\s*from\s*['"]\.\.\/utils\/scaleManager['"]/)
  assert.match(content, /rect\.width\s*\/\s*track\.offsetWidth/)
  assert.match(content, /watch\(\s*uiScale/)
  assert.match(content, /addEventListener\(['"]resize['"]/)
  assert.match(content, /removeEventListener\(['"]resize['"]/)
  assert.match(content, /\(e\.clientX\s*-\s*\(box\s*\?\s*box\.left\s*:\s*0\)\)\s*\/\s*currentScale/)
})

test('ResolutionTestView uses RubberSegment for axis selection and mode selection with dynamic theme colors', () => {
  const filePath = path.resolve(process.cwd(), 'src/views/ResolutionTestView.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import RubberSegment from '\.\.\/components\/RubberSegment\.vue'/)
  assert.match(content, /<RubberSegment[^>]+:items="axisOptions"/)
  assert.match(content, /<RubberSegment[^>]+:items="modeOptions"/)
  assert.match(content, /color:\s*'var\(--cs-accent-blue\)'/)
  assert.match(content, /color:\s*'var\(--cs-accent-orange\)'/)
})



