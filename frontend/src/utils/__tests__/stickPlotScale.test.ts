import test from 'node:test'
import assert from 'node:assert/strict'
import {
  applyPanDelta,
  applyResetOrToggleZoom,
  applyWheelZoom,
  computeStickAxisTicks,
  computeTickVisibilityAlpha,
  createStickViewportState,
  formatTickValue,
  stepViewportAnimation,
} from '../stickPlotScale.ts'

test('hides dynamic ticks at default/unzoomed views and fades smoothly above 1.02x', () => {
  for (const zoom of [0.5, 1.0, 1.02]) {
    assert.equal(computeTickVisibilityAlpha(zoom), 0)
    const layout = computeStickAxisTicks({
      canvasSize: 240,
      zoom,
      offsetX: 0,
      offsetY: 0,
    })
    assert.equal(layout.visibleAlpha, 0)
    assert.equal(layout.xTicks.length, 0)
    assert.equal(layout.yTicks.length, 0)
  }

  const partial = computeTickVisibilityAlpha(1.1)
  assert.ok(partial > 0 && partial < 1, `expected partial fade at 1.1x, got ${partial}`)

  const partialLayout = computeStickAxisTicks({
    canvasSize: 240,
    zoom: 1.1,
    offsetX: 0,
    offsetY: 0,
  })
  assert.ok(partialLayout.visibleAlpha > 0 && partialLayout.visibleAlpha < 1)
  assert.ok(partialLayout.xTicks.length >= 3)

  assert.equal(computeTickVisibilityAlpha(1.18), 1)
  assert.equal(computeTickVisibilityAlpha(10), 1)
})

test('centered zoomed views show exactly 3 symmetric core ticks on both X and Y', () => {
  const zooms = [1.2, 1.4, 1.7, 2, 3.5, 5, 10, 25, 50, 100, 500]
  const sizes = [240, 540]

  for (const canvasSize of sizes) {
    for (const zoom of zooms) {
      const layout = computeStickAxisTicks({
        canvasSize,
        zoom,
        offsetX: 0,
        offsetY: 0,
      })

      const coreX = layout.xTicks.filter((t) => t.inCore)
      const coreY = layout.yTicks.filter((t) => t.inCore)

      assert.equal(
        coreX.length,
        3,
        `expected 3 centered X core ticks at size=${canvasSize}, zoom=${zoom}, got ${coreX.length}`
      )
      assert.equal(
        coreY.length,
        3,
        `expected 3 centered Y core ticks at size=${canvasSize}, zoom=${zoom}, got ${coreY.length}`
      )

      assert.deepEqual(
        coreX.map((t) => t.label),
        [
          formatTickValue(-layout.step, layout.step),
          '0',
          formatTickValue(layout.step, layout.step),
        ]
      )
      assert.deepEqual(
        coreY.map((t) => t.label),
        [
          formatTickValue(-layout.step, layout.step),
          '0',
          formatTickValue(layout.step, layout.step),
        ]
      )
    }
  }
})

test('panned zoomed views always maintain 3 to 4 core ticks on both X and Y', () => {
  const zooms = [1.4, 2.3, 10, 75]
  const offsets = [-400, -173, -64, -17, 0, 23, 88, 215, 400]

  for (const canvasSize of [240, 540]) {
    for (const zoom of zooms) {
      for (const offsetX of offsets) {
        for (const offsetY of offsets) {
          const layout = computeStickAxisTicks({
            canvasSize,
            zoom,
            offsetX,
            offsetY,
          })

          const coreX = layout.xTicks.filter((t) => t.inCore)
          const coreY = layout.yTicks.filter((t) => t.inCore)

          assert.ok(
            coreX.length >= 3 && coreX.length <= 4,
            `X core ticks out of [3,4] at size=${canvasSize}, zoom=${zoom}, off=(${offsetX},${offsetY}): ${coreX.length}`
          )
          assert.ok(
            coreY.length >= 3 && coreY.length <= 4,
            `Y core ticks out of [3,4] at size=${canvasSize}, zoom=${zoom}, off=(${offsetX},${offsetY}): ${coreY.length}`
          )
        }
      }
    }
  }
})

test('preserves Y-axis up-positive polarity when centered and panned', () => {
  const centered = computeStickAxisTicks({
    canvasSize: 300,
    zoom: 2.0,
    offsetX: 0,
    offsetY: 0,
  })
  const halfY = 150
  const posTick = centered.yTicks.find((t) => t.value > 0)
  const negTick = centered.yTicks.find((t) => t.value < 0)
  assert.ok(posTick && negTick)
  assert.ok(posTick.pos < halfY, `positive Y tick should be above center: ${posTick.pos}`)
  assert.ok(negTick.pos > halfY, `negative Y tick should be below center: ${negTick.pos}`)

  // Panning canvas downward (offsetY > 0) reveals higher positive logical Y values
  const pannedDown = computeStickAxisTicks({
    canvasSize: 300,
    zoom: 2.0,
    offsetX: 0,
    offsetY: 220,
  })
  const coreYValues = pannedDown.yTicks.filter((t) => t.inCore).map((t) => t.value)
  assert.ok(coreYValues.every((v) => v > 0), `expected positive Y values when panned down, got ${coreYValues}`)
})

test('formats tick labels cleanly without -0 or floating point artifacts', () => {
  assert.equal(formatTickValue(-0, 0.2), '0')
  assert.equal(formatTickValue(-1e-12, 0.1), '0')
  assert.equal(formatTickValue(0.30000000000000004, 0.3), '0.3')
  assert.equal(formatTickValue(0.6000000000000001, 0.3), '0.6')
  assert.equal(formatTickValue(-0.25, 0.25), '-0.25')
  assert.equal(formatTickValue(0.005, 0.005), '0.005')
  assert.equal(formatTickValue(0.005, 0.0025), '0.005')
})

test('cursor-anchored wheel zoom animates smoothly while keeping cursor world point locked', () => {
  const canvasSize = 300
  const baseRadius = canvasSize / 2 - 8
  const half = canvasSize / 2
  const cursorX = 210
  const cursorY = 95

  const state = createStickViewportState()
  // Start slightly zoomed & panned
  state.zoom = 2.0
  state.targetZoom = 2.0
  state.offsetX = 25
  state.targetOffsetX = 25
  state.offsetY = -18
  state.targetOffsetY = -18

  const initialWorldX = (cursorX - (half + state.offsetX)) / (baseRadius * state.zoom)
  const initialWorldY = ((half + state.offsetY) - cursorY) / (baseRadius * state.zoom)

  applyWheelZoom(state, {
    deltaY: -120,
    cursorX,
    cursorY,
    canvasSize,
  })
  assert.equal(state.animating, true)
  assert.ok(state.targetZoom > 2.0)

  let frames = 0
  while (state.animating && frames < 120) {
    stepViewportAnimation(state, 16, canvasSize)
    frames++
    const currentWorldX = (cursorX - (half + state.offsetX)) / (baseRadius * state.zoom)
    const currentWorldY = ((half + state.offsetY) - cursorY) / (baseRadius * state.zoom)
    assert.ok(
      Math.abs(currentWorldX - initialWorldX) < 1e-6,
      `cursor world X drifted at frame ${frames}: ${currentWorldX} vs ${initialWorldX}`
    )
    assert.ok(
      Math.abs(currentWorldY - initialWorldY) < 1e-6,
      `cursor world Y drifted at frame ${frames}: ${currentWorldY} vs ${initialWorldY}`
    )
  }

  assert.equal(state.animating, false)
  assert.equal(state.zoom, state.targetZoom)
  assert.ok(frames > 1 && frames < 120)
})

test('toggle/reset zoom, pan delta, and reduced-motion immediate mode behave cleanly', () => {
  const canvasSize = 240
  const state = createStickViewportState()

  // 1x -> 10x smooth toggle
  applyResetOrToggleZoom(state)
  assert.equal(state.targetZoom, 10.0)
  assert.equal(state.animating, true)

  let guard = 0
  while (state.animating && guard < 120) {
    stepViewportAnimation(state, 16, canvasSize)
    guard++
  }
  assert.equal(state.zoom, 10.0)
  assert.equal(state.offsetX, 0)
  assert.equal(state.offsetY, 0)

  // Panning applies 1:1 immediately and cancels active animation
  applyResetOrToggleZoom(state) // starts animating back to 1.0
  assert.equal(state.animating, true)
  const frozenZoom = state.zoom
  applyPanDelta(state, 42, -19)
  assert.equal(state.animating, false)
  assert.equal(state.zoom, frozenZoom)
  assert.equal(state.targetZoom, frozenZoom)
  assert.equal(state.offsetX, 42)
  assert.equal(state.offsetY, -19)

  // Reset from panned/zoomed state back to 1x center
  applyResetOrToggleZoom(state)
  assert.equal(state.targetZoom, 1.0)
  assert.equal(state.targetOffsetX, 0)
  assert.equal(state.targetOffsetY, 0)

  // Immediate mode snaps synchronously without animation
  applyWheelZoom(state, {
    deltaY: -120,
    cursorX: 160,
    cursorY: 80,
    canvasSize,
    immediate: true,
  })
  assert.equal(state.animating, false)
  assert.equal(state.zoom, state.targetZoom)
  assert.equal(state.offsetX, state.targetOffsetX)

  applyResetOrToggleZoom(state, { immediate: true })
  assert.equal(state.animating, false)
  assert.equal(state.zoom, 1.0)
  assert.equal(state.offsetX, 0)
  assert.equal(state.offsetY, 0)
})
