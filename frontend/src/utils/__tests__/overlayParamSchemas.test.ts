import test from 'node:test'
import assert from 'node:assert/strict'

import {
  buildOverlayRouteWithParams,
  getDefaultOverlayParams,
  getOverlayParamSummaryTags,
  hasCustomOverlayParams,
  hasOverlayParams,
  parseOverlayParamsFromRoute,
} from '../overlayParamSchemas.ts'

test('hasOverlayParams reflects configurable vs static templates', () => {
  assert.equal(hasOverlayParams('gamepad'), true)
  assert.equal(hasOverlayParams('sticks'), true)
  assert.equal(hasOverlayParams('stick-wave'), true)
  assert.equal(hasOverlayParams('stick-step'), true)
  assert.equal(hasOverlayParams('stats'), true)
  assert.equal(hasOverlayParams('gyro'), true)
  assert.equal(hasOverlayParams('buttons'), true)

  assert.equal(hasOverlayParams('motion'), false)
})

test('gamepad layout parameter round-trips cleanly', () => {
  assert.deepEqual(parseOverlayParamsFromRoute('gamepad', '#gamepad-overlay'), { layout: 'auto' })
  assert.deepEqual(parseOverlayParamsFromRoute('gamepad', '#gamepad-overlay?layout=ds5'), { layout: 'ds5' })
  assert.equal(buildOverlayRouteWithParams('gamepad', { layout: 'auto' }), '#gamepad-overlay')
  assert.equal(buildOverlayRouteWithParams('gamepad', { layout: 'xbox-sym' }), '#gamepad-overlay?layout=xbox-sym')
})

test('sticks route round-trips stick mode, dot/trail size, colors, label, and transparent bg', () => {
  const defaults = getDefaultOverlayParams('sticks')
  assert.equal(buildOverlayRouteWithParams('sticks', defaults), '#overlay')

  const parsed = parseOverlayParamsFromRoute(
    'sticks',
    '#overlay?l&label=0&bg=0&dotSize=18&trailSize=10&dotColor=ff5500&dotGlow=00aaff&trailColor=22cc88',
  )
  assert.equal(parsed.stickMode, 'left')
  assert.equal(parsed.showLabel, false)
  assert.equal(parsed.transparentBg, true)
  assert.equal(parsed.dotSize, 18)
  assert.equal(parsed.trailSize, 10)
  assert.equal(parsed.dotColor, '#ff5500')
  assert.equal(parsed.dotGlow, '#00aaff')
  assert.equal(parsed.trailColor, '#22cc88')

  const rebuilt = buildOverlayRouteWithParams('sticks', parsed)
  assert.equal(
    rebuilt,
    '#overlay?l&label=0&bg=0&dotSize=18&trailSize=10&dotColor=ff5500&dotGlow=00aaff&trailColor=22cc88',
  )
  assert.deepEqual(parseOverlayParamsFromRoute('sticks', rebuilt), parsed)
})

test('stick-wave parses shorthand aliases and omits defaults on build', () => {
  const defaults = getDefaultOverlayParams('stick-wave')
  assert.equal(buildOverlayRouteWithParams('stick-wave', defaults), '#stick-wave-overlay')

  const parsed = parseOverlayParamsFromRoute(
    'stick-wave',
    'http://localhost:24560/#stick-wave-overlay?r&axis=x&w=6&range=0.5&hud=0&bg=0&lineWidth=4&xc=ff00aa&yc=00ff88',
  )
  assert.equal(parsed.stick, 'right')
  assert.equal(parsed.axes, 'x')
  assert.equal(parsed.window, 6)
  assert.equal(parsed.range, 0.5)
  assert.equal(parsed.showHud, false)
  assert.equal(parsed.transparentBg, true)
  assert.equal(parsed.lineWidth, 4)
  assert.equal(parsed.xColor, '#ff00aa')
  assert.equal(parsed.yColor, '#00ff88')

  const rebuilt = buildOverlayRouteWithParams('stick-wave', parsed)
  assert.equal(
    rebuilt,
    '#stick-wave-overlay?stick=right&axes=x&window=6&range=0.5&hud=0&bg=0&lineWidth=4&xColor=ff00aa&yColor=00ff88',
  )
  assert.deepEqual(parseOverlayParamsFromRoute('stick-wave', rebuilt), parsed)
})

test('stick-step parses shorthand rx/ly aliases and round-trips cleanly', () => {
  const defaults = getDefaultOverlayParams('stick-step')
  assert.equal(buildOverlayRouteWithParams('stick-step', defaults), '#stick-step-overlay')

  const parsed = parseOverlayParamsFromRoute(
    'stick-step',
    '#stick-step-overlay?rx&window=10&top=5&source=raw&decimals=2&bits=1&count=0&unique=1&bar=0&header=0&footer=1&hold=1&bg=0&gcd=1&merge=1&clip=1&dejitter=1',
  )
  assert.equal(parsed.stick, 'right')
  assert.equal(parsed.axis, 'x')
  assert.equal(parsed.window, 10)
  assert.equal(parsed.topCount, 5)
  assert.equal(parsed.source, 'raw')
  assert.equal(parsed.percentDecimals, 2)
  assert.equal(parsed.showBits, true)
  assert.equal(parsed.showCount, false)
  assert.equal(parsed.showUnique, true)
  assert.equal(parsed.showRibbon, false)
  assert.equal(parsed.showHeader, false)
  assert.equal(parsed.showFooter, true)
  assert.equal(parsed.holdLast, true)
  assert.equal(parsed.transparentBg, true)
  assert.equal(parsed.robustGcd, true)
  assert.equal(parsed.mergeAdjacent, true)
  assert.equal(parsed.filterBoundary, true)
  assert.equal(parsed.filterJitter, true)

  const rebuilt = buildOverlayRouteWithParams('stick-step', parsed)
  assert.deepEqual(parseOverlayParamsFromRoute('stick-step', rebuilt), parsed)
})

test('stats route round-trips device header, transparent bg, and metric colors', () => {
  const defaults = getDefaultOverlayParams('stats')
  assert.equal(buildOverlayRouteWithParams('stats', defaults), '#stats-overlay')

  const parsed = parseOverlayParamsFromRoute(
    'stats',
    '#stats-overlay?device=0&bg=0&pollingColor=00bbff&jitterColor=ffaa00&latencyColor=00ff88&uptimeColor=eeeeee',
  )
  assert.equal(parsed.showDevice, false)
  assert.equal(parsed.transparentBg, true)
  assert.equal(parsed.pollingColor, '#00bbff')
  assert.equal(parsed.jitterColor, '#ffaa00')
  assert.equal(parsed.latencyColor, '#00ff88')
  assert.equal(parsed.uptimeColor, '#eeeeee')

  const rebuilt = buildOverlayRouteWithParams('stats', parsed)
  assert.deepEqual(parseOverlayParamsFromRoute('stats', rebuilt), parsed)
})

test('gyro route round-trips statusOnly, transparent bg, and axis colors', () => {
  const defaults = getDefaultOverlayParams('gyro')
  assert.equal(buildOverlayRouteWithParams('gyro', defaults), '#gyro-overlay')

  const parsed = parseOverlayParamsFromRoute(
    'gyro',
    '#gyro-overlay?s&bg=0&xColor=ff3344&yColor=33ff66&zColor=3399ff',
  )
  assert.equal(parsed.statusOnly, true)
  assert.equal(parsed.transparentBg, true)
  assert.equal(parsed.xColor, '#ff3344')
  assert.equal(parsed.yColor, '#33ff66')
  assert.equal(parsed.zColor, '#3399ff')

  const rebuilt = buildOverlayRouteWithParams('gyro', parsed)
  assert.equal(rebuilt, '#gyro-overlay?s&bg=0&xColor=ff3344&yColor=33ff66&zColor=3399ff')
  assert.deepEqual(parseOverlayParamsFromRoute('gyro', rebuilt), parsed)
})

test('buttons route round-trips align, gap, and opacity', () => {
  const defaults = getDefaultOverlayParams('buttons')
  assert.equal(buildOverlayRouteWithParams('buttons', defaults), '#button-overlay')

  const parsed = parseOverlayParamsFromRoute('buttons', '#button-overlay?align=center&gap=20&opacity=0.8')
  assert.equal(parsed.align, 'center')
  assert.equal(parsed.gap, 20)
  assert.equal(parsed.opacity, 0.8)

  const rebuilt = buildOverlayRouteWithParams('buttons', parsed)
  assert.equal(rebuilt, '#button-overlay?align=center&gap=20&opacity=0.8')
  assert.deepEqual(parseOverlayParamsFromRoute('buttons', rebuilt), parsed)
})

test('hasCustomOverlayParams and getOverlayParamSummaryTags produce useful indicators', () => {
  const fakeT = (key: string) => key
  assert.equal(hasCustomOverlayParams('stick-wave', '#stick-wave-overlay'), false)
  assert.equal(hasCustomOverlayParams('stick-wave', '#stick-wave-overlay?stick=right'), true)

  assert.deepEqual(
    getOverlayParamSummaryTags('stick-wave', '#stick-wave-overlay?stick=right&axes=x&window=5&bg=0', fakeT),
    ['RS', 'X', '5s', 'overlay.params.transparent_bg_short'],
  )
  assert.deepEqual(
    getOverlayParamSummaryTags('stick-step', '#stick-step-overlay?stick=right&axis=y&top=4', fakeT),
    ['RS/Y', 'Top 4'],
  )
  assert.deepEqual(
    getOverlayParamSummaryTags('sticks', '#overlay?r&bg=0', fakeT),
    ['overlay.params.stick_right', 'overlay.params.transparent_bg_short'],
  )
  assert.deepEqual(
    getOverlayParamSummaryTags('gamepad', '#gamepad-overlay?layout=ds5', fakeT),
    ['DS5'],
  )
})
