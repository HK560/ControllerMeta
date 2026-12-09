import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { resolve } from 'node:path'

const projectRoot = resolve(import.meta.dirname, '../../..')

test('anonymous Supabase requests do not send publishable keys in Authorization headers', () => {
  const curveToolView = readFileSync(resolve(projectRoot, 'src/views/CurveToolView.vue'), 'utf8')

  assert.doesNotMatch(curveToolView, /Authorization': `Bearer \$\{CURVE_COMMUNITY_SUPABASE_ANON_KEY\}`/)
  assert.doesNotMatch(curveToolView, /Authorization: `Bearer \$\{CURVE_COMMUNITY_SUPABASE_ANON_KEY\}`/)
})

test('curve community submission uses return=minimal instead of return=representation', () => {
  const curveToolView = readFileSync(resolve(projectRoot, 'src/views/CurveToolView.vue'), 'utf8')

  assert.match(curveToolView, /Prefer:\s*'return=minimal'/)
  assert.doesNotMatch(curveToolView, /Prefer:\s*'return=representation'/)
})
