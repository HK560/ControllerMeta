import assert from 'node:assert/strict'
import test from 'node:test'

test('overlay operations work with missing, partial, and complete WebView2 hosts', async (t) => {
  const originalWindow = Object.getOwnPropertyDescriptor(globalThis, 'window')
  const originalStorage = Object.getOwnPropertyDescriptor(globalThis, 'localStorage')
  t.after(() => {
    if (originalWindow) Object.defineProperty(globalThis, 'window', originalWindow)
    else Reflect.deleteProperty(globalThis, 'window')
    if (originalStorage) Object.defineProperty(globalThis, 'localStorage', originalStorage)
    else Reflect.deleteProperty(globalThis, 'localStorage')
  })

  const messages: unknown[] = []
  const listeners: Array<(event: { data: unknown }) => void> = []
  const webview = {
    postMessage: (message: string) => messages.push(JSON.parse(message)),
    addEventListener(type: string, listener: (event: { data: unknown }) => void) {
      assert.equal(type, 'message')
      listeners.push(listener)
    },
  }

  for (const [index, host] of [{}, { chrome: {} }, { chrome: { webview } }].entries()) {
    const storage = new Map<string, string>([['overlay-enabled', 'true']])
    Object.defineProperty(globalThis, 'window', { value: host, configurable: true })
    Object.defineProperty(globalThis, 'localStorage', {
      value: {
        getItem: (key: string) => storage.get(key) ?? null,
        setItem: (key: string, value: string) => storage.set(key, value),
      },
      configurable: true,
    })

    const manager = await import(`../overlayManager.ts?host-${index}`)
    const overlay = manager.useOverlay()
    assert.equal(overlay.overlayEnabled.value, true)
    manager.setOverlayEnabled(false, '24560')
    assert.equal(overlay.overlayEnabled.value, false)
    assert.equal(storage.get('overlay-enabled'), 'false')
    manager.requestOverlayInfo()

    if (index < 2) {
      assert.deepEqual(messages, [])
      assert.equal(listeners.length, 0)
      continue
    }

    assert.equal(listeners.length, 1)
    manager.initOverlay()
    assert.equal(listeners.length, 1)
    assert.deepEqual(messages, [
      { type: 'get_overlay_info' },
      { type: 'set_overlay_server', enabled: false, port: 24560 },
      { type: 'get_overlay_info' },
    ])
    listeners[0]!({ data: JSON.stringify({ type: 'overlay_info', running: true, port: 24560 }) })
    assert.equal(overlay.overlayEnabled.value, true)
    assert.equal(overlay.overlayPort.value, 24560)
    listeners[0]!({ data: { type: 'overlay_info', running: false, port: 0 } })
    assert.equal(overlay.overlayEnabled.value, false)
    assert.equal(overlay.overlayPort.value, 0)
  }
})
