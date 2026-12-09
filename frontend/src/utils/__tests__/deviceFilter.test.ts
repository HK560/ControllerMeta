import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'

import {
  classifyDeviceServices,
  classifyDeviceAncestors,
  estimateAffectedActiveDevices,
  countRuleBlockedMatches,
  getProtocolBadgeClass,
  type ActiveFilterDevice,
  type BlockedFilterDevice,
} from '../deviceFilter.ts'

const repoRoot = path.resolve(process.cwd(), '..')

function readRepoFile(relPath: string): string {
  return fs.readFileSync(path.join(repoRoot, relPath), 'utf8')
}

test('classifyDeviceServices separates virtual, third-party, and high-risk system drivers', () => {
  const result = classifyDeviceServices({
    service: 'HidUsb',
    ancestors: [
      { instanceId: 'Nefarius\\ViGEmBus\\1', service: 'ViGEmBus' },
      { instanceId: 'USB\\VID_1234', service: 'CustomPadDrv' },
      { instanceId: 'USB\\ROOT_HUB30\\1', service: 'USBHUB3' },
      { instanceId: 'PCI\\VEN_8086', service: 'pci' },
    ],
  })

  assert.deepEqual(result.virtualServices, ['ViGEmBus'])
  assert.deepEqual(result.otherServices, ['CustomPadDrv'])
  assert.deepEqual(result.systemServices, ['HidUsb', 'USBHUB3', 'pci'])
})

test('classifyDeviceAncestors flags system bus hubs and root nodes as high risk', () => {
  const result = classifyDeviceAncestors({
    ancestors: [
      { instanceId: 'ROOT\\VIGEMBUS\\0000', service: 'ViGEmBus', description: 'Nefarius Virtual Gamepad Emulation Bus' },
      { instanceId: 'USB\\ROOT_HUB30\\4&1234', service: 'USBHUB3', description: 'USB Root Hub (USB 3.0)' },
      { instanceId: 'PCI\\VEN_8086&DEV_A36D', service: 'USBXHCI', description: 'Intel USB 3.1 eXtensible Host Controller' },
    ],
  })

  assert.equal(result.normalAncestors.length, 1)
  assert.equal(result.normalAncestors[0].service, 'ViGEmBus')
  assert.equal(result.highRiskAncestors.length, 2)
})

test('estimateAffectedActiveDevices accurately counts multi-device impact', () => {
  const active: ActiveFilterDevice[] = [
    {
      id: 'hid_1',
      name: 'Xbox Controller A',
      protocol: 'HID',
      treeInfo: {
        vendorId: 0x045e,
        productId: 0x028e,
        usagePage: 0x0001,
        usage: 0x0005,
        service: 'HidUsb',
        containerId: 'aaaa',
        instanceId: 'HID\\VID_045E&PID_028E\\1',
      },
    },
    {
      id: 'hid_2',
      name: 'Xbox Controller B',
      protocol: 'HID',
      treeInfo: {
        vendorId: 0x045e,
        productId: 0x028e,
        usagePage: 0x0001,
        usage: 0x0004,
        service: 'HidUsb',
        containerId: 'bbbb',
        instanceId: 'HID\\VID_045E&PID_028E\\2',
      },
    },
  ]

  assert.equal(
    estimateAffectedActiveDevices({ mode: 'vid_pid', vendorId: 0x045e, productId: 0x028e, matchUsage: false }, active).length,
    2,
  )
  assert.equal(
    estimateAffectedActiveDevices(
      { mode: 'vid_pid', vendorId: 0x045e, productId: 0x028e, matchUsage: true, usagePage: 0x0001, usage: 0x0005 },
      active,
    ).length,
    1,
  )
  assert.equal(
    estimateAffectedActiveDevices({ mode: 'service', service: 'hidusb' }, active).length,
    2,
  )
  assert.equal(
    estimateAffectedActiveDevices({ mode: 'container', containerId: 'AAAA' }, active).length,
    1,
  )
})

test('countRuleBlockedMatches and protocol badge classes follow design tokens', () => {
  const blocked: BlockedFilterDevice[] = [
    { protocol: 'HID', name: 'Pad 1', matchedRuleId: 'rule_a', blockReason: 'direct' },
    { protocol: 'GameInput', name: 'Pad 1', matchedRuleId: 'rule_a', blockReason: 'container_linked' },
    { protocol: 'XInput', name: 'XInput 0', matchedRuleId: 'rule_b', blockReason: 'xinput_linked' },
  ]
  assert.equal(countRuleBlockedMatches('rule_a', blocked), 2)
  assert.equal(countRuleBlockedMatches('rule_b', blocked), 1)

  assert.match(getProtocolBadgeClass('HID'), /--cs-accent-blue/)
  assert.match(getProtocolBadgeClass('XInput'), /--cs-accent-green/)
  assert.match(getProtocolBadgeClass('GameInput'), /--cs-accent-orange/)
  assert.match(getProtocolBadgeClass('SteamInput'), /--cs-accent-purple/)
})

test('DeviceFilterPanel uses theme-safe tokens, CsTooltip, and synced locales', () => {
  const panel = readRepoFile('frontend/src/components/DeviceFilterPanel.vue')

  assert.doesNotMatch(panel, /\bbg-white\//, 'DeviceFilterPanel must not hardcode dark-only bg-white/* classes')
  assert.doesNotMatch(panel, /\bborder-white\//, 'DeviceFilterPanel must not hardcode dark-only border-white/* classes')
  assert.match(panel, /import CsTooltip from '\.\/CsTooltip\.vue'/)
  assert.match(panel, /update_device_filter_rule/)

  const zh = JSON.parse(readRepoFile('frontend/src/i18n/locales/zh.json'))
  const en = JSON.parse(readRepoFile('frontend/src/i18n/locales/en.json'))
  const ja = JSON.parse(readRepoFile('frontend/src/i18n/locales/ja.json'))

  const zhKeys = Object.keys(zh.device_filter).sort()
  const enKeys = Object.keys(en.device_filter).sort()
  const jaKeys = Object.keys(ja.device_filter).sort()

  assert.deepEqual(enKeys, zhKeys, 'en.json device_filter keys must match zh.json')
  assert.deepEqual(jaKeys, zhKeys, 'ja.json device_filter keys must match zh.json')
})
