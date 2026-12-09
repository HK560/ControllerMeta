import test from 'node:test'
import assert from 'node:assert/strict'
import {
  applyResolutionPan,
  applyResolutionResetView,
  applyResolutionWheelX,
  applyResolutionWheelY,
  computeResolutionAxisTicks,
  computeResolutionAxisZones,
  createResolutionViewportState,
  formatAmplitudeTick,
  formatTimeTick,
  getResolutionVerticalMetrics,
  stepResolutionViewport,
} from '../resolutionPlotScale.ts'

test('default 1.0x / 1.0x view produces clean ordered X(s) and Y(amp) ticks across sizes', () => {
  for (const [cssWidth, cssHeight] of [
    [900, 480],
    [480, 280],
  ]) {
    const layout = computeResolutionAxisTicks({
      cssWidth,
      cssHeight,
      timeWindow: 5000,
      zoomX: 1.0,
      zoomY: 1.0,
      scrollX: 5000,
      offsetY: 0,
    })

    assert.equal(layout.useSeconds, true)
    assert.ok(layout.xTicks.length >= 3)
    assert.ok(layout.yTicks.length >= 3)

    // X ticks strictly left-to-right (pos ascending, value ascending)
    for (let i = 1; i < layout.xTicks.length; i++) {
      assert.ok(layout.xTicks[i].pos > layout.xTicks[i - 1].pos)
      assert.ok(layout.xTicks[i].value > layout.xTicks[i - 1].value)
      assert.match(layout.xTicks[i].label, /s$/)
    }

    // Y ticks strictly top-to-bottom (pos ascending, value descending)
    for (let i = 1; i < layout.yTicks.length; i++) {
      assert.ok(layout.yTicks[i].pos > layout.yTicks[i - 1].pos)
      assert.ok(layout.yTicks[i].value < layout.yTicks[i - 1].value)
    }

    const coreY = layout.yTicks.filter((t) => t.inCore)
    assert.ok(coreY.some((t) => t.isZero && t.label === '0'))
  }
})

test('amplitude zoom and vertical pan sweeps maintain clean core Y tick density and formatting', () => {
  const zoomsY = [0.5, 1, 2, 10, 100, 1000, 2000]
  const offsetsY = [-0.8, -0.35, 0, 0.27, 0.8]

  for (const [cssWidth, cssHeight] of [
    [900, 480],
    [480, 280],
  ]) {
    const zones = computeResolutionAxisZones(cssWidth, cssHeight)
    const yMinTicks = Math.max(3, Math.min(5, Math.floor(zones.yCoreSpanPx / 105)))

    for (const zoomY of zoomsY) {
      for (const offsetY of offsetsY) {
        const layout = computeResolutionAxisTicks({
          cssWidth,
          cssHeight,
          timeWindow: 5000,
          zoomX: 1.0,
          zoomY,
          scrollX: 5000,
          offsetY,
        })

        const coreY = layout.yTicks.filter((t) => t.inCore)
        assert.ok(
          coreY.length >= 3 && coreY.length <= yMinTicks + 2,
          `Y core ticks ${coreY.length} out of [3, ${yMinTicks + 2}] at ${cssWidth}x${cssHeight}, zoomY=${zoomY}, offsetY=${offsetY}`
        )
        for (const tick of layout.yTicks) {
          assert.notEqual(tick.label, '-0')
        }
      }
    }
  }

  assert.equal(formatAmplitudeTick(-1e-10, 0.001), '0')
  assert.equal(formatAmplitudeTick(0.000125, 0.000125), '0.000125')
  assert.equal(formatTimeTick(0, 10, false), '0ms')
  assert.equal(formatTimeTick(0, 1000, true), '0s')
})

test('time zoom and scroll sweeps maintain at least 3 core X ticks with consistent units', () => {
  const zoomsX = [0.2, 1, 2, 10, 50, 200, 1000]
  const scrollsX = [0, 2500, 12540]

  for (const [cssWidth, cssHeight] of [
    [900, 480],
    [480, 280],
  ]) {
    for (const zoomX of zoomsX) {
      for (const scrollX of scrollsX) {
        const layout = computeResolutionAxisTicks({
          cssWidth,
          cssHeight,
          timeWindow: 5000,
          zoomX,
          zoomY: 1.0,
          scrollX,
          offsetY: 0,
        })

        const coreX = layout.xTicks.filter((t) => t.inCore)
        assert.ok(
          coreX.length >= 3,
          `X core ticks < 3 (${coreX.length}) at ${cssWidth}x${cssHeight}, zoomX=${zoomX}, scrollX=${scrollX}`
        )

        const expectedUnitSuffix = layout.useSeconds ? /s$/ : /ms$/
        for (const tick of layout.xTicks) {
          assert.match(tick.label, expectedUnitSuffix)
          assert.notEqual(tick.label, '-0s')
          assert.notEqual(tick.label, '-0ms')
        }
      }
    }
  }
})

test('cursor-anchored X and Y wheel zooms animate smoothly without cursor drift', () => {
  const cssWidth = 900
  const cssHeight = 480
  const timeWindow = 5000
  const cursorX = 320
  const cursorY = 140

  const state = createResolutionViewportState()
  state.zoomX = 2.0
  state.targetZoomX = 2.0
  state.scrollX = 6500
  state.targetScrollX = 6500
  state.zoomY = 4.0
  state.targetZoomY = 4.0
  state.offsetY = 0.25
  state.targetOffsetY = 0.25

  const ratioX = 1 - cursorX / cssWidth
  const initialAnchorTime = state.scrollX - ratioX * (timeWindow / state.zoomX)

  const initialMetrics = getResolutionVerticalMetrics(cssHeight, state.zoomY, state.offsetY, 1)
  const initialAnchorVal = state.offsetY + (initialMetrics.midY - cursorY) / initialMetrics.scaleY

  applyResolutionWheelX(state, {
    deltaY: -120,
    cursorX,
    cssWidth,
    timeWindow,
  })
  applyResolutionWheelY(state, {
    deltaY: -120,
    cursorY,
    cssHeight,
  })

  assert.equal(state.animating, true)

  let frames = 0
  while (state.animating && frames < 120) {
    stepResolutionViewport(state, {
      dtMs: 16,
      cssWidth,
      cssHeight,
      timeWindow,
      autoFollow: false,
      sessionTimeMs: 7000,
    })
    frames++

    const currentAnchorTime = state.scrollX - ratioX * (timeWindow / state.zoomX)
    assert.ok(
      Math.abs(currentAnchorTime - initialAnchorTime) < 1e-6,
      `cursor time drifted at frame ${frames}: ${currentAnchorTime} vs ${initialAnchorTime}`
    )

    const metrics = getResolutionVerticalMetrics(cssHeight, state.zoomY, state.offsetY, 1)
    const currentAnchorVal = state.offsetY + (metrics.midY - cursorY) / metrics.scaleY
    assert.ok(
      Math.abs(currentAnchorVal - initialAnchorVal) < 1e-6,
      `cursor amplitude drifted at frame ${frames}: ${currentAnchorVal} vs ${initialAnchorVal}`
    )
  }

  assert.equal(state.animating, false)
  assert.equal(state.zoomX, state.targetZoomX)
  assert.equal(state.zoomY, state.targetZoomY)
  assert.ok(frames > 1 && frames < 120)
})

test('pan delta, live autoFollow, and resetView (animated & immediate) work together cleanly', () => {
  const cssWidth = 900
  const cssHeight = 480
  const timeWindow = 5000
  const state = createResolutionViewportState()

  // Start animated Y zoom while live recording with autoFollow = true
  applyResolutionWheelY(state, {
    deltaY: -120,
    cursorY: 200,
    cssHeight,
  })
  assert.equal(state.animating, true)

  stepResolutionViewport(state, {
    dtMs: 16,
    cssWidth,
    cssHeight,
    timeWindow,
    autoFollow: true,
    sessionTimeMs: 3456,
  })
  assert.equal(state.scrollX, 3456)
  assert.equal(state.targetScrollX, 3456)

  // Panning cancels animation immediately and moves 1:1
  const frozenZoomY = state.zoomY
  const prevScrollX = state.scrollX
  const prevOffsetY = state.offsetY
  applyResolutionPan(state, {
    dxCss: 90,
    dyCss: 44,
    cssWidth,
    cssHeight,
    timeWindow,
  })
  assert.equal(state.animating, false)
  assert.equal(state.zoomY, frozenZoomY)
  assert.ok(state.scrollX < prevScrollX)
  assert.ok(state.offsetY > prevOffsetY)

  // Smooth reset view
  applyResolutionResetView(state, { sessionTimeMs: 4000 })
  assert.equal(state.animating, true)
  assert.equal(state.targetZoomX, 1.0)
  assert.equal(state.targetZoomY, 1.0)
  assert.equal(state.targetOffsetY, 0)
  assert.equal(state.targetScrollX, 4000)

  let frames = 0
  while (state.animating && frames < 120) {
    stepResolutionViewport(state, {
      dtMs: 16,
      cssWidth,
      cssHeight,
      timeWindow,
      autoFollow: true,
      sessionTimeMs: 4100 + frames * 16,
    })
    frames++
  }
  assert.equal(state.animating, false)
  assert.equal(state.zoomX, 1.0)
  assert.equal(state.zoomY, 1.0)
  assert.equal(state.offsetY, 0)

  // Immediate reset
  applyResolutionWheelX(state, {
    deltaY: -120,
    cursorX: 450,
    cssWidth,
    timeWindow,
    immediate: true,
  })
  assert.equal(state.animating, false)
  assert.ok(state.zoomX > 1.0)

  applyResolutionResetView(state, { sessionTimeMs: 5000, immediate: true })
  assert.equal(state.animating, false)
  assert.equal(state.zoomX, 1.0)
  assert.equal(state.zoomY, 1.0)
  assert.equal(state.offsetY, 0)
  assert.equal(state.scrollX, 5000)
})
