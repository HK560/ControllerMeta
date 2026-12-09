import test from 'node:test'
import assert from 'node:assert/strict'

import { resolveOverlayRuntimeContext } from '../overlayContext.ts'

test('treats browser hash overlays as overlay clients', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/#overlay',
    hasWebView2: false,
    inIframe: false,
  })

  assert.equal(context.isOverlayServerClient, true)
  assert.equal(context.isOverlayMode, true)
  assert.equal(context.isGamepadOverlayMode, false)
})

test('treats desktop overlay webview with explicit marker as overlay client', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/?desktop-overlay=1&overlay-id=desktop_overlay_2#gamepad-overlay',
    hasWebView2: true,
    inIframe: false,
  })

  assert.equal(context.isDesktopOverlayHost, true)
  assert.equal(context.desktopOverlayId, 'desktop_overlay_2')
  assert.equal(context.isOverlayServerClient, true)
  assert.equal(context.isOverlayMode, false)
  assert.equal(context.isGamepadOverlayMode, true)
})

test('keeps the main app webview out of overlay mode', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'https://app.assets/index.html',
    hasWebView2: true,
    inIframe: false,
  })

  assert.equal(context.isDesktopOverlayHost, false)
  assert.equal(context.desktopOverlayId, '')
  assert.equal(context.isOverlayServerClient, false)
  assert.equal(context.isOverlayMode, false)
  assert.equal(context.isGamepadOverlayMode, false)
  assert.equal(context.isMotionOverlayMode, false)
})

test('does not mark browser obs overlay pages as desktop overlay hosts', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/#overlay',
    hasWebView2: false,
    inIframe: false,
  })

  assert.equal(context.isDesktopOverlayHost, false)
  assert.equal(context.desktopOverlayId, '')
  assert.equal(context.isOverlayMode, true)
})

test('treats browser stats overlay pages as overlay clients', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/#stats-overlay',
    hasWebView2: false,
    inIframe: false,
  })

  assert.equal(context.isOverlayServerClient, true)
  assert.equal(context.isStatsOverlayMode, true)
  assert.equal(context.isOverlayMode, false)
  assert.equal(context.isGamepadOverlayMode, false)
  assert.equal(context.isMotionOverlayMode, false)
})

test('treats desktop overlay stats pages as overlay clients', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/?desktop-overlay=1&overlay-id=desktop_overlay_9#stats-overlay',
    hasWebView2: true,
    inIframe: false,
  })

  assert.equal(context.isDesktopOverlayHost, true)
  assert.equal(context.desktopOverlayId, 'desktop_overlay_9')
  assert.equal(context.isStatsOverlayMode, true)
})

test('treats browser gyro overlay pages as overlay clients', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/#gyro-overlay',
    hasWebView2: false,
    inIframe: false,
  })

  assert.equal(context.isOverlayServerClient, true)
  assert.equal(context.isGyroOverlayMode, true)
  assert.equal(context.isOverlayMode, false)
  assert.equal(context.isGamepadOverlayMode, false)
  assert.equal(context.isMotionOverlayMode, false)
  assert.equal(context.isStatsOverlayMode, false)
})

test('treats desktop overlay gyro pages as overlay clients', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/?desktop-overlay=1&overlay-id=desktop_overlay_13#gyro-overlay',
    hasWebView2: true,
    inIframe: false,
  })

  assert.equal(context.isDesktopOverlayHost, true)
  assert.equal(context.desktopOverlayId, 'desktop_overlay_13')
  assert.equal(context.isGyroOverlayMode, true)
})

test('treats browser stick wave overlay pages as overlay clients without colliding with #overlay', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/#stick-wave-overlay?r&window=4',
    hasWebView2: false,
    inIframe: false,
  })

  assert.equal(context.isOverlayServerClient, true)
  assert.equal(context.isStickWaveOverlayMode, true)
  assert.equal(context.isStickStepOverlayMode, false)
  assert.equal(context.isOverlayMode, false)
  assert.equal(context.isGyroOverlayMode, false)
})

test('treats browser stick step overlay pages as overlay clients without colliding with #overlay or #stick-wave-overlay', () => {
  const context = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/#stick-step-overlay?rx&window=5&top=3',
    hasWebView2: false,
    inIframe: false,
  })

  assert.equal(context.isOverlayServerClient, true)
  assert.equal(context.isStickStepOverlayMode, true)
  assert.equal(context.isStickWaveOverlayMode, false)
  assert.equal(context.isOverlayMode, false)
})

test('parses initial desktop overlay edit mode flag only for desktop overlay host', () => {
  const editingContext = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/?desktop-overlay=1&overlay-id=desktop_overlay_5&edit-mode=1#stick-step-overlay',
    hasWebView2: true,
    inIframe: false,
  })

  assert.equal(editingContext.isDesktopOverlayHost, true)
  assert.equal(editingContext.initialDesktopOverlayEditMode, true)

  const lockedContext = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/?desktop-overlay=1&overlay-id=desktop_overlay_5#stick-step-overlay',
    hasWebView2: true,
    inIframe: false,
  })

  assert.equal(lockedContext.initialDesktopOverlayEditMode, false)

  const browserContext = resolveOverlayRuntimeContext({
    href: 'http://localhost:24560/?edit-mode=1#stick-step-overlay',
    hasWebView2: false,
    inIframe: false,
  })

  assert.equal(browserContext.initialDesktopOverlayEditMode, false)
})
