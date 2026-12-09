import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../../..')
const inspector = fs.readFileSync(path.join(root, 'frontend/src/components/DeviceInspector.vue'), 'utf8')
const start = inspector.indexOf('function formatDebugReport(')
const end = inspector.indexOf('\nfunction handleMessage(', start)
// 执行实际报告格式化函数，验证非 HID、旧版以及新增诊断数据的导出兼容性。
const format = new Function(`${inspector.slice(start, end)}; return formatDebugReport`)()

test('non-HID debug reports preserve all structured rumble diagnostics without requiring HID caps', () => {
    const diagnostics = {
        schemaVersion: 1,
        lastTriggerFailure: { session: '17', triggerLeft: 0.8, triggerRight: 0.4 },
        gameInput: {
            resolution: 'no_matching_container',
            endpoints: [{ vendorId: 0x28de, productId: 0x11ff, containerMissing: true }],
        },
        environment: { loadedModules: { error: 5, entries: [] } },
    }
    const text = format({ rumbleDiagnostics: diagnostics })
    const marker = '[Rumble Output Diagnostics]\n'
    assert.ok(text.includes(marker))
    const payload = text.slice(text.indexOf(marker) + marker.length).trim()
    assert.deepEqual(JSON.parse(payload), diagnostics)
})

test('empty protocol reports still export a report header', () => {
    assert.match(format({}), /=== ControllerMeta Debug Report ===/)
})

test('legacy HID reports remain exportable with no rumble diagnostics field', () => {
    const text = format({
        hidCaps: { usagePage: 1, usage: 5 },
        valueCaps: [],
        buttonCaps: [],
        profileAxes: [],
        currentAxes: [],
        relatedNodes: [{ driverVersion: '1.2.3.4', driverProvider: 'Example vendor', driverInfPath: 'oem42.inf' }],
    })
    assert.match(text, /\[HID Capabilities\]/)
    assert.doesNotMatch(text, /\[Rumble Output Diagnostics\]/)
    assert.match(text, /Driver Ver:  1\.2\.3\.4/)
    assert.match(text, /Provider:    Example vendor/)
    assert.match(text, /Driver INF:  oem42\.inf/)
})
