import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { dirname, resolve } from 'node:path'

const here = dirname(fileURLToPath(import.meta.url))
const repoRoot = resolve(here, '../../../..')

function readRepoFile(path: string): string {
  return readFileSync(resolve(repoRoot, path), 'utf8')
}

test('refreshes independent triggers before HID state serialization', () => {
  const pipeline = readRepoFile('src/DataPipeline.cpp')
  const routeStart = pipeline.indexOf('// Route 4: Auto (default)')
  const routeEnd = pipeline.indexOf('// Inject global app-level metadata', routeStart)
  const route = pipeline.slice(routeStart, routeEnd)

  const resolveIndex = route.indexOf('TryResolveIndependentTriggers')
  const serializeIndex = route.indexOf('device->GetStateJSON()')
  assert.ok(resolveIndex >= 0, 'Auto HID route must refresh independent triggers')
  assert.ok(serializeIndex >= 0, 'Auto HID route must serialize device state')
  assert.ok(resolveIndex < serializeIndex, 'independent trigger refresh must precede HID serialization')
})

test('emits a HID state snapshot when only the trigger override changed', () => {
  const header = readRepoFile('include/GamepadHID.h')
  const source = readRepoFile('src/GamepadHID.cpp')

  assert.match(header, /bool\s+m_triggerStateDirty\s*=\s*false\s*;/)
  assert.match(source, /m_leftBuffer\.empty\(\)\s*&&\s*m_rightBuffer\.empty\(\)\s*&&\s*!m_triggerStateDirty/)
  assert.match(source, /m_triggerStateDirty\s*=\s*false\s*;/)
  assert.match(source, /m_triggerStateDirty\s*=\s*true\s*;/)
})
