import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

import {
  buildExportFilename,
  countTreeNodes,
  filterDevices,
  formatDeviceDumpText,
  formatHex,
  formatWindowsVersion,
  renderAsciiDeviceTree,
} from '../../tools/items/device-info-dump/formatters.ts'
import { createMockDumpReport } from '../../tools/items/device-info-dump/mockData.ts'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const localesDir = path.resolve(__dirname, '../../i18n/locales')

function collectPlaceholders(text: string): string[] {
  return [...text.matchAll(/\{([A-Za-z0-9_]+)\}/g)].map((m) => m[1]).sort()
}

test('formatHex formats unsigned numbers cleanly', () => {
  assert.equal(formatHex(0x054c, 4), '0x054C')
  assert.equal(formatHex(0x84, 2), '0x84')
  assert.equal(formatHex(undefined, 4), '0x0000')
})

test('renderAsciiDeviceTree renders nested PnP hierarchy with service and status tags', () => {
  const report = createMockDumpReport()
  const treeText = renderAsciiDeviceTree(report.devices[0].deviceTree)

  assert.match(treeText, /USB Root Hub \(USB 3\.0\)/)
  assert.match(treeText, /└─ DualSense Wireless Controller/)
  assert.match(treeText, /svc=usbccgp/)
  assert.match(treeText, /IN_CONTAINER/)
  assert.match(treeText, /HID-compliant game controller/)
  assert.equal(renderAsciiDeviceTree([]), '(no PnP device tree nodes)')
})

test('formatDeviceDumpText supports both single-device and all-devices scopes', () => {
  const report = createMockDumpReport()

  const allDump = formatDeviceDumpText(report, { scope: 'all' })
  assert.match(allDump, /ControllerMeta — Gamepad Device Info Dump/)
  assert.match(allDump, /DualSense Wireless Controller \(Mock\)/)
  assert.match(allDump, /Xbox Wireless Controller \(Mock\)/)
  assert.match(allDump, /SYSTEM INPUT ENVIRONMENT/)
  assert.match(allDump, /EP 0x84 IN\s+Interrupt/)

  const singleDump = formatDeviceDumpText(report, {
    scope: 'single',
    deviceKey: report.devices[0].key,
  })
  assert.match(singleDump, /DualSense Wireless Controller \(Mock\)/)
  assert.doesNotMatch(singleDump, /Xbox Wireless Controller \(Mock\)/)
  assert.doesNotMatch(singleDump, /SYSTEM INPUT ENVIRONMENT/)
})

test('filterDevices matches by name, VID/PID, transport, driver filter, and path', () => {
  const report = createMockDumpReport()
  assert.equal(filterDevices(report.devices, '').length, 2)
  assert.equal(filterDevices(report.devices, '0x054C').length, 1)
  assert.equal(filterDevices(report.devices, 'xinputhid').length, 1)
  assert.equal(filterDevices(report.devices, 'usbccgp').length, 1)
  assert.equal(filterDevices(report.devices, 'Bluetooth LE').length, 1)
  assert.equal(filterDevices(report.devices, 'non-existent-controller').length, 0)
})

test('buildExportFilename sanitizes device names and preserves extensions', () => {
  const fixedDate = new Date(2026, 4, 6, 9, 8, 7)
  assert.equal(
    buildExportFilename('all', 'ignored', 'txt', fixedDate),
    'controllermeta-dump-all-devices-20260506-090807.txt',
  )
  assert.equal(
    buildExportFilename('single', 'DualSense Wireless Controller (Mock)', 'json', fixedDate),
    'controllermeta-dump-dualsense-wireless-controller-mock-20260506-090807.json',
  )
})

test('device_info_dump i18n keys and placeholders match across zh, en, and ja', () => {
  const readSection = (file: string): Record<string, string> => {
    const json = JSON.parse(fs.readFileSync(path.join(localesDir, file), 'utf8'))
    const section = json?.tools?.items?.device_info_dump
    assert.ok(section && typeof section === 'object', `${file} missing tools.items.device_info_dump`)
    return section as Record<string, string>
  }

  const zh = readSection('zh.json')
  const en = readSection('en.json')
  const ja = readSection('ja.json')

  assert.deepEqual(Object.keys(zh).sort(), Object.keys(en).sort())
  assert.deepEqual(Object.keys(ja).sort(), Object.keys(en).sort())

  for (const key of Object.keys(en)) {
    assert.deepEqual(collectPlaceholders(zh[key]), collectPlaceholders(en[key]), `zh placeholder mismatch on ${key}`)
    assert.deepEqual(collectPlaceholders(ja[key]), collectPlaceholders(en[key]), `ja placeholder mismatch on ${key}`)
  }
})

test('countTreeNodes and NOT_STARTED vs OFFLINE/PHANTOM states work correctly', () => {
  const report = createMockDumpReport()
  assert.equal(report.devices[0].pnpNodes.length, 3)
  assert.equal(report.devices[1].xinputSlots[0].batteryLevel, 'Full')
  assert.equal(countTreeNodes(report.devices[0].deviceTree), 3)

  const stateTree = renderAsciiDeviceTree([
    {
      instanceId: 'USB\\VID_0001&PID_0001\\1',
      depth: 0,
      isPresent: true,
      isStarted: false,
      problemCode: 0,
      children: [
        {
          instanceId: 'HID\\VID_0001&PID_0001\\2',
          depth: 1,
          isPresent: false,
          isStarted: false,
          problemCode: 0,
          children: [],
        },
      ],
    },
  ])
  assert.match(stateTree, /NOT_STARTED/)
  assert.match(stateTree, /OFFLINE\/PHANTOM/)
})

test('DeviceInfoDumpTool.vue uses shared controls and removes print support', () => {
  const toolDir = path.resolve(__dirname, '../../tools/items/device-info-dump')
  const mainVue = fs.readFileSync(path.join(toolDir, 'DeviceInfoDumpTool.vue'), 'utf8')
  const hidVue = fs.readFileSync(path.join(toolDir, 'components/HidCapsSection.vue'), 'utf8')

  assert.match(mainVue, /CsCheckbox/)
  assert.match(mainVue, /RubberSegment/)
  assert.match(mainVue, /cs-card/)
  assert.match(hidVue, /RubberSegment/)

  assert.doesNotMatch(mainVue, /window\.print/)
  assert.doesNotMatch(mainVue, /@media\s+print/)
  assert.doesNotMatch(mainVue, /print-dump-sheet/)
})

test('formatWindowsVersion distinguishes Windows 11, Windows 10, and legacy versions', () => {
  assert.equal(
    formatWindowsVersion({ osMajor: 10, osMinor: 0, osBuild: 26300, pointerBits: 64 }),
    'Windows 11 (Build 26300, 64-bit)',
  )
  assert.equal(
    formatWindowsVersion({ osMajor: 10, osMinor: 0, osBuild: 22000, pointerBits: 64 }),
    'Windows 11 (Build 22000, 64-bit)',
  )
  assert.equal(
    formatWindowsVersion({ osMajor: 10, osMinor: 0, osBuild: 19045, pointerBits: 64 }),
    'Windows 10 (Build 19045, 64-bit)',
  )
  assert.equal(
    formatWindowsVersion({ osMajor: 6, osMinor: 3, osBuild: 9600, pointerBits: 64 }),
    'Windows 8.1 (Build 9600, 64-bit)',
  )

  const allText = formatDeviceDumpText(createMockDumpReport(), { scope: 'all' })
  assert.match(allText, /Windows 11 \(Build 22631, 64-bit\)/)
})
