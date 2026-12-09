import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'

test('SpringCheck component exists and satisfies Vue Bits interface and enhancements', () => {
  const compPath = path.resolve(process.cwd(), 'src/components/SpringCheck.vue')
  assert.ok(fs.existsSync(compPath), 'SpringCheck.vue component must exist')
  const content = fs.readFileSync(compPath, 'utf8')

  assert.match(content, /@hugeicons\/core-free-icons/)
  assert.match(content, /Tick02Icon/)
  assert.match(content, /motion-v/)
  assert.match(content, /modelValue\?: boolean/)
  assert.match(content, /checked\?: boolean/)
  assert.match(content, /defaultChecked\?: boolean/)
  assert.match(content, /strike\?: StrikeSide/)
  assert.match(content, /update:modelValue/)
  assert.match(content, /role="checkbox"/)
  assert.match(content, /v-bind="\$attrs"/)
})

test('CsCheckbox wraps SpringCheck and preserves backward-compatible API', () => {
  const compPath = path.resolve(process.cwd(), 'src/components/CsCheckbox.vue')
  assert.ok(fs.existsSync(compPath), 'CsCheckbox.vue component must exist')
  const content = fs.readFileSync(compPath, 'utf8')

  assert.match(content, /import SpringCheck from '\.\/SpringCheck\.vue'/)
  assert.match(content, /<SpringCheck/)
  assert.match(content, /v-bind="\$attrs"/)
  assert.match(content, /:model-value="modelValue"/)
  assert.match(content, /@update:model-value/)
  assert.match(content, /@change/)
})
