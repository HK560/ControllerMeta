import type {
  CurveLibraryEntry,
  CurveSubmissionRow,
  RemoteCurveLibraryItem,
} from '../types/curveTool.ts'
import { cloneCurve } from './curveTool.ts'
import { APP_CONFIG } from '../config/index.ts'

export const CURVE_SUBMISSION_FORMAT_VERSION = '2.0.0'
export const CURVE_COMMUNITY_SUPABASE_URL = APP_CONFIG.supabase.url
export const CURVE_COMMUNITY_SUPABASE_ANON_KEY = APP_CONFIG.supabase.anonKey
export const CURVE_COMMUNITY_SOURCE_URL = 'supabase://curve_submissions'

function createSubmissionId() {
  if (typeof crypto.randomUUID === 'function') {
    return crypto.randomUUID()
  }

  const bytes = crypto.getRandomValues(new Uint8Array(16))

  bytes[6] = (bytes[6] & 0x0f) | 0x40
  bytes[8] = (bytes[8] & 0x3f) | 0x80

  const hex = Array.from(bytes, (value) => value.toString(16).padStart(2, '0'))

  return [
    hex.slice(0, 4).join(''),
    hex.slice(4, 6).join(''),
    hex.slice(6, 8).join(''),
    hex.slice(8, 10).join(''),
    hex.slice(10, 16).join(''),
  ].join('-')
}

async function sha256Hex(raw: string) {
  const bytes = new TextEncoder().encode(raw)
  const digest = await crypto.subtle.digest('SHA-256', bytes)

  return Array.from(new Uint8Array(digest))
    .map((value) => value.toString(16).padStart(2, '0'))
    .join('')
}

export async function buildCurveSubmissionInsertBody(
  entry: CurveLibraryEntry,
  input: {
    curveName: string
    authorName: string
    description: string
  },
) {
  const curveSnapshot = cloneCurve(entry.curve)
  const curveName = input.curveName.trim()
  const authorName = input.authorName.trim()
  const description = input.description.trim()

  curveSnapshot.name = curveName

  const curveHash = await sha256Hex(
    JSON.stringify({
      kind: curveSnapshot.kind,
      innerDeadzone: curveSnapshot.innerDeadzone,
      outerDeadzone: curveSnapshot.outerDeadzone,
      deadzoneAdjustMode: curveSnapshot.deadzoneAdjustMode,
      bezier: curveSnapshot.bezier,
      basePoints: curveSnapshot.basePoints,
      points: curveSnapshot.points,
    }),
  )

  return {
    id: createSubmissionId(),
    status: 'pending' as const,
    submitter_name: authorName,
    curve_name: curveName,
    curve_kind: curveSnapshot.kind,
    description,
    source_app: 'ControllerMeta' as const,
    source_format_version: CURVE_SUBMISSION_FORMAT_VERSION,
    curve_hash: curveHash,
    curve_payload: {
      name: curveName,
      kind: curveSnapshot.kind,
      note: entry.note || '',
      curve: curveSnapshot,
    },
  }
}

export function applySuccessfulCurveSubmission(
  entry: CurveLibraryEntry,
  input: {
    submissionId: string
    submittedAt: string
    authorName: string
    description: string
    curveHash: string
  },
): CurveLibraryEntry {
  return {
    ...entry,
    submission: {
      status: 'submitted',
      submittedAt: input.submittedAt,
      submissionId: input.submissionId,
      authorName: input.authorName,
      description: input.description,
      submittedCurveHash: input.curveHash,
    },
  }
}

export function mapApprovedCommunitySubmissionToRemoteItem(row: CurveSubmissionRow): RemoteCurveLibraryItem {
  return {
    remoteId: row.id,
    source: 'community',
    name: row.curve_name,
    kind: row.curve_kind,
    authorName: row.submitter_name,
    description: row.description,
    note: row.curve_payload.note || '',
    curve: cloneCurve(row.curve_payload.curve),
    savedAt: row.created_at,
    approvedAt: row.approved_at || row.updated_at,
    sourceUrl: CURVE_COMMUNITY_SOURCE_URL,
  }
}

export function mergeRemoteCurveLibrarySources(input: {
  officialItems: RemoteCurveLibraryItem[]
  communityItems: RemoteCurveLibraryItem[]
}) {
  return [...input.officialItems, ...input.communityItems]
}
