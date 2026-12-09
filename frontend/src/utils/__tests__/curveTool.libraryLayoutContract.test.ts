import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import test from 'node:test'

const curveToolViewPath = path.resolve('src/views/CurveToolView.vue')
const source = fs.readFileSync(curveToolViewPath, 'utf8')

test('curve library modal uses compact layout markers for local and remote tabs', () => {
  assert.match(source, /data-library-entry-layout="compact"/)
  assert.match(source, /data-remote-library-entry-layout="compact"/)
  assert.match(source, /data-library-action-grid="local"/)
  assert.match(source, /data-library-action-grid="remote"/)
  assert.match(source, /data-library-action="local-load"/)
  assert.match(source, /data-library-action="local-delete"/)
  assert.match(source, /data-library-action="remote-import"/)
  assert.match(source, /data-library-action="remote-reload"/)
})

test('local library summary omits saved time and submission detail rows', () => {
  assert.doesNotMatch(source, /formatTimestamp\(selectedLibraryEntry\.savedAt\) \}\}<\/div>/)
  assert.doesNotMatch(source, /curve_tool\.community_submission_status/)
  assert.doesNotMatch(source, /curve_tool\.community_submission_submitted_at/)
})
