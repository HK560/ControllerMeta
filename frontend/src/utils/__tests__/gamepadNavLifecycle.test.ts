import assert from 'node:assert/strict'
import test, { type TestContext } from 'node:test'
import { createRenderer, nextTick, ref } from 'vue'

import { CM_BTN } from '../GamepadButtons.ts'
import { useGamepadNav, type GamepadNavReturn } from '../useGamepadNav.ts'

function mountNavigation(t: TestContext) {
  t.mock.timers.enable({ apis: ['setTimeout', 'setInterval'] })
  const scheduledTimeouts = t.mock.method(globalThis, 'setTimeout')
  const cancelledTimeouts = t.mock.method(globalThis, 'clearTimeout')

  let scanCount = 0
  let notifyMutation: () => void = () => {}
  let observerDisconnected = false
  let nextFrameId = 0
  const frames = new Map<number, FrameRequestCallback>()
  const buttons = ref(0)
  const view = ref('dashboard')
  const focusedClasses = new Set<string>()
  const element = {
    tagName: 'BUTTON',
    offsetParent: {},
    style: {},
    classList: {
      add: (name: string) => focusedClasses.add(name),
      remove: (name: string) => focusedClasses.delete(name),
    },
    getAttribute: () => null,
    scrollIntoView() {},
    click() {},
  }

  const browserStubs = {
    document: {
      body: { contains: () => true },
      querySelectorAll(selector: string) {
        scanCount++
        return selector.includes('sidebar') || selector.includes('content')
          ? [{ querySelectorAll: () => [element] }]
          : []
      },
      querySelector: () => null,
    },
    MutationObserver: class {
      constructor(callback: () => void) {
        notifyMutation = callback
      }
      observe() {}
      disconnect() { observerDisconnected = true }
    },
    requestAnimationFrame(callback: FrameRequestCallback) {
      const id = nextFrameId++
      frames.set(id, callback)
      return id
    },
    cancelAnimationFrame(id: number) { frames.delete(id) },
  }

  const restoreBrowserGlobals: Array<() => void> = []
  for (const [key, value] of Object.entries(browserStubs)) {
    const previous = Object.getOwnPropertyDescriptor(globalThis, key)
    Object.defineProperty(globalThis, key, { value, configurable: true, writable: true })
    restoreBrowserGlobals.push(() => {
      if (previous) Object.defineProperty(globalThis, key, previous)
      else Reflect.deleteProperty(globalThis, key)
    })
  }

  // 使用真实 Vue 生命周期与 watcher，只替换渲染宿主和浏览器边界。
  const renderer = createRenderer({
    createElement: () => ({}),
    createText: () => ({}),
    createComment: () => ({}),
    insert() {},
    remove() {},
    setText() {},
    setElementText() {},
    parentNode: () => null,
    nextSibling: () => null,
    patchProp() {},
  })
  let navigation!: GamepadNavReturn
  const app = renderer.createApp({
    setup() {
      navigation = useGamepadNav(() => buttons.value, {
        getCurrentView: () => view.value,
        setCurrentView: (value) => { view.value = value },
      })
      return () => null
    },
  })
  app.mount({})
  let isMounted = true
  const unmount = () => {
    if (!isMounted) return
    app.unmount()
    isMounted = false
  }
  t.after(() => {
    try { unmount() }
    finally { restoreBrowserGlobals.forEach(restore => restore()) }
  })

  return {
    navigation,
    view,
    frames,
    element,
    focusedClasses,
    notifyMutation: () => notifyMutation(),
    unmount,
    getScanCount: () => scanCount,
    getUncancelledTimeoutCount() {
      const cancelled = new Set(cancelledTimeouts.mock.calls.map(call => call.arguments[0]))
      return scheduledTimeouts.mock.calls.filter(call => !cancelled.has(call.result)).length
    },
    isObserverDisconnected: () => observerDisconnected,
    async press(button: number) {
      buttons.value = button
      await nextTick()
      buttons.value = 0
      await nextTick()
    },
  }
}

test('coalesces DOM mutations into one scan while mounted', (t) => {
  const harness = mountNavigation(t)
  const before = harness.getScanCount()
  harness.notifyMutation()
  t.mock.timers.tick(10)
  harness.notifyMutation()
  t.mock.timers.tick(24)
  assert.equal(harness.getScanCount(), before)
  t.mock.timers.tick(1)
  assert.ok(harness.getScanCount() > before)
  const after = harness.getScanCount()
  t.mock.timers.tick(100)
  assert.equal(harness.getScanCount(), after)
})

test('unmount cancels a pending DOM scan and animation frame', (t) => {
  const harness = mountNavigation(t)
  harness.notifyMutation()
  harness.unmount()
  const before = harness.getScanCount()
  t.mock.timers.tick(500)
  assert.equal(harness.getScanCount(), before)
  assert.equal(harness.isObserverDisconnected(), true)
  assert.equal(harness.frames.size, 0)
  assert.equal(harness.getUncancelledTimeoutCount(), 0)
})

test('unmount cancels scans scheduled by a view transition', async (t) => {
  const harness = mountNavigation(t)
  harness.view.value = 'settings'
  await nextTick()
  harness.unmount()
  const before = harness.getScanCount()
  t.mock.timers.tick(500)
  assert.equal(harness.getScanCount(), before)
  assert.equal(harness.getUncancelledTimeoutCount(), 0)
})

test('cleanup cancels sidebar confirmation work queued across nextTick', async (t) => {
  const harness = mountNavigation(t)
  await harness.press(CM_BTN.DOWN)
  await harness.press(CM_BTN.A)
  harness.navigation.cleanup()
  await nextTick()
  const before = harness.getScanCount()
  t.mock.timers.tick(500)
  assert.equal(harness.getScanCount(), before)
  assert.equal(harness.navigation.focusedEl.value, null)
  assert.equal(harness.getUncancelledTimeoutCount(), 0)
})

test('cleanup during a click prevents nextTick from scheduling a new scan', async (t) => {
  const harness = mountNavigation(t)
  await harness.press(CM_BTN.DOWN)
  harness.element.click = () => harness.navigation.cleanup()
  await harness.press(CM_BTN.A)
  const before = harness.getScanCount()
  t.mock.timers.tick(500)
  assert.equal(harness.getScanCount(), before)
  assert.equal(harness.getUncancelledTimeoutCount(), 0)
})

test('cleanup cancels content confirmation work and can be called twice', async (t) => {
  const harness = mountNavigation(t)
  await harness.press(CM_BTN.DOWN)
  harness.navigation.currentZone.value = 'content'
  harness.navigation.rescanAll()
  await harness.press(CM_BTN.A)
  harness.navigation.cleanup()
  harness.navigation.cleanup()
  const before = harness.getScanCount()
  harness.view.value = 'settings'
  await nextTick()
  t.mock.timers.tick(3000)
  assert.equal(harness.getScanCount(), before)
  assert.equal(harness.navigation.focusedEl.value, null)
  assert.equal(harness.navigation.isNavActive.value, false)
  assert.equal(harness.focusedClasses.size, 0)
  assert.equal(harness.getUncancelledTimeoutCount(), 0)
})
