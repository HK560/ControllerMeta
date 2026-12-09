import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

import { createToolIpcClient, type ToolIpcTransport } from '../../tools/useToolIpc.ts'
import { formatDuration, buildHardwareRows, buildButtonRows } from '../../tools/items/ds-info/formatters.ts'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const localesDir = path.resolve(__dirname, '../../i18n/locales')

function createMockTransport() {
  const sent: Record<string, unknown>[] = []
  const listeners = new Set<(msg: unknown) => void>()

  const transport: ToolIpcTransport = {
    postMessage(message) {
      sent.push(message)
    },
    subscribe(listener) {
      listeners.add(listener)
      return () => {
        listeners.delete(listener)
      }
    },
  }

  return {
    transport,
    sent,
    emit(msg: unknown) {
      for (const listener of listeners) {
        listener(msg)
      }
    },
    listenerCount() {
      return listeners.size
    },
  }
}

test('createToolIpcClient resolves matching tool_response and ignores other tools', async () => {
  const mock = createMockTransport()
  const client = createToolIpcClient('ds-info', 'tw-1', mock.transport)

  const pending = client.request<{ firmware: string }>('read_ds_info', { deviceId: 'dev-1' })
  assert.equal(mock.sent.length, 1)
  assert.equal(mock.sent[0].type, 'tool_request')
  assert.equal(mock.sent[0].toolId, 'ds-info')
  assert.equal(mock.sent[0].windowId, 'tw-1')
  assert.equal(mock.sent[0].action, 'read_ds_info')

  const requestId = mock.sent[0].requestId as string

  // 其他工具的响应不应干扰当前请求
  mock.emit({
    type: 'tool_response',
    toolId: 'other-tool',
    requestId,
    ok: true,
    data: { firmware: 'wrong' },
  })

  mock.emit({
    type: 'tool_response',
    toolId: 'ds-info',
    requestId,
    ok: true,
    data: { firmware: '0x0456' },
  })

  const result = await pending
  assert.deepEqual(result, { firmware: '0x0456' })
  client.dispose()
  assert.equal(mock.listenerCount(), 0)
})

test('createToolIpcClient rejects when response ok=false or request times out', async () => {
  const mock = createMockTransport()
  const client = createToolIpcClient('ds-info', 'tw-2', mock.transport)

  const failPromise = client.request('read_ds_info')
  const failReqId = mock.sent[0].requestId as string
  mock.emit({
    type: 'tool_response',
    toolId: 'ds-info',
    requestId: failReqId,
    ok: false,
    error: 'device_not_found',
  })

  await assert.rejects(failPromise, /device_not_found/)

  const timeoutPromise = client.request('slow_op', {}, 30)
  await assert.rejects(timeoutPromise, /timed out/)

  client.dispose()
})

test('createToolIpcClient dispatches tool_event and supports unsubscribe', () => {
  const mock = createMockTransport()
  const client = createToolIpcClient('ds-info', 'tw-3', mock.transport)

  const received: unknown[] = []
  const off = client.onEvent('hardware_info_updated', (payload) => {
    received.push(payload)
  })

  mock.emit({
    type: 'tool_event',
    toolId: 'ds-info',
    event: 'hardware_info_updated',
    payload: { boardModel: 'BDM-030' },
  })
  assert.deepEqual(received, [{ boardModel: 'BDM-030' }])

  off()
  mock.emit({
    type: 'tool_event',
    toolId: 'ds-info',
    event: 'hardware_info_updated',
    payload: { boardModel: 'BDM-040' },
  })
  assert.equal(received.length, 1)

  client.updateSubscriptions(['device_list', 'gamepad_stream'])
  assert.equal(mock.sent.at(-1)?.type, 'tool_update_subscriptions')
  assert.deepEqual(mock.sent.at(-1)?.subscriptions, ['device_list', 'gamepad_stream'])

  client.dispose()
})

test('toolbox i18n keys exist across zh, en, and ja locales', () => {
  for (const file of ['zh.json', 'en.json', 'ja.json']) {
    const json = JSON.parse(fs.readFileSync(path.join(localesDir, file), 'utf8'))
    assert.ok(json.nav?.tools, `${file} missing nav.tools`)
    assert.ok(json.tools?.drawer?.title, `${file} missing tools.drawer.title`)
    assert.ok(json.tools?.host?.reload, `${file} missing tools.host.reload`)
    assert.ok(json.tools?.items?.ds_info?.title, `${file} missing tools.items.ds_info.title`)
    assert.ok(json.tools?.items?.ds_info?.description, `${file} missing tools.items.ds_info.description`)
  }
})

test('tool icon components follow theme-adaptive currentColor SVG contract', () => {
  const itemsDir = path.resolve(__dirname, '../../tools/items')
  const toolDirs = fs.readdirSync(itemsDir, { withFileTypes: true }).filter((d) => d.isDirectory())
  assert.ok(toolDirs.length > 0, 'expected at least one tool under tools/items')

  for (const dir of toolDirs) {
    const fullDir = path.join(itemsDir, dir.name)
    const iconFiles = fs.readdirSync(fullDir).filter((f) => /Icon\.vue$/.test(f))
    for (const iconFile of iconFiles) {
      const src = fs.readFileSync(path.join(fullDir, iconFile), 'utf8')
      assert.match(src, /<svg\b/, `${iconFile} must render an <svg> element`)
      assert.match(src, /currentColor/, `${iconFile} must use currentColor to adapt to light/dark themes`)
      assert.doesNotMatch(src, /#[0-9a-fA-F]{3,8}/, `${iconFile} must not hardcode hex colors`)
    }
  }
})

test('ds-info formatters format durations and build rows cleanly', () => {
  assert.equal(formatDuration(0), '0s')
  assert.equal(formatDuration(65), '1m 5s')
  assert.equal(formatDuration(5 * 86400 + 14 * 3600 + 8 * 60 + 3), '5d 14h 8m 3s')

  const hwRows = buildHardwareRows(
    {
      updateVersion: '6.30',
      serialNumber: 'F54C00GSN10392504',
      colorCode: 'white',
      vcmLeftBarcode: 'L123',
      vcmRightBarcode: 'R456',
    },
    (code) => (code === 'white' ? '白色' : ''),
  )
  assert.equal(hwRows.length, 4)
  assert.equal(hwRows.find((r) => r.labelKey.endsWith('hw_vcm_barcode'))?.value, 'L123 (L) / R456 (R)')

  const btnRows = buildButtonRows({ cross: 23646, circle: 12487 })
  assert.deepEqual(btnRows, [
    { labelKey: 'tools.items.ds_info.btn_cross', value: 23646 },
    { labelKey: 'tools.items.ds_info.btn_circle', value: 12487 },
  ])
})

test('ToolWindow WebMessageReceived accepts both stringified ipcSend and JSON object payloads', () => {
  const toolWindowCppPath = path.resolve(__dirname, '../../../../src/tools/ToolWindow.cpp')
  const cppSrc = fs.readFileSync(toolWindowCppPath, 'utf8')
  assert.match(cppSrc, /TryGetWebMessageAsString\s*\(/, 'ToolWindow must try TryGetWebMessageAsString first for ipcSend string payloads')
  assert.match(cppSrc, /get_WebMessageAsJson\s*\(/, 'ToolWindow must fall back to get_WebMessageAsJson for object payloads')
})
