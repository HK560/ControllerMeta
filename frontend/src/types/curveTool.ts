export type CurveKind = 'bezier' | 'polyline'

export type DeadzoneAdjustMode = 'compress' | 'edge-only'

export interface CurvePoint {
  x: number
  y: number
}

export interface BezierControlPoints {
  p1: CurvePoint
  p2: CurvePoint
}

export interface CurveSourceMeta {
  kind: 'manual' | 'conversion' | 'compensation' | 'composition' | 'library' | 'remote-library' | 'file-import'
  description?: string
  sourceCurveIds?: string[]
}

export interface CurveModel {
  id: string
  name: string
  kind: CurveKind
  color: string
  visible: boolean
  createdAt: string
  updatedAt: string
  sourceMeta: CurveSourceMeta
  innerDeadzone: number
  outerDeadzone: number
  deadzoneAdjustMode: DeadzoneAdjustMode
  bezier?: BezierControlPoints
  points?: CurvePoint[]
  basePoints?: CurvePoint[]
}

export interface CurveLibraryEntry {
  id: string
  name: string
  kind: CurveKind
  savedAt: string
  note?: string
  curve: CurveModel
  submission?: CurveLibraryEntrySubmission
}

export interface CurveLibraryEntrySubmission {
  status: 'not_submitted' | 'submitted'
  submittedAt?: string
  submissionId?: string
  authorName?: string
  description?: string
  submittedCurveHash?: string
}

export interface CurveToolSession {
  curves: CurveModel[]
  selectedCurveId: string
}

export interface CurveTransferItem {
  curve: CurveModel
  libraryEntryId?: string
  savedAt?: string
  note?: string
}

export interface CurveTransferBundlePayload {
  identifier: 'ControllerMeta'
  formatVersion: string
  exportKind: 'curve_transfer'
  exportTime: string
  itemCount: number
  items: CurveTransferItem[]
}

export type CurveTransferFormatId = 'controllermeta' | 'dse-csv' | 'leadjoy-json'

export type CurveTransferScope = 'selected-curve' | 'library-entry' | 'library-bundle' | 'library-import' | 'current-layer'

export type CurveTransferMode = 'import' | 'export'

export interface CurveTransferFormatOption {
  id: CurveTransferFormatId
  label: string
  extension: string
  fileExtensions: string[]
  mimeType: string
  supportedCurveKinds: CurveKind[]
  supportsImport: boolean
  supportsExport: boolean
  scopes: CurveTransferScope[]
}

export interface CurveTransferSourceMeta {
  formatId: CurveTransferFormatId
  fileName?: string
  scope?: CurveTransferScope
}

export interface CurveTransferImportRequest {
  formatId: CurveTransferFormatId
  fileName?: string
}

export interface CurveTransferExportFileRequest {
  formatId: CurveTransferFormatId
  scope: CurveTransferScope
  curve?: CurveModel
  libraryEntry?: CurveLibraryEntry
  libraryEntries?: CurveLibraryEntry[]
  fileNameBase: string
}

export interface CurveTransferExportFileResult {
  filename: string
  mimeType: string
  content: string
}

export interface RemoteCurveLibraryConfig {
  url: string
}

export interface RemoteCurveLibraryItem {
  remoteId: string
  source: 'official' | 'community'
  name: string
  kind: CurveKind
  authorName: string
  description: string
  note: string
  curve: CurveModel
  savedAt?: string
  approvedAt?: string
  sourceUrl: string
}

export interface CurveSubmissionCurvePayload {
  name: string
  kind: CurveKind
  note?: string
  curve: CurveModel
}

export interface CurveSubmissionRow {
  id: string
  created_at: string
  updated_at: string
  approved_at: string | null
  status: 'pending' | 'approved' | 'rejected'
  review_note: string | null
  submitter_name: string
  curve_name: string
  curve_kind: CurveKind
  description: string
  source_app: 'ControllerMeta'
  source_format_version: string
  curve_hash: string
  curve_payload: CurveSubmissionCurvePayload
}

export interface CompensationValidationStats {
  maxError: number
  meanError: number
  p95Error: number
  sampleCount: number
}

export type CurveFitQuality = 'good' | 'warning'

export interface CurveFitStats {
  maxError: number
  meanError: number
  p95Error: number
  sampleCount: number
  score: number
}

export interface PolylineBezierFitResult {
  bezier: BezierControlPoints
  stats: CurveFitStats
  fitQuality: CurveFitQuality
}

export interface CompensationPreviewResult {
  compensationPoints: CurvePoint[]
  validatedPoints: CurvePoint[]
  targetPoints: CurvePoint[]
  stats: CompensationValidationStats
}

export interface CurveCompositionPreviewResult {
  firstPoints: CurvePoint[]
  secondPoints: CurvePoint[]
  resultPoints: CurvePoint[]
}
