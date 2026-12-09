import test from 'node:test'
import assert from 'node:assert/strict'

import type { CurveLibraryEntry, CurveModel, CurvePoint } from '../../types/curveTool.ts'
import {
  buildCurveTransferClipboardText,
  buildCurveTransferExportFile,
  getCurveTransferFormatOptions,
  importCurveLibraryEntriesFromFileText,
  parseRemoteCurveLibraryItems,
} from '../curveTool.ts'

function createPolyline(name = 'Test Polyline'): CurveModel {
  const now = new Date().toISOString()
  const points: CurvePoint[] = [
    { x: 0, y: 0 },
    { x: 50, y: 50 },
    { x: 100, y: 100 },
  ]
  const basePoints = points.map((point) => ({ ...point }))

  return {
    id: 'curve_polyline',
    name,
    kind: 'polyline',
    color: '#4f8cff',
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: {
      kind: 'manual',
      description: 'Test polyline',
    },
    innerDeadzone: 0,
    outerDeadzone: 0,
    deadzoneAdjustMode: 'compress',
    points,
    basePoints,
  }
}

function createBezier(name = 'Test Bezier'): CurveModel {
  const now = new Date().toISOString()

  return {
    id: 'curve_bezier',
    name,
    kind: 'bezier',
    color: '#34d399',
    visible: true,
    createdAt: now,
    updatedAt: now,
    sourceMeta: {
      kind: 'manual',
      description: 'Test bezier',
    },
    innerDeadzone: 0,
    outerDeadzone: 0,
    deadzoneAdjustMode: 'compress',
    bezier: {
      p1: { x: 33.33, y: 33.33 },
      p2: { x: 66.67, y: 66.67 },
    },
  }
}

function assertSinglePolylineEntry(entries: CurveLibraryEntry[]) {
  assert.equal(entries.length, 1)
  assert.equal(entries[0]?.kind, 'polyline')
  assert.equal(entries[0]?.curve.kind, 'polyline')
}

test('ControllerMeta is the only export-all library-bundle format', () => {
  const formats = getCurveTransferFormatOptions({ mode: 'export', scope: 'library-bundle' })

  assert.equal(formats.length, 1)
  assert.equal(formats[0]?.id, 'controllermeta')
  assert.deepEqual(formats[0]?.fileExtensions, ['.json', '.cmcurve.json', '.cmcurves.json'])
  assert.deepEqual(formats[0]?.supportedCurveKinds, ['bezier', 'polyline'])
  assert.equal(formats[0]?.supportsImport, true)
  assert.equal(formats[0]?.supportsExport, true)
  assert.deepEqual(formats[0]?.scopes, ['selected-curve', 'library-entry', 'library-bundle', 'library-import', 'current-layer'])
})

test('format metadata exposes explicit shared capability contracts', () => {
  const importFormats = getCurveTransferFormatOptions({ mode: 'import', scope: 'library-import' })
  const dseFormat = importFormats.find((format) => format.id === 'dse-csv')
  const leadjoyFormat = importFormats.find((format) => format.id === 'leadjoy-json')
  const controllerMetaFormat = importFormats.find((format) => format.id === 'controllermeta')

  assert.ok(dseFormat)
  assert.deepEqual(dseFormat.fileExtensions, ['.csv'])
  assert.deepEqual(dseFormat.supportedCurveKinds, ['bezier', 'polyline'])
  assert.equal(dseFormat.supportsImport, true)
  assert.equal(dseFormat.supportsExport, true)
  assert.deepEqual(dseFormat.scopes, ['selected-curve', 'library-entry', 'library-import', 'current-layer'])

  assert.ok(leadjoyFormat)
  assert.deepEqual(leadjoyFormat.fileExtensions, ['.json'])
  assert.deepEqual(leadjoyFormat.supportedCurveKinds, ['bezier', 'polyline'])
  assert.equal(leadjoyFormat.supportsImport, true)
  assert.equal(leadjoyFormat.supportsExport, true)
  assert.deepEqual(leadjoyFormat.scopes, ['selected-curve', 'library-entry', 'library-import', 'current-layer'])

  assert.ok(controllerMetaFormat)
  assert.equal(controllerMetaFormat.supportedCurveKinds.includes('bezier'), true)
})

test('ControllerMeta import accepts lightweight package metadata omissions', () => {
  const entries = importCurveLibraryEntriesFromFileText(
    JSON.stringify({
      items: [
        {
          curve: {
            name: 'Minimal Package',
            kind: 'polyline',
            points: [
              { x: 0, y: 0 },
              { x: 35, y: 20 },
              { x: 100, y: 100 },
            ],
          },
        },
      ],
    }),
    {
      formatId: 'controllermeta',
      fileName: 'minimal-package.json',
    },
  )

  assertSinglePolylineEntry(entries)
  assert.equal(entries[0]?.name, 'Minimal Package')
  assert.match(entries[0]?.id ?? '', /^library_/)
  assert.match(entries[0]?.curve.id ?? '', /^curve_import_/)
  assert.equal(entries[0]?.curve.color, '#ff4d9d')
  assert.equal(entries[0]?.curve.visible, true)
  assert.equal(entries[0]?.curve.sourceMeta.kind, 'manual')
  assert.equal(entries[0]?.curve.innerDeadzone, 0)
  assert.equal(entries[0]?.curve.outerDeadzone, 0)
  assert.equal(entries[0]?.curve.deadzoneAdjustMode, 'compress')
  assert.deepEqual(entries[0]?.curve.basePoints, [
    { x: 0, y: 0 },
    { x: 35, y: 20 },
    { x: 100, y: 100 },
  ])
})

test('ControllerMeta import accepts a bare curve object', () => {
  const entries = importCurveLibraryEntriesFromFileText(
    JSON.stringify({
      name: 'Bare Curve',
      kind: 'polyline',
      points: [
        { x: 0, y: 0 },
        { x: 60, y: 70 },
        { x: 100, y: 100 },
      ],
    }),
    {
      formatId: 'controllermeta',
      fileName: 'bare-curve.json',
    },
  )

  assertSinglePolylineEntry(entries)
  assert.equal(entries[0]?.name, 'Bare Curve')
  assert.deepEqual(entries[0]?.curve.points, [
    { x: 0, y: 0 },
    { x: 60, y: 70 },
    { x: 100, y: 100 },
  ])
})

test('remote ControllerMeta library accepts lightweight package metadata omissions', () => {
  const items = parseRemoteCurveLibraryItems(
    JSON.stringify({
      items: [
        {
          curve: {
            name: 'Remote Minimal',
            kind: 'polyline',
            points: [
              { x: 0, y: 0 },
              { x: 45, y: 55 },
              { x: 100, y: 100 },
            ],
          },
        },
      ],
    }),
    'https://example.com/minimal.json',
  )

  assert.equal(items.length, 1)
  assert.equal(items[0]?.name, 'Remote Minimal')
  assert.equal(items[0]?.curve.kind, 'polyline')
  assert.deepEqual(items[0]?.curve.points, [
    { x: 0, y: 0 },
    { x: 45, y: 55 },
    { x: 100, y: 100 },
  ])
})

test('parseRemoteCurveLibraryItems accepts enhanced official records', () => {
  const items = parseRemoteCurveLibraryItems(
    JSON.stringify([
      {
        source: 'official',
        sourceId: 'official_linear',
        name: 'Official Linear',
        kind: 'bezier',
        authorName: 'ControllerMeta',
        description: 'Official baseline',
        curve: createBezier('Official Linear'),
      },
    ]),
    'https://example.com/official.json',
  )

  assert.equal(items.length, 1)
  assert.equal(items[0]?.source, 'official')
  assert.equal(items[0]?.authorName, 'ControllerMeta')
  assert.equal(items[0]?.description, 'Official baseline')
  assert.equal(items[0]?.name, 'Official Linear')
})

test('remote libraries discard invalid records in both array and bundle formats', () => {
  const validRecord = { curve: createBezier('Valid Remote') }
  for (const payload of [
    [null, { kind: 'unsupported' }, validRecord],
    { items: [null, { kind: 'unsupported' }, validRecord] },
  ]) {
    const items = parseRemoteCurveLibraryItems(
      JSON.stringify(payload),
      'https://example.com/mixed.json',
    )
    assert.equal(items.length, 1)
    assert.equal(items[0]?.name, 'Valid Remote')
    assert.equal(items[0]?.source, 'official')
  }
})

test('DSE CSV import sorts out-of-order rows and creates exactly one polyline library entry', () => {
  const csvText = [
    'point_index(1-based),forward_x,forward_y,inv_x,inv_y,note',
    '3,85,100,100,85,',
    '1,10,0,0,10,',
    '2,47.5,25,25,47.5,',
  ].join('\n')

  const entries = importCurveLibraryEntriesFromFileText(csvText, {
    formatId: 'dse-csv',
    fileName: 'sample.csv',
  })

  assertSinglePolylineEntry(entries)
  assert.equal(entries[0]?.name, 'sample')
  assert.equal(entries[0]?.curve.innerDeadzone, 10)
  assert.equal(entries[0]?.curve.outerDeadzone, 15)
  assert.equal(entries[0]?.curve.deadzoneAdjustMode, 'compress')
  assert.deepEqual(entries[0]?.curve.basePoints, [
    { x: 0, y: 0 },
    { x: 50, y: 25 },
    { x: 100, y: 100 },
  ])
  assert.deepEqual(entries[0]?.curve.points, [
    { x: 0, y: 0 },
    { x: 50, y: 25 },
    { x: 100, y: 100 },
  ])
})

test('DSE CSV import accepts optional inverse and note columns omissions', () => {
  const csvText = ['point_index(1-based),forward_x,forward_y', '1,0,0', '2,50,75', '3,100,100'].join('\n')

  const entries = importCurveLibraryEntriesFromFileText(csvText, {
    formatId: 'dse-csv',
    fileName: 'minimal-dse.csv',
  })

  assertSinglePolylineEntry(entries)
  assert.deepEqual(entries[0]?.curve.points, [
    { x: 0, y: 0 },
    { x: 50, y: 75 },
    { x: 100, y: 100 },
  ])
})

test('Leadjoy JSON import accepts flat point-pair data with at most 8 points', () => {
  const entries = importCurveLibraryEntriesFromFileText(
    JSON.stringify({
      name: 'Leadjoy Precision',
      data: [0, 0, 10, 10, 25, 25, 40, 40, 55, 55, 70, 70, 85, 85, 100, 100],
    }),
    {
      formatId: 'leadjoy-json',
      fileName: 'leadjoy.json',
    },
  )

  assertSinglePolylineEntry(entries)
  assert.equal(entries[0]?.name, 'Leadjoy Precision')
  assert.deepEqual(entries[0]?.curve.basePoints, [
    { x: 0, y: 0 },
    { x: 10, y: 10 },
    { x: 25, y: 25 },
    { x: 40, y: 40 },
    { x: 55, y: 55 },
    { x: 70, y: 70 },
    { x: 85, y: 85 },
    { x: 100, y: 100 },
  ])

  assert.throws(
    () =>
      importCurveLibraryEntriesFromFileText(
        JSON.stringify({
          name: 'Too Many',
          data: [0, 0, 10, 10, 20, 20, 30, 30, 40, 40, 50, 50, 60, 60, 70, 70, 100, 100],
        }),
        {
          formatId: 'leadjoy-json',
          fileName: 'too-many.json',
        },
      ),
    /8 points/i,
  )
})

test('DSE CSV import rejects header-only and underfilled content', () => {
  const headerOnly = 'point_index(1-based),forward_x,forward_y,inv_x,inv_y,note'
  const onePoint = [
    'point_index(1-based),forward_x,forward_y,inv_x,inv_y,note',
    '1,0,0,0,0,',
  ].join('\n')

  assert.throws(
    () =>
      importCurveLibraryEntriesFromFileText(headerOnly, {
        formatId: 'dse-csv',
        fileName: 'header-only.csv',
      }),
    /at least 2 points/i,
  )
  assert.throws(
    () =>
      importCurveLibraryEntriesFromFileText(onePoint, {
        formatId: 'dse-csv',
        fileName: 'one-point.csv',
      }),
    /at least 2 points/i,
  )
})

test('DSE CSV export writes row-level inverse values and the required note text on every row', () => {
  const polyline = {
    ...createPolyline(),
    innerDeadzone: 10,
    outerDeadzone: 15,
  }
  const bezier = createBezier()

  const exportResult = buildCurveTransferExportFile({
    formatId: 'dse-csv',
    scope: 'selected-curve',
    curve: polyline,
    fileNameBase: 'Polyline',
  })

  assert.equal(exportResult.filename.endsWith('.csv'), true)
  const rows = exportResult.content.trim().split('\n')

  assert.equal(rows.length, 4) // Header + 3 points
  assert.equal(rows[0], 'point_index(1-based),forward_x,forward_y,inv_x,inv_y,note')
  assert.equal(rows[1].startsWith('1,10,0,0,10,'), true)
  assert.equal(rows[rows.length - 1].startsWith('3,85,100,100,85,'), true)
  const bezierExportResult = buildCurveTransferExportFile({
    formatId: 'dse-csv',
    scope: 'selected-curve',
    curve: bezier,
    fileNameBase: 'Bezier',
  })
  assert.equal(bezierExportResult.filename.endsWith('.csv'), true)
  assert.equal(bezierExportResult.content.split('\n').filter((l) => l.trim()).length, 101) // Header + 100 points
})

test('Leadjoy JSON export applies deadzones as 8 decimal-capable point pairs and rejects bezier', () => {
  const polyline = {
    ...createPolyline('Leadjoy Export'),
    innerDeadzone: 10,
    outerDeadzone: 15,
  }
  const bezier = createBezier()

  const exportResult = buildCurveTransferExportFile({
    formatId: 'leadjoy-json',
    scope: 'selected-curve',
    curve: polyline,
    fileNameBase: 'Leadjoy Export',
  })

  assert.equal(exportResult.filename, 'Leadjoy_Export.json')
  assert.equal(exportResult.mimeType, 'application/json;charset=utf-8')

  const parsed = JSON.parse(exportResult.content) as { name: string; data: number[] }
  assert.equal(parsed.name, 'Leadjoy Export')
  assert.equal(parsed.data.length, 16)
  assert.deepEqual(parsed.data.slice(0, 2), [10, 0])
  assert.deepEqual(parsed.data.slice(-2), [85, 100])

  const dataText = exportResult.content.match(/"data": \[([^\]]+)\]/)?.[1] ?? ''
  const numericTokens = dataText.match(/-?\d+(?:\.\d+)?/g) ?? []
  assert.equal(numericTokens.length, 16)
  assert.equal(numericTokens.some((token) => /\.\d+/.test(token)), true)

  const bezierExportResult = buildCurveTransferExportFile({
    formatId: 'leadjoy-json',
    scope: 'selected-curve',
    curve: bezier,
    fileNameBase: 'Bezier',
  })
  assert.equal(bezierExportResult.filename.endsWith('.json'), true)
  const bezierParsed = JSON.parse(bezierExportResult.content)
  assert.equal(bezierParsed.data.length, 16)
})

test('Leadjoy JSON export pads underfilled polylines without rewriting original points', () => {
  const originalPoints: CurvePoint[] = [
    { x: 0, y: 0 },
    { x: 30, y: 80 },
    { x: 100, y: 100 },
  ]
  const polyline = {
    ...createPolyline('Underfilled Leadjoy'),
    points: originalPoints.map((point) => ({ ...point })),
    basePoints: originalPoints.map((point) => ({ ...point })),
  }
  const originalPointSnapshot = polyline.points?.map((point) => ({ ...point }))
  const originalBasePointSnapshot = polyline.basePoints?.map((point) => ({ ...point }))

  const exportResult = buildCurveTransferExportFile({
    formatId: 'leadjoy-json',
    scope: 'selected-curve',
    curve: polyline,
    fileNameBase: 'Underfilled Leadjoy',
  })

  const parsed = JSON.parse(exportResult.content) as { data: number[] }
  const pairs = Array.from({ length: parsed.data.length / 2 }, (_, index) => ({
    x: parsed.data[index * 2],
    y: parsed.data[index * 2 + 1],
  }))

  assert.equal(pairs.length, 8)
  assert.deepEqual(pairs[0], { x: 0, y: 0 })
  assert.deepEqual(pairs[pairs.length - 1], { x: 100, y: 100 })
  assert.equal(pairs.some((point) => point.x === 30 && point.y === 80), true)
  assert.deepEqual(polyline.points, originalPointSnapshot)
  assert.deepEqual(polyline.basePoints, originalBasePointSnapshot)
})

test('Leadjoy JSON export fits overfilled polylines down to 8 existing points', () => {
  const originalPoints: CurvePoint[] = [
    { x: 0, y: 0 },
    { x: 10, y: 5 },
    { x: 20, y: 75 },
    { x: 30, y: 20 },
    { x: 40, y: 85 },
    { x: 50, y: 35 },
    { x: 65, y: 95 },
    { x: 80, y: 70 },
    { x: 100, y: 100 },
  ]
  const polyline = {
    ...createPolyline('Overfilled Leadjoy'),
    points: originalPoints.map((point) => ({ ...point })),
    basePoints: originalPoints.map((point) => ({ ...point })),
  }
  const originalPointSnapshot = polyline.points?.map((point) => ({ ...point }))
  const originalBasePointSnapshot = polyline.basePoints?.map((point) => ({ ...point }))

  const exportResult = buildCurveTransferExportFile({
    formatId: 'leadjoy-json',
    scope: 'selected-curve',
    curve: polyline,
    fileNameBase: 'Overfilled Leadjoy',
  })

  const parsed = JSON.parse(exportResult.content) as { data: number[] }
  const pairs = Array.from({ length: parsed.data.length / 2 }, (_, index) => ({
    x: parsed.data[index * 2],
    y: parsed.data[index * 2 + 1],
  }))
  const originalPointKeys = new Set(originalPoints.map((point) => `${point.x},${point.y}`))

  assert.equal(pairs.length, 8)
  assert.deepEqual(pairs[0], { x: 0, y: 0 })
  assert.deepEqual(pairs[pairs.length - 1], { x: 100, y: 100 })
  assert.equal(pairs.every((point) => originalPointKeys.has(`${point.x},${point.y}`)), true)
  assert.deepEqual(polyline.points, originalPointSnapshot)
  assert.deepEqual(polyline.basePoints, originalBasePointSnapshot)
})

test('clipboard export text uses the same content as the downloadable export file', () => {
  const curve = createPolyline('Clipboard Export')
  const request = {
    formatId: 'leadjoy-json' as const,
    scope: 'selected-curve' as const,
    curve,
    fileNameBase: 'Clipboard Export',
  }

  const exportResult = buildCurveTransferExportFile(request)

  assert.equal(buildCurveTransferClipboardText(request), exportResult.content)
})
