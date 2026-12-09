import test from 'node:test'
import assert from 'node:assert/strict'

class MemoryStorage {
  private readonly data = new Map<string, string>()

  getItem(key: string) {
    return this.data.get(key) ?? null
  }

  setItem(key: string, value: string) {
    this.data.set(key, value)
  }
}

function installBrowserStubs(initialScale = '125') {
  const postedMessages: string[] = []
  const storage = new MemoryStorage()
  storage.setItem('ui-scale-mode', initialScale)

  Object.defineProperty(globalThis, 'localStorage', {
    value: storage,
    configurable: true,
  })

  Object.defineProperty(globalThis, 'document', {
    value: {
      body: {
        style: {},
      },
      createElement() {
        return {}
      },
    },
    configurable: true,
  })

  Object.defineProperty(globalThis, 'window', {
    value: {
      chrome: {
        webview: {
          postMessage(message: string) {
            postedMessages.push(message)
          },
        },
      },
    },
    configurable: true,
  })

  return postedMessages
}

async function loadScaleManager(testName: string) {
  return import(`../scaleManager.ts?${testName}-${Date.now()}`)
}

test('initializing UI scale applies zoom without resizing the native window', async () => {
  const postedMessages = installBrowserStubs('125')
  const scaleManager = await loadScaleManager('init')

  scaleManager.initScaleManager()

  assert.equal(postedMessages.length, 0)
  assert.equal(document.body.style.transform, 'scale(1.25)')
  assert.equal(document.body.style.width, '80%')
})

test('changing UI scale from settings still requests a proportional native resize', async () => {
  const postedMessages = installBrowserStubs('100')
  const scaleManager = await loadScaleManager('change')

  scaleManager.setUiScale('125')

  assert.equal(postedMessages.length, 1)
  assert.deepEqual(JSON.parse(postedMessages[0]), {
    type: 'resize_window',
    width: 1663,
    height: 1113,
  })
})
