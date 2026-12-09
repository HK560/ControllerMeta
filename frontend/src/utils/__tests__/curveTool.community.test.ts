import test from 'node:test'
import assert from 'node:assert/strict'

import type { CurveLibraryEntry } from '../../types/curveTool.ts'
import {
  createCurveLibraryEntry,
  createDefaultBezier,
  CURVE_LIBRARY_STORAGE_KEY,
  loadCurveLibrary,
} from '../curveTool.ts'
import {
  applySuccessfulCurveSubmission,
  buildCurveSubmissionInsertBody,
  mapApprovedCommunitySubmissionToRemoteItem,
  mergeRemoteCurveLibrarySources,
} from '../curveToolCommunity.ts'

class MemoryStorage {
  private readonly data = new Map<string, string>()

  getItem(key: string) {
    return this.data.get(key) ?? null
  }

  setItem(key: string, value: string) {
    this.data.set(key, value)
  }

  removeItem(key: string) {
    this.data.delete(key)
  }
}

test('buildCurveSubmissionInsertBody snapshots the selected library entry', async () => {
  const curve = createDefaultBezier('Aim Assist', '#4f8cff')
  const entry = createCurveLibraryEntry(curve)

  assert.equal(entry.submission?.status, 'not_submitted')

  const body = await buildCurveSubmissionInsertBody(entry, {
    curveName: 'Aim Assist',
    authorName: 'HK560',
    description: 'High acceleration opening section',
  })

  assert.equal(body.curve_name, 'Aim Assist')
  assert.equal(body.curve_kind, 'bezier')
  assert.equal(body.submitter_name, 'HK560')
  assert.equal(body.description, 'High acceleration opening section')
  assert.equal(body.source_app, 'ControllerMeta')
  assert.match(body.id, /^[0-9a-f-]{36}$/)
  assert.equal(body.curve_payload.curve.kind, 'bezier')
  assert.match(body.curve_hash, /^[a-f0-9]{64}$/)
})

test('applySuccessfulCurveSubmission marks the entry as submitted', () => {
  const entry = createCurveLibraryEntry(createDefaultBezier('Snap', '#ff4d9d'))

  const updated = applySuccessfulCurveSubmission(entry, {
    submissionId: 'submission_123',
    submittedAt: '2026-06-27T12:00:00.000Z',
    authorName: 'HK560',
    description: 'Community tuned curve',
    curveHash: 'abc123',
  })

  assert.equal(updated.submission?.status, 'submitted')
  assert.equal(updated.submission?.submissionId, 'submission_123')
  assert.equal(updated.submission?.authorName, 'HK560')
})

test('approved community rows map into remote library items with community source label', () => {
  const row = {
    id: 'submission_approved',
    created_at: '2026-06-20T00:00:00.000Z',
    updated_at: '2026-06-22T00:00:00.000Z',
    approved_at: '2026-06-22T00:00:00.000Z',
    status: 'approved',
    review_note: null,
    submitter_name: 'Alice',
    curve_name: 'Community Linear',
    curve_kind: 'bezier',
    description: 'A community-approved baseline curve',
    source_app: 'ControllerMeta',
    source_format_version: '2.0.0',
    curve_hash: 'hash_1',
    curve_payload: {
      name: 'Community Linear',
      kind: 'bezier',
      curve: createDefaultBezier('Community Linear', '#60a5fa'),
    },
  }

  const item = mapApprovedCommunitySubmissionToRemoteItem(row)
  assert.equal(item.source, 'community')
  assert.equal(item.authorName, 'Alice')
  assert.equal(item.description, 'A community-approved baseline curve')
})

test('mergeRemoteCurveLibrarySources keeps both official and community entries without dedupe', () => {
  const officialItems = [
    {
      remoteId: 'official_1',
      source: 'official',
      name: 'Linear',
      kind: 'bezier',
      authorName: 'ControllerMeta',
      description: '',
      note: '',
      curve: createDefaultBezier('Linear', '#4f8cff'),
      sourceUrl: 'https://example.com/official.json',
    },
  ]
  const communityItems = [
    {
      remoteId: 'community_1',
      source: 'community',
      name: 'Linear',
      kind: 'bezier',
      authorName: 'Alice',
      description: 'same name',
      note: '',
      curve: createDefaultBezier('Linear', '#34d399'),
      sourceUrl: 'https://example.com/community.json',
    },
  ]

  const merged = mergeRemoteCurveLibrarySources({
    officialItems,
    communityItems,
  })

  assert.equal(merged.length, 2)
  assert.deepEqual(merged.map((item) => item.source), ['official', 'community'])
})

test('loadCurveLibrary normalizes legacy entries without submission metadata', () => {
  const storage = new MemoryStorage()
  const previousLocalStorage = globalThis.localStorage
  const curve = createDefaultBezier('Legacy Curve', '#4f8cff')

  storage.setItem(
    CURVE_LIBRARY_STORAGE_KEY,
    JSON.stringify([
      {
        id: 'legacy_entry',
        name: 'Legacy Curve',
        kind: 'bezier',
        savedAt: '2026-06-27T00:00:00.000Z',
        note: 'before submission metadata',
        curve,
      } satisfies CurveLibraryEntry,
    ]),
  )

  Object.defineProperty(globalThis, 'localStorage', {
    configurable: true,
    value: storage,
  })

  try {
    const entries = loadCurveLibrary()
    assert.equal(entries.length, 1)
    assert.equal(entries[0]?.submission?.status, 'not_submitted')
  } finally {
    Object.defineProperty(globalThis, 'localStorage', {
      configurable: true,
      value: previousLocalStorage,
    })
  }
})

test('loadCurveLibrary treats malformed submission statuses as not submitted', () => {
  const storage = new MemoryStorage()
  const previousLocalStorage = globalThis.localStorage
  const curve = createDefaultBezier('Malformed Submission', '#4f8cff')

  storage.setItem(
    CURVE_LIBRARY_STORAGE_KEY,
    JSON.stringify([{
      id: 'malformed_submission',
      name: 'Malformed Submission',
      kind: 'bezier',
      savedAt: '2026-06-27T00:00:00.000Z',
      note: '',
      curve,
      submission: {
        status: 'approved',
        submissionId: 'stale_submission',
      },
    }]),
  )

  Object.defineProperty(globalThis, 'localStorage', {
    configurable: true,
    value: storage,
  })

  try {
    const entries = loadCurveLibrary()
    assert.equal(entries.length, 1)
    assert.deepEqual(entries[0]?.submission, { status: 'not_submitted' })
  } finally {
    Object.defineProperty(globalThis, 'localStorage', {
      configurable: true,
      value: previousLocalStorage,
    })
  }
})
