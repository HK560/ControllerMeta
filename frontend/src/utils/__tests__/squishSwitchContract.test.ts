import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'

test('SquishSwitch component exists and provides required props/attributes', () => {
  const compPath = path.resolve(process.cwd(), 'src/components/SquishSwitch.vue')
  assert.ok(fs.existsSync(compPath), 'SquishSwitch.vue component must exist')
  const content = fs.readFileSync(compPath, 'utf8')

  assert.match(content, /modelValue\?: boolean/)
  assert.match(content, /checked\?: boolean/)
  assert.match(content, /update:modelValue/)
  assert.match(content, /emit\('change',/)
  assert.match(content, /size\?: SwitchSize/)
  assert.match(content, /v-bind="\$attrs"/)
  assert.match(content, /role="switch"/)
  assert.match(content, /motion-v/)
})

test('SettingsView uses SquishSwitch for all 7 toggle switches', () => {
  const filePath = path.resolve(process.cwd(), 'src/views/SettingsView.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import SquishSwitch from '\.\.\/components\/SquishSwitch\.vue'/)
  assert.match(content, /<SquishSwitch[^>]+glassEnabled/)
  assert.match(content, /<SquishSwitch[^>]+unifiedDeviceRecognition/)
  assert.match(content, /<SquishSwitch[^>]+guideEnabled/)
  assert.match(content, /<SquishSwitch[^>]+globalState\.enableGamepadNav/)
  assert.match(content, /<SquishSwitch[^>]+backgroundPush/)
  assert.match(content, /<SquishSwitch[^>]+minimizeToTray/)
  assert.match(content, /<SquishSwitch[^>]+autoCheckUpdate/)
})

test('ObsSettingsView uses SquishSwitch for overlayEnabled', () => {
  const filePath = path.resolve(process.cwd(), 'src/views/ObsSettingsView.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import SquishSwitch from '\.\.\/components\/SquishSwitch\.vue'/)
  assert.match(content, /<SquishSwitch[^>]+overlayEnabled/)
})

test('RumbleControl uses SquishSwitch for linkage', () => {
  const filePath = path.resolve(process.cwd(), 'src/components/RumbleControl.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import SquishSwitch from '\.\/SquishSwitch\.vue'/)
  assert.match(content, /<SquishSwitch[^>]+linkageEnabled/)
})

test('MotionOrientation uses SquishSwitch for autoResetEnabled', () => {
  const filePath = path.resolve(process.cwd(), 'src/components/MotionOrientation.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import SquishSwitch from '\.\/SquishSwitch\.vue'/)
  assert.match(content, /<SquishSwitch[^>]+autoResetEnabled/)
})

test('DpadCrosstalkDialog uses SquishSwitch for includeDiagonals', () => {
  const filePath = path.resolve(process.cwd(), 'src/components/DpadCrosstalkDialog.vue')
  const content = fs.readFileSync(filePath, 'utf8')

  assert.match(content, /import SquishSwitch from '\.\/SquishSwitch\.vue'/)
  assert.match(content, /<SquishSwitch[^>]+includeDiagonals/)
  assert.match(content, /data-dpad-diagonal-toggle/)
})
