import type {
  BezierControlPoints,
  CompensationPreviewResult,
  CurveCompositionPreviewResult,
  CurveFitQuality,
  CurveFitStats,
  CurveLibraryEntry,
  CurveModel,
  CurvePoint,
  PolylineBezierFitResult,
  RemoteCurveLibraryConfig,
  RemoteCurveLibraryItem,
  CurveToolSession,
  CurveTransferBundlePayload,
  CurveTransferExportFileRequest,
  CurveTransferExportFileResult,
  CurveTransferFormatId,
  CurveTransferFormatOption,
  CurveTransferItem,
  CurveTransferMode,
  CurveTransferScope,
  CurveTransferSourceMeta,
  DeadzoneAdjustMode,
} from '../types/curveTool'
import { APP_CONFIG } from '../config/index.ts'

export const CURVE_LIBRARY_STORAGE_KEY = 'cm_curve_tool_library_v1'
export const CURVE_TOOL_SESSION_STORAGE_KEY = 'cm_curve_tool_session_v1'
export const REMOTE_CURVE_LIBRARY_URL_KEY = 'cm_remote_curve_library_url_v1'
export const DEFAULT_REMOTE_CURVE_LIBRARY_URL = APP_CONFIG.curves.defaultLibraryUrl
const CURVE_LIBRARY_EXPORT_FORMAT_VERSION = '1.0.0'
const CONTROLLERMETA_FORMAT_ID: CurveTransferFormatId = 'controllermeta'
const DSE_CSV_FORMAT_ID: CurveTransferFormatId = 'dse-csv'
const LEADJOY_JSON_FORMAT_ID: CurveTransferFormatId = 'leadjoy-json'
const DSE_CSV_NOTE_TEXT = 'inv_x=(forward_y/Ymax)*Xmax ; inv_y=(forward_x/Xmax)*Ymax'
const DSE_CSV_HEADER_COLUMNS = ['point_index(1-based)', 'forward_x', 'forward_y', 'inv_x', 'inv_y', 'note'] as const
const DSE_CSV_REQUIRED_HEADER_COLUMNS = DSE_CSV_HEADER_COLUMNS.slice(0, 3)
const DSE_CSV_HEADER = DSE_CSV_HEADER_COLUMNS.join(',')
const LEADJOY_POINT_COUNT = 8
const LEADJOY_DATA_VALUE_COUNT = LEADJOY_POINT_COUNT * 2

export const CURVE_COLOR_PALETTE = [
  '#ff4d9d',
  '#4f8cff',
  '#34d399',
  '#fb923c',
  '#a78bfa',
  '#facc15',
  '#60a5fa',
  '#f87171',
]

const EPSILON_X = 0.01

export function clamp(value: number, min = 0, max = 100) {
  return Math.min(max, Math.max(min, value))
}

export function roundValue(value: number, digits = 3) {
  const factor = 10 ** digits
  return Math.round(value * factor) / factor
}

export function createCurveId(prefix = 'curve') {
  if (typeof crypto !== 'undefined' && crypto.randomUUID) {
    return `${prefix}_${crypto.randomUUID()}`
  }
  return `${prefix}_${Date.now().toString(36)}_${Math.random().toString(36).slice(2, 8)}`
}

export function clonePoint(point: CurvePoint): CurvePoint {
  return { x: point.x, y: point.y }
}

export function cloneCurve(curve: CurveModel): CurveModel {
  return {
    ...curve,
    sourceMeta: {
      ...curve.sourceMeta,
      sourceCurveIds: curve.sourceMeta.sourceCurveIds ? [...curve.sourceMeta.sourceCurveIds] : undefined,
    },
    bezier: curve.bezier
      ? {
          p1: clonePoint(curve.bezier.p1),
          p2: clonePoint(curve.bezier.p2),
        }
      : undefined,
    points: curve.points?.map(clonePoint),
    basePoints: curve.basePoints?.map(clonePoint),
  }
}

function isCurveKind(value: unknown): value is CurveModel['kind'] {
  return value === 'bezier' || value === 'polyline'
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return !!value && typeof value === 'object' && !Array.isArray(value)
}

function getTrimmedString(value: unknown) {
  return typeof value === 'string' && value.trim().length > 0 ? value.trim() : ''
}

function normalizeImportedCurve(rawCurve: unknown, fallbackName: string): CurveModel | null {
  if (!rawCurve || typeof rawCurve !== 'object') return null

  const candidate = rawCurve as Partial<CurveModel>
  if (!isCurveKind(candidate.kind)) return null

  const now = new Date().toISOString()
  const name = getTrimmedString(candidate.name) || fallbackName
  const curve: CurveModel = {
    id: createCurveId('curve_import'),
    name,
    kind: candidate.kind,
    color: getTrimmedString(candidate.color) || CURVE_COLOR_PALETTE[0],
    visible: true,
    createdAt: getTrimmedString(candidate.createdAt) || now,
    updatedAt: now,
    sourceMeta:
      candidate.sourceMeta && typeof candidate.sourceMeta === 'object'
        ? {
            kind:
              candidate.sourceMeta.kind === 'conversion' ||
              candidate.sourceMeta.kind === 'compensation' ||
              candidate.sourceMeta.kind === 'library' ||
              candidate.sourceMeta.kind === 'remote-library'
                ? candidate.sourceMeta.kind
                : 'manual',
            description:
              typeof candidate.sourceMeta.description === 'string' ? candidate.sourceMeta.description : 'Imported curve',
            sourceCurveIds: Array.isArray(candidate.sourceMeta.sourceCurveIds)
              ? candidate.sourceMeta.sourceCurveIds.filter((value): value is string => typeof value === 'string')
              : undefined,
          }
        : { kind: 'manual', description: 'Imported curve' },
    innerDeadzone: typeof candidate.innerDeadzone === 'number' ? clampSignedDeadzone(candidate.innerDeadzone) : 0,
    outerDeadzone: typeof candidate.outerDeadzone === 'number' ? clampSignedDeadzone(candidate.outerDeadzone) : 0,
    deadzoneAdjustMode: candidate.deadzoneAdjustMode === 'edge-only' ? 'edge-only' : 'compress',
  }

  if (candidate.kind === 'bezier') {
    if (!candidate.bezier) return null
    curve.bezier = normalizeBezierControlPoints(candidate.bezier)
    return curve
  }

  const sourcePoints =
    Array.isArray(candidate.basePoints) && candidate.basePoints.length
      ? candidate.basePoints
      : Array.isArray(candidate.points)
        ? candidate.points
        : []
  const normalizedPoints = normalizePolylinePoints(sourcePoints, true)
  curve.points = normalizedPoints.map(clonePoint)
  curve.basePoints = normalizedPoints.map(clonePoint)
  return curve
}

function normalizeImportedLibraryEntry(rawEntry: unknown, defaultName = 'Imported Curve'): CurveLibraryEntry | null {
  if (!isRecord(rawEntry)) return null

  const candidate = rawEntry as Partial<CurveLibraryEntry>
  const curveCandidate = candidate.curve ?? rawEntry
  const fallbackName =
    getTrimmedString(candidate.name) || (isRecord(curveCandidate) ? getTrimmedString(curveCandidate.name) : '') || defaultName
  const curve = normalizeImportedCurve(curveCandidate, fallbackName)
  if (!curve) return null

  return {
    id: createCurveId('library'),
    name: fallbackName,
    kind: curve.kind,
    savedAt: new Date().toISOString(),
    note: typeof candidate.note === 'string' ? candidate.note.trim() : '',
    curve: {
      ...curve,
      name: fallbackName,
    },
  }
}

function buildCurveTransferItem(curve: CurveModel, libraryEntry?: CurveLibraryEntry): CurveTransferItem {
  return {
    curve: cloneCurve(curve),
    libraryEntryId: libraryEntry?.id,
    savedAt: libraryEntry?.savedAt,
    note: libraryEntry?.note || '',
  }
}

interface CurveTransferFormatDefinition {
  label: string
  extension: string
  fileExtensions: string[]
  mimeType: string
  supportedCurveKinds: CurveModel['kind'][]
  importScopes: CurveTransferScope[]
  exportScopes: CurveTransferScope[]
  resolveFilenameExtension: (scope: CurveTransferScope) => string
}

interface CurveTransferExportArtifact {
  format: CurveTransferFormatOption
  filename: string
  payload: CurveTransferBundlePayload | null
  content: string
}

interface CurveTransferFormatAdapter {
  definition: CurveTransferFormatDefinition
  importLibraryEntries: (raw: string, source: CurveTransferSourceMeta) => CurveLibraryEntry[]
  buildExportArtifact: (request: CurveTransferExportFileRequest, format: CurveTransferFormatOption) => CurveTransferExportArtifact
}

function buildCurveTransferFormatOption(id: CurveTransferFormatId, definition: CurveTransferFormatDefinition): CurveTransferFormatOption {
  const scopes = [...definition.exportScopes, ...definition.importScopes].filter(
    (scope, index, values) => values.indexOf(scope) === index,
  )

  return {
    id,
    label: definition.label,
    extension: definition.extension,
    fileExtensions: [...definition.fileExtensions],
    mimeType: definition.mimeType,
    supportedCurveKinds: [...definition.supportedCurveKinds],
    supportsImport: definition.importScopes.length > 0,
    supportsExport: definition.exportScopes.length > 0,
    scopes,
  }
}

function supportsCurveTransferMode(definition: CurveTransferFormatDefinition, mode: CurveTransferMode, scope: CurveTransferScope) {
  const supportedScopes = mode === 'import' ? definition.importScopes : definition.exportScopes
  return supportedScopes.includes(scope)
}

function buildCurveTransferFilename(fileNameBase: string, definition: CurveTransferFormatDefinition, scope: CurveTransferScope) {
  return `${sanitizeFilename(fileNameBase)}${definition.resolveFilenameExtension(scope)}`
}

const CURVE_TRANSFER_FORMAT_ADAPTERS: Record<CurveTransferFormatId, CurveTransferFormatAdapter> = {
  [CONTROLLERMETA_FORMAT_ID]: {
    definition: {
      label: 'ControllerMeta JSON',
      extension: '.json',
      fileExtensions: ['.json', '.cmcurve.json', '.cmcurves.json'],
      mimeType: 'application/json;charset=utf-8',
      supportedCurveKinds: ['bezier', 'polyline'],
      importScopes: ['library-import', 'current-layer'],
      exportScopes: ['selected-curve', 'library-entry', 'library-bundle'],
      resolveFilenameExtension(scope) {
        if (scope === 'library-bundle') return '.cmcurves.json'
        if (scope === 'library-entry') return '.cmcurve.json'
        return '.json'
      },
    },
    importLibraryEntries: importCurveLibraryEntriesFromControllerMeta,
    buildExportArtifact(request, format) {
      const payload = buildCurveTransferPayloadForScope(request)
      return {
        format,
        filename: buildCurveTransferFilename(request.fileNameBase, CURVE_TRANSFER_FORMAT_ADAPTERS[CONTROLLERMETA_FORMAT_ID].definition, request.scope),
        payload,
        content: `${JSON.stringify(payload, null, 2)}\n`,
      }
    },
  },
  [DSE_CSV_FORMAT_ID]: {
    definition: {
      label: 'DSE CSV',
      extension: '.csv',
      fileExtensions: ['.csv'],
      mimeType: 'text/csv;charset=utf-8',
      supportedCurveKinds: ['bezier', 'polyline'],
      importScopes: ['library-import', 'current-layer'],
      exportScopes: ['selected-curve', 'library-entry'],
      resolveFilenameExtension() {
        return '.csv'
      },
    },
    importLibraryEntries: importCurveLibraryEntriesFromDseCsv,
    buildExportArtifact(request, format) {
      return {
        format,
        filename: buildCurveTransferFilename(request.fileNameBase, CURVE_TRANSFER_FORMAT_ADAPTERS[DSE_CSV_FORMAT_ID].definition, request.scope),
        payload: null,
        content: buildDseCsvTransferContent(request),
      }
    },
  },
  [LEADJOY_JSON_FORMAT_ID]: {
    definition: {
      label: 'Leadjoy JSON',
      extension: '.json',
      fileExtensions: ['.json'],
      mimeType: 'application/json;charset=utf-8',
      supportedCurveKinds: ['bezier', 'polyline'],
      importScopes: ['library-import', 'current-layer'],
      exportScopes: ['selected-curve', 'library-entry'],
      resolveFilenameExtension() {
        return '.json'
      },
    },
    importLibraryEntries: importCurveLibraryEntriesFromLeadjoyJson,
    buildExportArtifact(request, format) {
      return {
        format,
        filename: buildCurveTransferFilename(request.fileNameBase, CURVE_TRANSFER_FORMAT_ADAPTERS[LEADJOY_JSON_FORMAT_ID].definition, request.scope),
        payload: null,
        content: buildLeadjoyJsonTransferContent(request),
      }
    },
  },
}

function getCurveTransferAdapter(formatId: CurveTransferFormatId) {
  return CURVE_TRANSFER_FORMAT_ADAPTERS[formatId]
}

function stripFileExtension(fileName?: string) {
  const trimmed = fileName?.trim() ?? ''
  if (!trimmed) {
    return 'Imported Curve'
  }

  return trimmed.replace(/\.[^./\\]+$/, '') || 'Imported Curve'
}

function buildImportedEntryFallbackName(sourceName: string, index: number, count: number) {
  return count > 1 ? `${sourceName} ${index + 1}` : sourceName
}

function hasCompatibleControllerMetaEnvelope(record: Record<string, unknown>) {
  const identifier = record.identifier
  const exportKind = record.exportKind
  return (
    (identifier === undefined || identifier === 'ControllerMeta') &&
    (exportKind === undefined || exportKind === 'curve_transfer')
  )
}

function collectControllerMetaImportCandidates(parsed: unknown): unknown[] {
  if (Array.isArray(parsed)) {
    return parsed
  }

  if (!isRecord(parsed)) {
    return []
  }

  if (!hasCompatibleControllerMetaEnvelope(parsed)) {
    return []
  }

  if (Array.isArray(parsed.items)) {
    return parsed.items
  }

  if (Array.isArray(parsed.curves)) {
    return parsed.curves
  }

  if (isRecord(parsed.curve) || isCurveKind(parsed.kind)) {
    return [parsed]
  }

  return []
}

function normalizeControllerMetaImportCandidates(candidates: unknown[], sourceName: string) {
  return candidates
    .map((candidate, index) =>
      normalizeImportedLibraryEntry(candidate, buildImportedEntryFallbackName(sourceName, index, candidates.length)),
    )
    .filter((entry): entry is CurveLibraryEntry => !!entry)
}

function formatTransferNumber(value: number) {
  return Number.isInteger(value) ? String(value) : roundValue(value).toString()
}

function splitCsvRow(line: string) {
  return line.split(',', DSE_CSV_HEADER_COLUMNS.length).map((cell) => cell.trim())
}

function buildDseInversePoint(point: CurvePoint): CurvePoint {
  return {
    x: roundValue((point.y / 100) * 100),
    y: roundValue((point.x / 100) * 100),
  }
}

function restoreBasePointFromDeadzonePreview(
  point: CurvePoint,
  innerDeadzone: number,
  outerDeadzone: number,
  mode: DeadzoneAdjustMode,
): CurvePoint {
  if (mode !== 'compress') {
    return {
      x: roundValue(clamp(point.x)),
      y: roundValue(clamp(point.y)),
    }
  }

  const start = innerDeadzoneToPoint(innerDeadzone)
  const end = outerDeadzoneToPoint(outerDeadzone)
  const previewSpanX = Math.max(0.001, end.x - start.x)
  const previewSpanY = Math.max(0.001, end.y - start.y)

  return {
    x: roundValue(clamp(((point.x - start.x) / previewSpanX) * 100)),
    y: roundValue(clamp(((point.y - start.y) / previewSpanY) * 100)),
  }
}

function restoreBasePolylineFromDeadzonePreview(
  previewPoints: CurvePoint[],
  innerDeadzone: number,
  outerDeadzone: number,
  mode: DeadzoneAdjustMode,
) {
  if (previewPoints.length < 2) {
    return normalizePolylinePoints(previewPoints, true)
  }

  const restored = previewPoints.map((point, index) => {
    if (index === 0) return { x: 0, y: 0 }
    if (index === previewPoints.length - 1) return { x: 100, y: 100 }
    return restoreBasePointFromDeadzonePreview(point, innerDeadzone, outerDeadzone, mode)
  })

  return normalizePolylinePoints(restored, true)
}

function buildDeadzoneAppliedExportPolyline(curve: CurveModel) {
  let sourcePoints: CurvePoint[]
  if (curve.kind === 'bezier') {
    sourcePoints = convertBezierToPolyline(curve, 100)
  } else {
    sourcePoints = curve.basePoints?.length ? curve.basePoints : curve.points ?? []
  }
  return applyDeadzoneToPolyline(sourcePoints, curve.innerDeadzone, curve.outerDeadzone, curve.deadzoneAdjustMode)
}

function parseDseCsvCurvePoints(raw: string) {
  const lines = raw
    .replace(/^\uFEFF/, '')
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter((line) => line.length > 0)

  if (!lines.length) {
    return []
  }

  const headerCells = splitCsvRow(lines[0])
  if (
    headerCells.length < DSE_CSV_REQUIRED_HEADER_COLUMNS.length ||
    DSE_CSV_REQUIRED_HEADER_COLUMNS.some((cell, index) => headerCells[index] !== cell)
  ) {
    throw new Error('Unsupported DSE CSV header.')
  }

  const rows = lines.slice(1).map((line, index) => {
    const [pointIndexRaw, forwardX, forwardY] = splitCsvRow(line)
    const pointIndex = Number.parseInt(pointIndexRaw ?? '', 10)
    const x = Number.parseFloat(forwardX ?? '')
    const y = Number.parseFloat(forwardY ?? '')

    if (!Number.isInteger(pointIndex) || pointIndex < 1) {
      throw new Error(`Invalid DSE CSV point index at row ${index + 2}.`)
    }

    if (!Number.isFinite(x) || !Number.isFinite(y)) {
      throw new Error(`Invalid DSE CSV point at row ${index + 2}.`)
    }

    return {
      pointIndex,
      x,
      y,
    }
  })

  if (rows.length < 2) {
    throw new Error('DSE CSV import requires at least 2 points.')
  }

  const sortedRows = [...rows].sort((left, right) => left.pointIndex - right.pointIndex)

  for (let index = 0; index < sortedRows.length; index += 1) {
    if (sortedRows[index].pointIndex !== index + 1) {
      throw new Error('DSE CSV point indexes must be unique contiguous 1-based values.')
    }
  }

  const points = sortedRows.map(({ x, y }) => ({ x, y }))

  // Auto-normalize to 0-100 range based on the max value found in the data (if > 100)
  // We don't subtract minX/minY because they might represent deadzones or offsets.
  const allValues = points.flatMap((p) => [p.x, p.y])
  const maxVal = Math.max(...allValues, 100)
  const scale = 100 / maxVal

  const normalized = points.map((p) => ({
    x: p.x * scale,
    y: p.y * scale,
  }))

  return normalizePreviewPolylinePoints(normalized)
}

function importCurveLibraryEntriesFromControllerMeta(raw: string, source: CurveTransferSourceMeta) {
  const parsed = JSON.parse(raw) as unknown
  const candidates = collectControllerMetaImportCandidates(parsed)
  return normalizeControllerMetaImportCandidates(candidates, stripFileExtension(source.fileName))
}

function importCurveLibraryEntriesFromDseCsv(raw: string, source: CurveTransferSourceMeta) {
  const baseName = stripFileExtension(source.fileName)
  const previewPoints = parseDseCsvCurvePoints(raw)
  const innerDeadzone = pointToInnerDeadzone(previewPoints[0] ?? { x: 0, y: 0 })
  const outerDeadzone = pointToOuterDeadzone(previewPoints[previewPoints.length - 1] ?? { x: 100, y: 100 })
  const deadzoneAdjustMode: DeadzoneAdjustMode = 'compress'
  const basePoints = restoreBasePolylineFromDeadzonePreview(previewPoints, innerDeadzone, outerDeadzone, deadzoneAdjustMode)
  const now = new Date().toISOString()
  const curve = normalizeImportedCurve(
    {
      kind: 'polyline',
      name: baseName,
      points: basePoints,
      basePoints,
      innerDeadzone,
      outerDeadzone,
      deadzoneAdjustMode,
      sourceMeta: {
        kind: 'library',
        description: `Imported from ${source.fileName || 'DSE CSV'}`,
      },
    },
    baseName,
  )

  if (!curve) {
    return []
  }

  return [
    {
      id: createCurveId('library'),
      name: baseName,
      kind: 'polyline',
      savedAt: now,
      note: '',
      curve: {
        ...curve,
        name: baseName,
      },
    } satisfies CurveLibraryEntry,
  ]
}

function parseLeadjoyJsonPayload(raw: string, source: CurveTransferSourceMeta) {
  const parsed = JSON.parse(raw) as unknown
  if (!isRecord(parsed)) {
    throw new Error('Leadjoy JSON must be an object.')
  }

  const data = parsed.data
  if (!Array.isArray(data)) {
    throw new Error('Leadjoy JSON requires a data array.')
  }

  if (data.length < 4 || data.length % 2 !== 0) {
    throw new Error('Leadjoy JSON data must contain point pairs.')
  }

  if (data.length > LEADJOY_DATA_VALUE_COUNT) {
    throw new Error('Leadjoy JSON supports at most 8 points.')
  }

  const points: CurvePoint[] = []
  for (let index = 0; index < data.length; index += 2) {
    const x = Number(data[index])
    const y = Number(data[index + 1])
    if (!Number.isFinite(x) || !Number.isFinite(y)) {
      throw new Error(`Invalid Leadjoy point at pair ${index / 2 + 1}.`)
    }

    points.push({
      x,
      y,
    })
  }

  // Auto-normalize to 0-100 range
  const allValues = points.flatMap((p) => [p.x, p.y])
  const maxVal = Math.max(...allValues, 100)
  const scale = 100 / maxVal

  const scaledPoints = points.map((p) => ({
    x: roundValue(clamp(p.x * scale)),
    y: roundValue(clamp(p.y * scale)),
  }))

  return {
    name: getTrimmedString(parsed.name) || stripFileExtension(source.fileName),
    points: scaledPoints,
  }
}

function importCurveLibraryEntriesFromLeadjoyJson(raw: string, source: CurveTransferSourceMeta) {
  const { name, points } = parseLeadjoyJsonPayload(raw, source)
  const innerDeadzone = pointToInnerDeadzone(points[0] ?? { x: 0, y: 0 })
  const outerDeadzone = pointToOuterDeadzone(points[points.length - 1] ?? { x: 100, y: 100 })
  const deadzoneAdjustMode: DeadzoneAdjustMode = 'compress'
  const basePoints = restoreBasePolylineFromDeadzonePreview(points, innerDeadzone, outerDeadzone, deadzoneAdjustMode)

  const now = new Date().toISOString()
  const curve = normalizeImportedCurve(
    {
      kind: 'polyline',
      name,
      points: basePoints,
      basePoints,
      innerDeadzone,
      outerDeadzone,
      deadzoneAdjustMode,
      sourceMeta: {
        kind: 'library',
        description: `Imported from ${source.fileName || 'Leadjoy JSON'}`,
      },
    },
    name,
  )

  if (!curve) {
    return []
  }

  return [
    {
      id: createCurveId('library'),
      name,
      kind: 'polyline',
      savedAt: now,
      note: '',
      curve: {
        ...curve,
        name,
      },
    } satisfies CurveLibraryEntry,
  ]
}

function buildCurveTransferBundlePayload(items: CurveTransferItem[]): CurveTransferBundlePayload {
  return {
    identifier: 'ControllerMeta',
    formatVersion: CURVE_LIBRARY_EXPORT_FORMAT_VERSION,
    exportKind: 'curve_transfer',
    exportTime: new Date().toISOString(),
    itemCount: items.length,
    items,
  }
}

function buildCurveTransferPayloadForScope(request: CurveTransferExportFileRequest): CurveTransferBundlePayload {
  switch (request.scope) {
    case 'selected-curve':
      if (!request.curve) {
        throw new Error('Selected curve export requires a curve.')
      }
      return buildCurveTransferBundlePayload([buildCurveTransferItem(request.curve)])
    case 'library-entry':
      if (!request.libraryEntry) {
        throw new Error('Library entry export requires a library entry.')
      }
      return buildCurveTransferBundlePayload([buildCurveTransferItem(request.libraryEntry.curve, request.libraryEntry)])
    case 'library-bundle':
      if (!request.libraryEntries?.length) {
        throw new Error('Library bundle export requires library entries.')
      }
      return buildCurveTransferBundlePayload(request.libraryEntries.map((entry) => buildCurveTransferItem(entry.curve, entry)))
    default:
      throw new Error(`ControllerMeta export does not support scope "${request.scope}".`)
  }
}

function resolveDseCsvSourceCurve(request: CurveTransferExportFileRequest) {
  const sourceCurve =
    request.scope === 'selected-curve'
      ? request.curve
      : request.scope === 'library-entry'
        ? request.libraryEntry?.curve
        : undefined

  if (!sourceCurve) {
    throw new Error('DSE CSV export requires a selected curve or library entry.')
  }

  return sourceCurve
}

function resolveLeadjoyJsonSourceCurve(request: CurveTransferExportFileRequest) {
  const sourceCurve =
    request.scope === 'selected-curve'
      ? request.curve
      : request.scope === 'library-entry'
        ? request.libraryEntry?.curve
        : undefined

  if (!sourceCurve) {
    throw new Error('Leadjoy JSON export requires a selected curve or library entry.')
  }

  return sourceCurve
}

function buildDseCsvTransferContent(request: CurveTransferExportFileRequest) {
  const sourceCurve = resolveDseCsvSourceCurve(request)
  const deadzoneAppliedPoints = buildDeadzoneAppliedExportPolyline(sourceCurve)
  const points =
    sourceCurve.kind === 'polyline'
      ? deadzoneAppliedPoints
      : buildFixedCountPreviewPolyline(deadzoneAppliedPoints, 100)
  const rows = points.map((point, index) => {
    const inverse = buildDseInversePoint(point)
    return [
      index + 1,
      formatTransferNumber(point.x),
      formatTransferNumber(point.y),
      formatTransferNumber(inverse.x),
      formatTransferNumber(inverse.y),
      DSE_CSV_NOTE_TEXT,
    ].join(',')
  })

  return `${[DSE_CSV_HEADER, ...rows].join('\n')}\n`
}

function limitPreviewPolylinePoints(points: CurvePoint[], pointCount: number) {
  const normalized = normalizePreviewPolylinePoints(points)
  const count = Math.max(2, Math.round(pointCount))

  if (normalized.length <= count) {
    return normalized
  }

  const selected = [0, normalized.length - 1]

  while (selected.length < count) {
    let insertIndex = -1
    let insertAfter = -1
    let maxError = -1

    for (let index = 0; index < selected.length - 1; index += 1) {
      const startIndex = selected[index]
      const endIndex = selected[index + 1]
      const candidate = findMaxDeviationPoint(normalized, startIndex, endIndex)

      if (candidate.error > maxError && candidate.index !== -1) {
        maxError = candidate.error
        insertIndex = candidate.index
        insertAfter = index
      }
    }

    if (insertIndex === -1 || insertAfter === -1) {
      break
    }

    selected.splice(insertAfter + 1, 0, insertIndex)
  }

  return selected.map((index) => clonePoint(normalized[index]))
}

function samplePreviewPolylineAtX(points: CurvePoint[], x: number) {
  const normalized = normalizePreviewPolylinePoints(points)
  const first = normalized[0]
  const last = normalized[normalized.length - 1]
  const targetX = Math.min(Math.max(x, first.x), last.x)

  if (targetX <= first.x) {
    return first.y
  }

  if (targetX >= last.x) {
    return last.y
  }

  for (let index = 0; index < normalized.length - 1; index += 1) {
    const start = normalized[index]
    const end = normalized[index + 1]

    if (targetX === end.x) {
      return roundValue(end.y)
    }

    if (targetX >= start.x && targetX <= end.x) {
      const span = end.x - start.x
      if (span <= 0) {
        return roundValue(end.y)
      }
      const ratio = (targetX - start.x) / span
      return roundValue(start.y + (end.y - start.y) * ratio)
    }
  }

  return last.y
}

function buildFixedCountPreviewPolyline(points: CurvePoint[], pointCount: number) {
  const limited = limitPreviewPolylinePoints(points, pointCount)
  const count = Math.max(2, Math.round(pointCount))

  if (limited.length === count) {
    return limited
  }

  const first = limited[0]
  const last = limited[limited.length - 1]
  const spanX = last.x - first.x
  const spanY = last.y - first.y

  return Array.from({ length: count }, (_, index) => {
    const ratio = count === 1 ? 0 : index / (count - 1)
    const x = spanX <= EPSILON_X ? first.x : first.x + spanX * ratio
    const y = spanX <= EPSILON_X ? first.y + spanY * ratio : samplePreviewPolylineAtX(limited, x)
    return {
      x: roundValue(clamp(x), 1),
      y: roundValue(clamp(y), 1),
    }
  })
}

function buildLeadjoyPreviewPolylinePoints(points: CurvePoint[], pointCount: number) {
  const normalized = normalizePreviewPolylinePoints(points)
  const count = Math.max(2, Math.round(pointCount))

  if (normalized.length >= count) {
    return buildFixedCountPreviewPolyline(normalized, count)
  }

  const padded = normalized.map(clonePoint)
  while (padded.length < count) {
    let insertAfter = 0
    let longestSegmentDistance = -1

    for (let index = 0; index < padded.length - 1; index += 1) {
      const start = padded[index]
      const end = padded[index + 1]
      const distance = (end.x - start.x) ** 2 + (end.y - start.y) ** 2

      if (distance > longestSegmentDistance) {
        longestSegmentDistance = distance
        insertAfter = index
      }
    }

    const start = padded[insertAfter]
    const end = padded[insertAfter + 1]
    padded.splice(insertAfter + 1, 0, {
      x: roundValue(clamp((start.x + end.x) / 2), 1),
      y: roundValue(clamp((start.y + end.y) / 2), 1),
    })
  }

  return padded
}

function formatLeadjoyExportNumber(value: number) {
  return formatTransferNumber(clamp(value))
}

function buildLeadjoyJsonTransferContent(request: CurveTransferExportFileRequest) {
  const sourceCurve = resolveLeadjoyJsonSourceCurve(request)
  const deadzoneAppliedPoints = buildDeadzoneAppliedExportPolyline(sourceCurve)
  const data = buildLeadjoyPreviewPolylinePoints(deadzoneAppliedPoints, LEADJOY_POINT_COUNT).flatMap((point) => [
    point.x,
    point.y,
  ])
  const formattedData = data.map(formatLeadjoyExportNumber).join(',')

  return `{\n  "name": ${JSON.stringify(sourceCurve.name || request.fileNameBase)},\n  "data": [${formattedData}]\n}\n`
}

function buildCurveTransferExportArtifact(request: CurveTransferExportFileRequest) {
  const adapter = getCurveTransferAdapter(request.formatId)
  if (!supportsCurveTransferMode(adapter.definition, 'export', request.scope)) {
    throw new Error(`${adapter.definition.label} export does not support scope "${request.scope}".`)
  }
  return adapter.buildExportArtifact(request, buildCurveTransferFormatOption(request.formatId, adapter.definition))
}

export function createDefaultBezier(name: string, color: string): CurveModel {
  const now = new Date().toISOString()
  return {
    id: createCurveId(),
    name,
    kind: 'bezier',
    color,
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: { kind: 'manual', description: 'Manual bezier curve' },
    innerDeadzone: 0,
    outerDeadzone: 0,
    deadzoneAdjustMode: 'compress',
    bezier: {
      p1: { x: 33.33, y: 33.33 },
      p2: { x: 66.67, y: 66.67 },
    },
  }
}

export function createDefaultPolyline(name: string, color: string, pointCount = 8): CurveModel {
  const count = Math.max(2, Math.round(pointCount))
  const step = count === 1 ? 100 : 100 / (count - 1)
  const points: CurvePoint[] = []

  for (let index = 0; index < count; index += 1) {
    const x = roundValue(step * index)
    points.push({ x, y: x })
  }

  const normalized = normalizePolylinePoints(points)
  const now = new Date().toISOString()

  return {
    id: createCurveId(),
    name,
    kind: 'polyline',
    color,
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: { kind: 'manual', description: 'Manual polyline curve' },
    innerDeadzone: 0,
    outerDeadzone: 0,
    deadzoneAdjustMode: 'compress',
    points: normalized,
    basePoints: normalized.map(clonePoint),
  }
}

export function getCurvePointCount(curve: CurveModel | null | undefined) {
  if (!curve) return null
  if (curve.kind === 'bezier') return curve.bezier ? 2 : 0
  const source = curve.basePoints?.length ? curve.basePoints : curve.points ?? []
  return source.length
}

export function getCurveEditorPoints(curve: CurveModel): CurvePoint[] {
  if (curve.kind === 'bezier') {
    return curve.bezier ? [clonePoint(curve.bezier.p1), clonePoint(curve.bezier.p2)] : []
  }

  const source = curve.basePoints?.length ? curve.basePoints : curve.points ?? []
  return normalizePolylinePoints(source)
}

export function normalizeBezierControlPoints(bezier: BezierControlPoints): BezierControlPoints {
  return {
    p1: {
      x: roundValue(clamp(bezier.p1.x)),
      y: roundValue(clamp(bezier.p1.y)),
    },
    p2: {
      x: roundValue(clamp(bezier.p2.x)),
      y: roundValue(clamp(bezier.p2.y)),
    },
  }
}

export function roundBezierControlPointsToIntegers(bezier: BezierControlPoints): BezierControlPoints {
  return normalizeBezierControlPoints({
    p1: {
      x: Math.round(bezier.p1.x),
      y: Math.round(bezier.p1.y),
    },
    p2: {
      x: Math.round(bezier.p2.x),
      y: Math.round(bezier.p2.y),
    },
  })
}

export function normalizePolylinePoints(points: CurvePoint[], dedupeX = false): CurvePoint[] {
  if (!points.length) {
    return [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ]
  }

  if (points.length === 1) {
    return [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ]
  }

  const interior = points
    .slice(1, -1)
    .map((point, originalIndex) => ({
      x: roundValue(clamp(point.x)),
      y: roundValue(clamp(point.y)),
      originalIndex,
    }))
    .sort((left, right) => {
      if (left.x === right.x) {
        return left.originalIndex - right.originalIndex
      }
      return left.x - right.x
    })
    .map(({ x, y }) => ({ x, y }))

  const normalized = [{ x: 0, y: 0 }, ...interior, { x: 100, y: 100 }]

  if (!dedupeX) {
    return normalized
  }

  for (let index = 1; index < normalized.length - 1; index += 1) {
    const previousX = normalized[index - 1].x
    if (normalized[index].x <= previousX) {
      normalized[index].x = roundValue(clamp(previousX + EPSILON_X, 0, 100))
    }
  }

  for (let index = normalized.length - 2; index >= 1; index -= 1) {
    const nextX = normalized[index + 1].x
    if (normalized[index].x >= nextX) {
      normalized[index].x = roundValue(clamp(nextX - EPSILON_X, 0, 100))
    }
  }

  normalized[0] = { x: 0, y: 0 }
  normalized[normalized.length - 1] = { x: 100, y: 100 }
  return normalized
}

export function roundPolylinePointsToIntegers(points: CurvePoint[]): CurvePoint[] {
  return normalizePolylinePoints(
    points.map((point) => ({
      x: Math.round(point.x),
      y: Math.round(point.y),
    })),
  )
}

export function polylinePointCount(curve: CurveModel) {
  return curve.points?.length ?? 0
}

export function evaluateBezier(bezier: BezierControlPoints, t: number): CurvePoint {
  const inv = 1 - t
  const p0 = { x: 0, y: 0 }
  const p3 = { x: 100, y: 100 }

  const x =
    inv ** 3 * p0.x +
    3 * inv ** 2 * t * bezier.p1.x +
    3 * inv * t ** 2 * bezier.p2.x +
    t ** 3 * p3.x

  const y =
    inv ** 3 * p0.y +
    3 * inv ** 2 * t * bezier.p1.y +
    3 * inv * t ** 2 * bezier.p2.y +
    t ** 3 * p3.y

  return { x, y }
}

export function sampleBezierAtX(bezier: BezierControlPoints, x: number) {
  const targetX = clamp(x)
  if (targetX <= 0) return 0
  if (targetX >= 100) return 100

  let low = 0
  let high = 1

  for (let iteration = 0; iteration < 28; iteration += 1) {
    const mid = (low + high) / 2
    const point = evaluateBezier(bezier, mid)
    if (point.x < targetX) {
      low = mid
    } else {
      high = mid
    }
  }

  return roundValue(clamp(evaluateBezier(bezier, (low + high) / 2).y))
}

export function samplePolylineAtX(points: CurvePoint[], x: number) {
  const normalized = normalizePolylinePoints(points)
  const targetX = clamp(x)

  if (targetX <= normalized[0].x) {
    return normalized[0].y
  }

  if (targetX >= normalized[normalized.length - 1].x) {
    return normalized[normalized.length - 1].y
  }

  for (let index = 0; index < normalized.length - 1; index += 1) {
    const start = normalized[index]
    const end = normalized[index + 1]

    if (targetX === end.x) {
      return roundValue(end.y)
    }

    if (targetX >= start.x && targetX <= end.x) {
      const span = end.x - start.x
      if (span <= 0) {
        return roundValue(end.y)
      }
      const ratio = (targetX - start.x) / span
      return roundValue(start.y + (end.y - start.y) * ratio)
    }
  }

  return normalized[normalized.length - 1].y
}

export function sampleCurveAtX(curve: CurveModel, x: number) {
  if (curve.kind === 'bezier' && curve.bezier) {
    return sampleBezierAtX(curve.bezier, x)
  }
  return samplePolylineAtX(curve.points ?? [], x)
}

function buildEffectiveCurvePreviewPolyline(curve: CurveModel) {
  const sourcePoints =
    curve.kind === 'bezier'
      ? convertBezierToPolyline(curve, 100)
      : curve.basePoints?.length
        ? curve.basePoints
        : curve.points ?? []

  return applyDeadzoneToPolyline(sourcePoints, curve.innerDeadzone, curve.outerDeadzone, curve.deadzoneAdjustMode)
}

function sampleEffectiveCurveAtX(curve: CurveModel, x: number) {
  return samplePreviewPolylineAtX(buildEffectiveCurvePreviewPolyline(curve), x)
}

export function buildCurveCompositionPreview(
  first: CurveModel,
  second: CurveModel,
  pointCount: number,
  density = 400,
): CurveCompositionPreviewResult {
  const firstPoints = buildEffectiveCurvePreviewPolyline(first)
  const secondPoints = buildEffectiveCurvePreviewPolyline(second)
  const denseResultPoints: CurvePoint[] = []

  for (let index = 0; index <= density; index += 1) {
    const x = roundValue((100 / density) * index)
    const firstY = samplePreviewPolylineAtX(firstPoints, x)
    denseResultPoints.push({
      x,
      y: samplePreviewPolylineAtX(secondPoints, firstY),
    })
  }

  return {
    firstPoints,
    secondPoints,
    resultPoints: buildAdaptivePreviewPolyline(denseResultPoints, pointCount),
  }
}

export function generateComposedCurve(
  first: CurveModel,
  second: CurveModel,
  pointCount: number,
  name: string,
  color: string,
): CurveModel {
  const now = new Date().toISOString()
  const preview = buildCurveCompositionPreview(first, second, pointCount)
  const innerDeadzone = pointToInnerDeadzone(preview.resultPoints[0] ?? { x: 0, y: 0 })
  const outerDeadzone = pointToOuterDeadzone(preview.resultPoints.at(-1) ?? { x: 100, y: 100 })
  const basePoints = restoreBasePolylineFromDeadzonePreview(preview.resultPoints, innerDeadzone, outerDeadzone, 'compress')

  return {
    id: createCurveId(),
    name,
    kind: 'polyline',
    color,
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: {
      kind: 'composition',
      description: `Sequential composition: ${first.name} -> ${second.name}`,
      sourceCurveIds: [first.id, second.id],
    },
    innerDeadzone,
    outerDeadzone,
    deadzoneAdjustMode: 'compress',
    points: preview.resultPoints.map(clonePoint),
    basePoints,
  }
}

function samplePreviewPolylineInputAtY(points: CurvePoint[], y: number) {
  const normalized = normalizePreviewPolylinePoints(points)
  const targetY = clamp(y)
  const first = normalized[0]
  const last = normalized[normalized.length - 1]

  if (targetY <= first.y) {
    return 0
  }

  if (targetY >= last.y) {
    return last.x
  }

  let closest = first
  let closestError = Math.abs(first.y - targetY)

  for (let index = 0; index < normalized.length - 1; index += 1) {
    const start = normalized[index]
    const end = normalized[index + 1]
    const startError = Math.abs(start.y - targetY)
    const endError = Math.abs(end.y - targetY)

    if (startError < closestError) {
      closest = start
      closestError = startError
    }

    if (endError < closestError) {
      closest = end
      closestError = endError
    }

    const minY = Math.min(start.y, end.y)
    const maxY = Math.max(start.y, end.y)
    if (targetY < minY || targetY > maxY) {
      continue
    }

    const spanY = end.y - start.y
    if (Math.abs(spanY) <= EPSILON_X) {
      return roundValue(start.x)
    }

    const ratio = (targetY - start.y) / spanY
    return roundValue(clamp(start.x + (end.x - start.x) * ratio))
  }

  return roundValue(closest.x)
}

export function projectPolylinePointsOntoBezier(points: CurvePoint[], bezier: BezierControlPoints): CurvePoint[] {
  return normalizePolylinePoints(points).map((point) => ({
    x: point.x,
    y: sampleBezierAtX(bezier, point.x),
  }))
}

function buildCompensationReferencePoints(source: CurveModel, target: CurveModel, density = 400) {
  const densePoints: CurvePoint[] = []
  const sourcePreview = buildEffectiveCurvePreviewPolyline(source)
  const targetPreview = buildEffectiveCurvePreviewPolyline(target)

  for (let index = 0; index <= density; index += 1) {
    const x = roundValue((100 / density) * index)
    const targetY = samplePreviewPolylineAtX(targetPreview, x)
    const sourceInput = samplePreviewPolylineInputAtY(sourcePreview, targetY)
    densePoints.push({
      x,
      y: roundValue(sourceInput),
    })
  }

  return densePoints
}

function findMaxDeviationPoint(points: CurvePoint[], startIndex: number, endIndex: number) {
  if (endIndex - startIndex <= 1) {
    return { index: -1, error: -1 }
  }

  const start = points[startIndex]
  const end = points[endIndex]
  const spanX = end.x - start.x
  let bestIndex = -1
  let bestError = -1

  for (let index = startIndex + 1; index < endIndex; index += 1) {
    const point = points[index]
    const expectedY =
      spanX <= EPSILON_X
        ? start.y
        : start.y + ((point.x - start.x) / spanX) * (end.y - start.y)
    const error = Math.abs(point.y - expectedY)

    if (error > bestError) {
      bestError = error
      bestIndex = index
    }
  }

  return { index: bestIndex, error: bestError }
}

function buildAdaptivePolylineGreedy(points: CurvePoint[], pointCount: number) {
  const normalized = normalizePolylinePoints(points, true)
  const count = Math.max(2, Math.round(pointCount))

  if (normalized.length <= count) {
    return normalized
  }

  const selected = [0, normalized.length - 1]

  while (selected.length < count) {
    let insertIndex = -1
    let insertAfter = -1
    let maxError = -1

    for (let index = 0; index < selected.length - 1; index += 1) {
      const startIndex = selected[index]
      const endIndex = selected[index + 1]
      const candidate = findMaxDeviationPoint(normalized, startIndex, endIndex)

      if (candidate.error > maxError && candidate.index !== -1) {
        maxError = candidate.error
        insertIndex = candidate.index
        insertAfter = index
      }
    }

    if (insertIndex === -1 || insertAfter === -1) {
      break
    }

    selected.splice(insertAfter + 1, 0, insertIndex)
  }

  return selected.map((index) => normalized[index])
}

function buildSegmentCostMatrix(points: CurvePoint[]) {
  const length = points.length
  const costs = Array.from({ length }, () => new Array<number>(length).fill(0))

  for (let startIndex = 0; startIndex < length - 1; startIndex += 1) {
    for (let endIndex = startIndex + 1; endIndex < length; endIndex += 1) {
      const start = points[startIndex]
      const end = points[endIndex]
      const spanX = end.x - start.x

      if (spanX <= EPSILON_X) {
        costs[startIndex][endIndex] = 0
        continue
      }

      let maxError = 0

      for (let index = startIndex + 1; index < endIndex; index += 1) {
        const point = points[index]
        const expectedY = start.y + ((point.x - start.x) / spanX) * (end.y - start.y)
        const error = Math.abs(point.y - expectedY)
        if (error > maxError) {
          maxError = error
        }
      }

      costs[startIndex][endIndex] = maxError
    }
  }

  return costs
}

function buildAdaptivePolyline(points: CurvePoint[], pointCount: number) {
  const normalized = normalizePolylinePoints(points, true)
  const count = Math.max(2, Math.round(pointCount))
  const length = normalized.length

  if (length <= count) {
    return normalized
  }

  const costs = buildSegmentCostMatrix(normalized)
  const dp = Array.from({ length }, () => new Array<number>(count + 1).fill(Number.POSITIVE_INFINITY))
  const previous = Array.from({ length }, () => new Array<number>(count + 1).fill(-1))

  dp[0][1] = 0

  for (let usedPoints = 2; usedPoints <= count; usedPoints += 1) {
    for (let endIndex = usedPoints - 1; endIndex < length; endIndex += 1) {
      for (let previousIndex = usedPoints - 2; previousIndex < endIndex; previousIndex += 1) {
        const candidate = Math.max(dp[previousIndex][usedPoints - 1], costs[previousIndex][endIndex])
        if (candidate < dp[endIndex][usedPoints]) {
          dp[endIndex][usedPoints] = candidate
          previous[endIndex][usedPoints] = previousIndex
        }
      }
    }
  }

  if (!Number.isFinite(dp[length - 1][count])) {
    return buildAdaptivePolylineGreedy(normalized, count)
  }

  const selectedIndices: number[] = []
  let currentIndex = length - 1
  let usedPoints = count

  while (usedPoints >= 1 && currentIndex >= 0) {
    selectedIndices.push(currentIndex)
    currentIndex = previous[currentIndex][usedPoints]
    usedPoints -= 1
  }

  selectedIndices.reverse()
  return selectedIndices.map((index) => normalized[index])
}

function buildAdaptivePreviewPolyline(points: CurvePoint[], pointCount: number) {
  const normalized = normalizePreviewPolylinePoints(points)
  const count = Math.max(2, Math.round(pointCount))
  const length = normalized.length

  if (length <= count) {
    return normalized
  }

  const costs = buildSegmentCostMatrix(normalized)
  const dp = Array.from({ length }, () => new Array<number>(count + 1).fill(Number.POSITIVE_INFINITY))
  const previous = Array.from({ length }, () => new Array<number>(count + 1).fill(-1))

  dp[0][1] = 0

  for (let usedPoints = 2; usedPoints <= count; usedPoints += 1) {
    for (let endIndex = usedPoints - 1; endIndex < length; endIndex += 1) {
      for (let previousIndex = usedPoints - 2; previousIndex < endIndex; previousIndex += 1) {
        const candidate = Math.max(dp[previousIndex][usedPoints - 1], costs[previousIndex][endIndex])
        if (candidate < dp[endIndex][usedPoints]) {
          dp[endIndex][usedPoints] = candidate
          previous[endIndex][usedPoints] = previousIndex
        }
      }
    }
  }

  if (!Number.isFinite(dp[length - 1][count])) {
    return limitPreviewPolylinePoints(normalized, count)
  }

  const selectedIndices: number[] = []
  let currentIndex = length - 1
  let usedPoints = count

  while (usedPoints >= 1 && currentIndex >= 0) {
    selectedIndices.push(currentIndex)
    currentIndex = previous[currentIndex][usedPoints]
    usedPoints -= 1
  }

  selectedIndices.reverse()
  return selectedIndices.map((index) => normalized[index])
}

function buildDenseBezierPolyline(bezier: BezierControlPoints, density = 400) {
  const points: CurvePoint[] = []

  for (let index = 0; index <= density; index += 1) {
    const x = roundValue((100 / density) * index)
    points.push({
      x,
      y: sampleBezierAtX(bezier, x),
    })
  }

  return points
}

interface PolylineFitReferenceSample {
  x: number
  y: number
}

const POLYLINE_TO_BEZIER_SAMPLE_DENSITY = 400
const POLYLINE_TO_BEZIER_COARSE_STEP = 12.5
const POLYLINE_TO_BEZIER_LOCAL_INITIAL_STEP = 6
const POLYLINE_TO_BEZIER_LOCAL_MIN_STEP = 0.1875
const POLYLINE_TO_BEZIER_BEST_CANDIDATE_COUNT = 8

function buildPolylineFitReferenceSamples(points: CurvePoint[], density = POLYLINE_TO_BEZIER_SAMPLE_DENSITY) {
  const normalized = normalizePolylinePoints(points, true)
  const samples: PolylineFitReferenceSample[] = []

  for (let index = 0; index <= density; index += 1) {
    const x = roundValue((100 / density) * index)
    samples.push({
      x,
      y: samplePolylineAtX(normalized, x),
    })
  }

  return samples
}

function normalizeBezierFitCandidate(bezier: BezierControlPoints): BezierControlPoints {
  const normalized = normalizeBezierControlPoints(bezier)

  if (normalized.p1.x > normalized.p2.x) {
    return {
      p1: {
        x: normalized.p2.x,
        y: normalized.p1.y,
      },
      p2: {
        x: normalized.p1.x,
        y: normalized.p2.y,
      },
    }
  }

  return normalized
}

function buildNormalizedBezierPolynomial(bezier: BezierControlPoints) {
  const x1 = bezier.p1.x / 100
  const x2 = bezier.p2.x / 100
  const y1 = bezier.p1.y / 100
  const y2 = bezier.p2.y / 100

  return {
    ax: 1 - 3 * x2 + 3 * x1,
    bx: 3 * x2 - 6 * x1,
    cx: 3 * x1,
    ay: 1 - 3 * y2 + 3 * y1,
    by: 3 * y2 - 6 * y1,
    cy: 3 * y1,
  }
}

function sampleNormalizedBezierAtXForFit(
  bezier: BezierControlPoints,
  targetXPercent: number,
): number {
  if (targetXPercent <= 0) return 0
  if (targetXPercent >= 100) return 100

  const { ax, bx, cx, ay, by, cy } = buildNormalizedBezierPolynomial(bezier)
  const targetX = targetXPercent / 100
  let t = targetX

  for (let iteration = 0; iteration < 6; iteration += 1) {
    const x = ((ax * t + bx) * t + cx) * t
    const derivative = (3 * ax * t + 2 * bx) * t + cx
    if (Math.abs(derivative) <= 1e-6) {
      break
    }

    const next = t - (x - targetX) / derivative
    if (next < 0 || next > 1) {
      break
    }
    t = next
  }

  let low = Math.max(0, t - 0.2)
  let high = Math.min(1, t + 0.2)

  for (let iteration = 0; iteration < 10; iteration += 1) {
    const mid = (low + high) / 2
    const x = ((ax * mid + bx) * mid + cx) * mid
    if (x < targetX) {
      low = mid
    } else {
      high = mid
    }
  }

  const solvedT = (low + high) / 2
  const y = ((ay * solvedT + by) * solvedT + cy) * solvedT
  return y * 100
}

function evaluateBezierFitStats(bezier: BezierControlPoints, referenceSamples: PolylineFitReferenceSample[]): CurveFitStats {
  const normalized = normalizeBezierFitCandidate(bezier)
  const errors = referenceSamples.map((sample) => Math.abs(sampleNormalizedBezierAtXForFit(normalized, sample.x) - sample.y))
  const sortedErrors = [...errors].sort((left, right) => left - right)
  const sampleCount = errors.length
  const p95Index = Math.min(sortedErrors.length - 1, Math.max(0, Math.ceil(sortedErrors.length * 0.95) - 1))
  const meanError = errors.reduce((sum, value) => sum + value, 0) / Math.max(1, sampleCount)
  const maxError = Math.max(...errors, 0)
  const p95Error = sortedErrors[p95Index] ?? 0

  return {
    maxError: roundValue(maxError),
    meanError: roundValue(meanError),
    p95Error: roundValue(p95Error),
    sampleCount,
    score: roundValue(maxError * 0.55 + p95Error * 0.3 + meanError * 0.15),
  }
}

function evaluateBezierFitCandidate(bezier: BezierControlPoints, referenceSamples: PolylineFitReferenceSample[]) {
  const normalized = normalizeBezierFitCandidate(bezier)
  const stats = evaluateBezierFitStats(normalized, referenceSamples)

  return {
    bezier: normalized,
    stats,
  }
}

function isBetterFit(left: CurveFitStats, right: CurveFitStats) {
  if (left.score !== right.score) return left.score < right.score
  if (left.maxError !== right.maxError) return left.maxError < right.maxError
  if (left.p95Error !== right.p95Error) return left.p95Error < right.p95Error
  return left.meanError < right.meanError
}

function buildPolylineBezierCoarseCandidates(referenceSamples: PolylineFitReferenceSample[]) {
  const candidates: Array<{ bezier: BezierControlPoints; stats: CurveFitStats }> = []
  const values: number[] = []

  for (let value = 0; value <= 100 + 0.0001; value += POLYLINE_TO_BEZIER_COARSE_STEP) {
    values.push(roundValue(Math.min(100, value)))
  }

  for (const p1x of values) {
    for (const p1y of values) {
      for (const p2x of values) {
        if (p2x < p1x) continue

        for (const p2y of values) {
          const candidate = evaluateBezierFitCandidate(
            {
              p1: { x: p1x, y: p1y },
              p2: { x: p2x, y: p2y },
            },
            referenceSamples,
          )
          candidates.push(candidate)
        }
      }
    }
  }

  candidates.sort((left, right) => {
    if (left.stats.score !== right.stats.score) return left.stats.score - right.stats.score
    if (left.stats.maxError !== right.stats.maxError) return left.stats.maxError - right.stats.maxError
    if (left.stats.p95Error !== right.stats.p95Error) return left.stats.p95Error - right.stats.p95Error
    return left.stats.meanError - right.stats.meanError
  })

  return candidates.slice(0, POLYLINE_TO_BEZIER_BEST_CANDIDATE_COUNT)
}

function refinePolylineBezierCandidate(
  seed: BezierControlPoints,
  referenceSamples: PolylineFitReferenceSample[],
): { bezier: BezierControlPoints; stats: CurveFitStats } {
  let best = evaluateBezierFitCandidate(seed, referenceSamples)
  let step = POLYLINE_TO_BEZIER_LOCAL_INITIAL_STEP

  while (step >= POLYLINE_TO_BEZIER_LOCAL_MIN_STEP) {
    let improved = false
    const trialCandidates: BezierControlPoints[] = [
      { p1: { x: best.bezier.p1.x + step, y: best.bezier.p1.y }, p2: { ...best.bezier.p2 } },
      { p1: { x: best.bezier.p1.x - step, y: best.bezier.p1.y }, p2: { ...best.bezier.p2 } },
      { p1: { x: best.bezier.p1.x, y: best.bezier.p1.y + step }, p2: { ...best.bezier.p2 } },
      { p1: { x: best.bezier.p1.x, y: best.bezier.p1.y - step }, p2: { ...best.bezier.p2 } },
      { p1: { ...best.bezier.p1 }, p2: { x: best.bezier.p2.x + step, y: best.bezier.p2.y } },
      { p1: { ...best.bezier.p1 }, p2: { x: best.bezier.p2.x - step, y: best.bezier.p2.y } },
      { p1: { ...best.bezier.p1 }, p2: { x: best.bezier.p2.x, y: best.bezier.p2.y + step } },
      { p1: { ...best.bezier.p1 }, p2: { x: best.bezier.p2.x, y: best.bezier.p2.y - step } },
    ]

    for (const trial of trialCandidates) {
      const candidate = evaluateBezierFitCandidate(trial, referenceSamples)
      if (isBetterFit(candidate.stats, best.stats)) {
        best = candidate
        improved = true
      }
    }

    if (!improved) {
      step /= 2
    }
  }

  return best
}

function classifyPolylineBezierFitQuality(stats: CurveFitStats): CurveFitQuality {
  if (stats.maxError > 4 || stats.p95Error > 2.5) {
    return 'warning'
  }

  return 'good'
}

export function convertBezierToPolyline(curve: CurveModel, pointCount: number): CurvePoint[] {
  if (curve.kind !== 'bezier' || !curve.bezier) {
    return normalizePolylinePoints(curve.points ?? [])
  }

  return buildAdaptivePolyline(buildDenseBezierPolyline(curve.bezier), pointCount)
}

export function convertPolylineToBezier(curve: CurveModel): PolylineBezierFitResult {
  const sourcePoints =
    curve.kind === 'polyline'
      ? curve.basePoints?.length
        ? curve.basePoints
        : curve.points ?? []
      : curve.points ?? []
  const referenceSamples = buildPolylineFitReferenceSamples(sourcePoints)
  const coarseCandidates = buildPolylineBezierCoarseCandidates(referenceSamples)
  const refinedCandidates = coarseCandidates.map((candidate) => refinePolylineBezierCandidate(candidate.bezier, referenceSamples))

  const best =
    refinedCandidates.find((candidate) =>
      refinedCandidates.every((other) => candidate === other || isBetterFit(candidate.stats, other.stats) || candidate.stats.score === other.stats.score),
    ) ?? refinedCandidates[0] ?? evaluateBezierFitCandidate(createDefaultBezier('Fit', CURVE_COLOR_PALETTE[0]).bezier!, referenceSamples)

  return {
    bezier: best.bezier,
    stats: best.stats,
    fitQuality: classifyPolylineBezierFitQuality(best.stats),
  }
}

export function clampSignedDeadzone(value: number) {
  return roundValue(Math.min(100, Math.max(-100, Number.isFinite(value) ? value : 0)))
}

export function innerDeadzoneToPoint(value: number): CurvePoint {
  const normalized = clampSignedDeadzone(value)
  if (normalized > 0) {
    return { x: normalized, y: 0 }
  }
  if (normalized < 0) {
    return { x: 0, y: roundValue(Math.abs(normalized)) }
  }
  return { x: 0, y: 0 }
}

export function outerDeadzoneToPoint(value: number): CurvePoint {
  const normalized = clampSignedDeadzone(value)
  if (normalized > 0) {
    return { x: roundValue(100 - normalized), y: 100 }
  }
  if (normalized < 0) {
    return { x: 100, y: roundValue(100 - Math.abs(normalized)) }
  }
  return { x: 100, y: 100 }
}

export function pointToInnerDeadzone(point: CurvePoint): number {
  if (point.x >= point.y) {
    return clampSignedDeadzone(point.x)
  }
  return clampSignedDeadzone(-point.y)
}

export function pointToOuterDeadzone(point: CurvePoint): number {
  const distanceX = 100 - point.x
  const distanceY = 100 - point.y
  if (distanceX >= distanceY) {
    return clampSignedDeadzone(distanceX)
  }
  return clampSignedDeadzone(-distanceY)
}

function normalizePreviewPolylinePoints(points: CurvePoint[]) {
  if (points.length < 2) {
    return [
      { x: 0, y: 0 },
      { x: 100, y: 100 },
    ]
  }

  const normalized = points.map((point) => ({
    x: roundValue(clamp(point.x)),
    y: roundValue(clamp(point.y)),
  }))

  for (let index = 1; index < normalized.length; index += 1) {
    if (normalized[index].x < normalized[index - 1].x) {
      normalized[index].x = normalized[index - 1].x
    }
  }

  for (let index = normalized.length - 2; index >= 0; index -= 1) {
    if (normalized[index].x > normalized[index + 1].x) {
      normalized[index].x = normalized[index + 1].x
    }
  }

  return normalized.map((point) => ({ x: roundValue(point.x), y: roundValue(point.y) }))
}

export function applyDeadzoneToPolyline(
  sourcePoints: CurvePoint[],
  innerDeadzone: number,
  outerDeadzone: number,
  mode: DeadzoneAdjustMode,
) {
  const normalized = normalizePolylinePoints(sourcePoints)
  const start = innerDeadzoneToPoint(innerDeadzone)
  const end = outerDeadzoneToPoint(outerDeadzone)

  if (mode === 'edge-only') {
    return normalizePreviewPolylinePoints([start, ...normalized.slice(1, -1).map(clonePoint), end])
  }

  const effectiveStartX = start.x
  const effectiveEndX = end.x
  const sourceDomainStart = normalized[0].x
  const sourceDomainEnd = normalized[normalized.length - 1].x
  const sourceDomainSpan = Math.max(EPSILON_X, sourceDomainEnd - sourceDomainStart)
  const targetDomainSpan = Math.max(0, effectiveEndX - effectiveStartX)
  const startYOffset = start.y
  const endYInset = 100 - end.y
  const sourceRangeStart = normalized[0].y
  const sourceRangeEnd = normalized[normalized.length - 1].y
  const sourceRangeSpan = Math.max(EPSILON_X, sourceRangeEnd - sourceRangeStart)
  const targetRangeSpan = Math.max(0, 100 - startYOffset - endYInset)

  const remapped = normalized.map((point, index) => {
    if (index === 0) return start
    if (index === normalized.length - 1) return end

    const progressX = (point.x - sourceDomainStart) / sourceDomainSpan
    const progressY = (point.y - sourceRangeStart) / sourceRangeSpan
    return {
      x: roundValue(effectiveStartX + targetDomainSpan * progressX),
      y: roundValue(startYOffset + targetRangeSpan * progressY),
    }
  })

  return normalizePreviewPolylinePoints(remapped)
}

export function generateCompensationCurve(
  source: CurveModel,
  target: CurveModel,
  pointCount: number,
  name: string,
  color: string,
  roundValues = false,
): CurveModel {
  const now = new Date().toISOString()
  const rawPreviewPoints = buildAdaptivePreviewPolyline(buildCompensationReferencePoints(source, target), pointCount)
  const previewPoints = roundValues ? roundPolylinePointsToIntegers(rawPreviewPoints) : rawPreviewPoints
  const innerDeadzone = pointToInnerDeadzone(previewPoints[0] ?? { x: 0, y: 0 })
  const outerDeadzone = pointToOuterDeadzone(previewPoints[previewPoints.length - 1] ?? { x: 100, y: 100 })
  const basePoints = restoreBasePolylineFromDeadzonePreview(previewPoints, innerDeadzone, outerDeadzone, 'compress')
  const finalBasePoints = roundValues ? roundPolylinePointsToIntegers(basePoints) : basePoints
  const points = applyDeadzoneToPolyline(finalBasePoints, innerDeadzone, outerDeadzone, 'compress')

  return {
    id: createCurveId(),
    name,
    kind: 'polyline',
    color,
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: {
      kind: 'compensation',
      description: `Controller pre-compensation: ${source.name} -> ${target.name}`,
      sourceCurveIds: [source.id, target.id],
    },
    innerDeadzone,
    outerDeadzone,
    deadzoneAdjustMode: 'compress',
    points,
    basePoints: finalBasePoints.map(clonePoint),
  }
}

export function buildCompensationPreview(
  source: CurveModel,
  target: CurveModel,
  pointCount: number,
  density = 400,
  roundValues = false,
): CompensationPreviewResult {
  const rawCompensationPoints = buildAdaptivePreviewPolyline(buildCompensationReferencePoints(source, target, density), pointCount)
  const compensationPoints = roundValues ? roundPolylinePointsToIntegers(rawCompensationPoints) : rawCompensationPoints
  const sourcePreview = buildEffectiveCurvePreviewPolyline(source)
  const targetPreview = buildEffectiveCurvePreviewPolyline(target)
  const validatedPoints: CurvePoint[] = []
  const targetPoints: CurvePoint[] = []
  const errors: number[] = []

  for (let index = 0; index <= density; index += 1) {
    const x = roundValue((100 / density) * index)
    const targetY = samplePreviewPolylineAtX(targetPreview, x)
    const sourceInput = samplePreviewPolylineAtX(compensationPoints, x)
    const validatedY = samplePreviewPolylineAtX(sourcePreview, sourceInput)
    errors.push(Math.abs(validatedY - targetY))
    validatedPoints.push({ x, y: roundValue(validatedY) })
    targetPoints.push({ x, y: roundValue(targetY) })
  }

  const sortedErrors = [...errors].sort((left, right) => left - right)
  const p95Index = Math.min(sortedErrors.length - 1, Math.max(0, Math.ceil(sortedErrors.length * 0.95) - 1))
  const meanError = errors.reduce((sum, value) => sum + value, 0) / Math.max(1, errors.length)

  return {
    compensationPoints,
    validatedPoints,
    targetPoints,
    stats: {
      maxError: roundValue(Math.max(...errors, 0)),
      meanError: roundValue(meanError),
      p95Error: roundValue(sortedErrors[p95Index] ?? 0),
      sampleCount: errors.length,
    },
  }
}

export function createCurveLibraryEntry(curve: CurveModel): CurveLibraryEntry {
  return {
    id: createCurveId('library'),
    name: curve.name,
    kind: curve.kind,
    savedAt: new Date().toISOString(),
    note: '',
    curve: cloneCurve(curve),
    submission: {
      status: 'not_submitted',
    },
  }
}

export function getCurveTransferFormatOptions({
  mode,
  scope,
}: {
  mode: CurveTransferMode
  scope: CurveTransferScope
}): CurveTransferFormatOption[] {
  return (Object.entries(CURVE_TRANSFER_FORMAT_ADAPTERS) as Array<[CurveTransferFormatId, CurveTransferFormatAdapter]>)
    .filter(([, adapter]) => supportsCurveTransferMode(adapter.definition, mode, scope))
    .map(([id, adapter]) => buildCurveTransferFormatOption(id, adapter.definition))
}

export function importCurveLibraryEntriesFromFileText(raw: string, source: CurveTransferSourceMeta): CurveLibraryEntry[] {
  const adapter = getCurveTransferAdapter(source.formatId)
  const targetScope = source.scope || 'library-import'
  if (!supportsCurveTransferMode(adapter.definition, 'import', targetScope)) {
    return []
  }
  return adapter.importLibraryEntries(raw, source)
}

export function buildCurveTransferExportFile(request: CurveTransferExportFileRequest): CurveTransferExportFileResult {
  const artifact = buildCurveTransferExportArtifact(request)
  return {
    filename: artifact.filename,
    mimeType: artifact.format.mimeType,
    content: artifact.content,
  }
}

export function buildCurveTransferClipboardText(request: CurveTransferExportFileRequest) {
  return buildCurveTransferExportFile(request).content
}

export function buildCurveLibraryEntryExportPayload(entry: CurveLibraryEntry): CurveTransferBundlePayload {
  const artifact = buildCurveTransferExportArtifact({
    formatId: CONTROLLERMETA_FORMAT_ID,
    scope: 'library-entry',
    libraryEntry: entry,
    fileNameBase: entry.name,
  })
  if (!artifact.payload) {
    throw new Error('ControllerMeta library entry export did not produce a payload.')
  }
  return artifact.payload
}

export function buildCurveLibraryBundleExportPayload(entries: CurveLibraryEntry[]): CurveTransferBundlePayload {
  const artifact = buildCurveTransferExportArtifact({
    formatId: CONTROLLERMETA_FORMAT_ID,
    scope: 'library-bundle',
    libraryEntries: entries,
    fileNameBase: 'curve_library',
  })
  if (!artifact.payload) {
    throw new Error('ControllerMeta library bundle export did not produce a payload.')
  }
  return artifact.payload
}

export function buildCurveExportPayload(curve: CurveModel): CurveTransferBundlePayload {
  const artifact = buildCurveTransferExportArtifact({
    formatId: CONTROLLERMETA_FORMAT_ID,
    scope: 'selected-curve',
    curve,
    fileNameBase: curve.name,
  })
  if (!artifact.payload) {
    throw new Error('ControllerMeta curve export did not produce a payload.')
  }
  return artifact.payload
}

export function downloadCurveExport(filename: string, payload: CurveTransferBundlePayload) {
  downloadJsonFile(filename, payload)
}

export function downloadCurveLibraryExport(filename: string, payload: CurveTransferBundlePayload) {
  downloadJsonFile(filename, payload)
}

function downloadJsonFile(filename: string, payload: unknown) {
  const blob = new Blob([`${JSON.stringify(payload, null, 2)}\n`], {
    type: 'application/json;charset=utf-8',
  })

  const url = URL.createObjectURL(blob)
  const anchor = document.createElement('a')
  anchor.href = url
  anchor.download = filename
  document.body.appendChild(anchor)
  anchor.click()
  anchor.remove()
  URL.revokeObjectURL(url)
}

export function importCurveLibraryEntries(raw: string): CurveLibraryEntry[] {
  return importCurveLibraryEntriesFromFileText(raw, {
    formatId: CONTROLLERMETA_FORMAT_ID,
  })
}

export function loadRemoteCurveLibraryConfig(): RemoteCurveLibraryConfig {
  return {
    url: loadRemoteCurveLibraryUrl(),
  }
}

export function loadRemoteCurveLibraryUrl() {
  try {
    const raw = localStorage.getItem(REMOTE_CURVE_LIBRARY_URL_KEY)?.trim()
    return raw || DEFAULT_REMOTE_CURVE_LIBRARY_URL
  } catch {
    return DEFAULT_REMOTE_CURVE_LIBRARY_URL
  }
}

export function saveRemoteCurveLibraryUrl(url: string) {
  localStorage.setItem(REMOTE_CURVE_LIBRARY_URL_KEY, url.trim())
}

export function resetRemoteCurveLibraryUrl() {
  localStorage.removeItem(REMOTE_CURVE_LIBRARY_URL_KEY)
}

export function isValidRemoteCurveLibraryUrl(value: string) {
  try {
    const parsed = new URL(value.trim())
    return parsed.protocol === 'http:' || parsed.protocol === 'https:'
  } catch {
    return false
  }
}

export function parseRemoteCurveLibraryItems(raw: string, sourceUrl: string): RemoteCurveLibraryItem[] {
  const parsed = JSON.parse(raw) as unknown

  if (Array.isArray(parsed)) {
    return parsed
      .map((record, index): RemoteCurveLibraryItem | null => {
        const fallbackName = `Remote Curve ${index + 1}`
        const entry = normalizeImportedLibraryEntry(record, fallbackName)
        if (!entry) return null

        const recordObject = isRecord(record) ? record : {}
        return {
          remoteId: getTrimmedString(recordObject.sourceId) || getTrimmedString(recordObject.id) || entry.curve.id,
          source: 'official',
          name: getTrimmedString(recordObject.name) || entry.name,
          kind: entry.kind,
          authorName: getTrimmedString(recordObject.authorName) || 'ControllerMeta',
          description: getTrimmedString(recordObject.description) || entry.note || '',
          note: entry.note || '',
          curve: {
            ...entry.curve,
            name: getTrimmedString(recordObject.name) || entry.name,
          },
          savedAt: getTrimmedString(recordObject.createdAt) || getTrimmedString(recordObject.savedAt) || undefined,
          sourceUrl,
        } satisfies RemoteCurveLibraryItem
      })
      .filter((item): item is RemoteCurveLibraryItem => item !== null)
  }

  const candidates = collectControllerMetaImportCandidates(parsed)

  return candidates
    .map((candidate, index): RemoteCurveLibraryItem | null => {
      const fallbackName = `Remote Curve ${index + 1}`
      const entry = normalizeImportedLibraryEntry(candidate, fallbackName)
      if (!entry) return null

      const candidateRecord = isRecord(candidate) ? candidate : {}
      const curveRecord = isRecord(candidateRecord.curve) ? candidateRecord.curve : candidateRecord
      return {
        remoteId: getTrimmedString(candidateRecord.libraryEntryId) || getTrimmedString(curveRecord.id) || entry.curve.id,
        source: 'official',
        name: entry.name,
        kind: entry.kind,
        authorName: getTrimmedString(candidateRecord.authorName) || 'ControllerMeta',
        description: getTrimmedString(candidateRecord.description) || entry.note || '',
        note: entry.note || '',
        curve: {
          ...entry.curve,
          name: entry.name,
        },
        savedAt: getTrimmedString(candidateRecord.savedAt) || undefined,
        sourceUrl,
      } satisfies RemoteCurveLibraryItem
    })
    .filter((item): item is RemoteCurveLibraryItem => item !== null)
}

export function buildCanvasCurveFromRemoteItem(item: RemoteCurveLibraryItem, color?: string): CurveModel {
  const curve = cloneCurve(item.curve)
  const now = new Date().toISOString()
  const runtimeId = createCurveId('curve_remote')

  curve.id = runtimeId
  curve.name = item.name
  curve.color = typeof color === 'string' && color.trim().length > 0 ? color : curve.color
  curve.visible = true
  curve.createdAt = now
  curve.updatedAt = now
  curve.sourceMeta = {
    kind: 'remote-library',
    description: item.name,
    sourceCurveIds: [item.curve.id],
  }

  if (curve.kind === 'polyline') {
    const normalizedPoints = normalizePolylinePoints(curve.basePoints?.length ? curve.basePoints : curve.points ?? [], true)
    curve.basePoints = normalizedPoints.map(clonePoint)
    curve.points = normalizedPoints.map(clonePoint)
  }

  return curve
}

export function loadCurveLibrary(): CurveLibraryEntry[] {
  try {
    const raw = localStorage.getItem(CURVE_LIBRARY_STORAGE_KEY)
    if (!raw) return []

    const parsed = JSON.parse(raw) as CurveLibraryEntry[]
    if (!Array.isArray(parsed)) return []

    return parsed
      .map((entry): CurveLibraryEntry => ({
        ...entry,
        note: typeof entry.note === 'string' ? entry.note : '',
        submission:
          entry.submission?.status === 'submitted'
            ? {
                status: 'submitted',
                submittedAt: typeof entry.submission.submittedAt === 'string' ? entry.submission.submittedAt : undefined,
                submissionId: typeof entry.submission.submissionId === 'string' ? entry.submission.submissionId : undefined,
                authorName: typeof entry.submission.authorName === 'string' ? entry.submission.authorName : undefined,
                description: typeof entry.submission.description === 'string' ? entry.submission.description : undefined,
                submittedCurveHash:
                  typeof entry.submission.submittedCurveHash === 'string' ? entry.submission.submittedCurveHash : undefined,
              }
            : {
                status: 'not_submitted',
              },
        curve: cloneCurve(entry.curve),
      }))
      .filter((entry) => entry?.curve?.kind === 'bezier' || entry?.curve?.kind === 'polyline')
  } catch {
    return []
  }
}

export function saveCurveLibrary(entries: CurveLibraryEntry[]) {
  localStorage.setItem(CURVE_LIBRARY_STORAGE_KEY, JSON.stringify(entries))
}

export function loadCurveToolSession(): CurveToolSession | null {
  try {
    const raw = localStorage.getItem(CURVE_TOOL_SESSION_STORAGE_KEY)
    if (!raw) return null

    const parsed = JSON.parse(raw) as CurveToolSession
    if (!parsed || !Array.isArray(parsed.curves)) return null

    const curves = parsed.curves
      .map((curve) => cloneCurve(curve))
      .filter((curve) => curve?.kind === 'bezier' || curve?.kind === 'polyline')

    if (!curves.length) return null

    const selectedCurveId = curves.some((curve) => curve.id === parsed.selectedCurveId)
      ? parsed.selectedCurveId
      : curves[0].id

    return {
      curves,
      selectedCurveId,
    }
  } catch {
    return null
  }
}

export function saveCurveToolSession(session: CurveToolSession) {
  if (!session.curves.length) {
    localStorage.removeItem(CURVE_TOOL_SESSION_STORAGE_KEY)
    return
  }

  const payload: CurveToolSession = {
    curves: session.curves.map((curve) => cloneCurve(curve)),
    selectedCurveId: session.selectedCurveId,
  }
  localStorage.setItem(CURVE_TOOL_SESSION_STORAGE_KEY, JSON.stringify(payload))
}

export function sanitizeFilename(value: string) {
  return value
    .replace(/[<>:"/\\|?*\u0000-\u001F]/g, '_')
    .replace(/\s+/g, '_')
    .replace(/_+/g, '_')
    .replace(/^_+|_+$/g, '')
    .slice(0, 80) || 'curve'
}
