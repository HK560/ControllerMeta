import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { dirname, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'
import { shouldShowHidTriggerCombinedWarning } from '../triggerWarning.ts'
import { APP_CONFIG } from '../../config/index.ts'

const __dirname = dirname(fileURLToPath(import.meta.url))
const repoRoot = resolve(__dirname, '../../../..')

function readRepoFile(relativePath: string): string {
  return readFileSync(resolve(repoRoot, relativePath), 'utf8')
}

test('shouldShowHidTriggerCombinedWarning shows only for connected non-DS controllers on pure HID source', () => {
  // Split/locked HID protocol entry (real backend payload: dataSource='auto', dataSourceLocked=true, protocol='HID')
  assert.equal(
    shouldShowHidTriggerCombinedWarning({
      connected: true,
      dataSource: 'auto',
      dataSourceLocked: true,
      protocol: 'HID',
      protocolLabel: 'HID',
      layoutType: 'xbox',
      deviceName: 'Xbox One S Controller (VID:045E PID:02FD)',
    }),
    true,
  )

  // Explicit hid dataSource fallback
  assert.equal(
    shouldShowHidTriggerCombinedWarning({
      connected: true,
      dataSource: 'hid',
      layoutType: 'generic',
      deviceName: 'Controller (HeliumStrike II P4)',
    }),
    true,
  )

  // Unified Auto mode (cross-protocol trigger assist active, not locked to HID)
  assert.equal(
    shouldShowHidTriggerCombinedWarning({
      connected: true,
      dataSource: 'auto',
      dataSourceLocked: false,
      protocol: 'HID',
      layoutType: 'xbox',
      deviceName: 'Xbox One S Controller (VID:045E PID:02FD)',
    }),
    false,
  )

  // Split mode on non-HID protocols
  for (const protocol of ['XInput', 'GameInput', 'SteamInput']) {
    assert.equal(
      shouldShowHidTriggerCombinedWarning({
        connected: true,
        dataSource: protocol.toLowerCase(),
        dataSourceLocked: true,
        protocol,
        layoutType: 'xbox',
        deviceName: 'Xbox One S Controller',
      }),
      false,
    )
  }

  // Disconnected
  assert.equal(
    shouldShowHidTriggerCombinedWarning({
      connected: false,
      dataSource: 'auto',
      dataSourceLocked: true,
      protocol: 'HID',
      layoutType: 'xbox',
      deviceName: 'Xbox One S Controller',
    }),
    false,
  )

  // PlayStation DS4 / DS5 / DSE devices must not show the combined-axis warning
  for (const ctx of [
    { connected: true, dataSource: 'auto', dataSourceLocked: true, protocol: 'HID', layoutType: 'ds5', deviceName: 'DualSense Wireless Controller' },
    { connected: true, dataSource: 'auto', dataSourceLocked: true, protocol: 'HID', layoutType: 'ds4', deviceName: 'Wireless Controller' },
    { connected: true, dataSource: 'auto', dataSourceLocked: true, protocol: 'HID', layoutType: 'dse', deviceName: 'DualSense Edge' },
    { connected: true, dataSource: 'auto', dataSourceLocked: true, protocol: 'HID', layoutType: 'playstation', deviceName: 'Sony Controller' },
    { connected: true, dataSource: 'auto', dataSourceLocked: true, protocol: 'HID', layoutType: 'generic', deviceName: 'DualShock 4', profileName: 'PS4' },
  ]) {
    assert.equal(shouldShowHidTriggerCombinedWarning(ctx), false)
  }
})

test('DashboardView renders HID combined-axis trigger overlay linking to official protocols docs with locales', () => {
  const dashboard = readRepoFile('frontend/src/views/DashboardView.vue')
  const zh = readRepoFile('frontend/src/i18n/locales/zh.json')
  const en = readRepoFile('frontend/src/i18n/locales/en.json')
  const ja = readRepoFile('frontend/src/i18n/locales/ja.json')

  assert.match(APP_CONFIG.official.protocolsDocsUrl, /\/docs\/protocols-and-datasources$/)
  assert.match(dashboard, /data-hid-trigger-combined-overlay/)
  assert.match(dashboard, /shouldShowHidTriggerCombinedWarning/)
  assert.match(dashboard, /dataSourceLocked:\s*activeListDevice\.value\?\.dataSourceLocked/)
  assert.match(dashboard, /protocol:\s*activeListDevice\.value\?\.protocol/)
  assert.match(dashboard, /APP_CONFIG\.official\.protocolsDocsUrl/)
  assert.match(dashboard, /type:\s*'open_url'/)

  for (const localeText of [zh, en, ja]) {
    assert.match(localeText, /"hid_combined_warning_title":/)
    assert.match(localeText, /"hid_combined_warning_desc":/)
    assert.match(localeText, /"hid_combined_warning_link":/)
  }
})

test('RumbleControl keeps trigger rumble checkbox visible but disabled with reason under GameInput', () => {
  const rumble = readRepoFile('frontend/src/components/RumbleControl.vue')
  const zh = readRepoFile('frontend/src/i18n/locales/zh.json')
  const en = readRepoFile('frontend/src/i18n/locales/en.json')
  const ja = readRepoFile('frontend/src/i18n/locales/ja.json')

  assert.match(rumble, /isGameInputMode/)
  assert.match(rumble, /showTriggerChannelCheckbox[\s\S]*isGameInputMode\.value/)
  assert.match(rumble, /v-if="showTriggerChannelCheckbox"/)
  assert.match(rumble, /:disabled="!canTriggerRumble"/)
  assert.match(rumble, /feature_availability\.gameinput_trigger_unavailable/)

  for (const localeText of [zh, en, ja]) {
    assert.match(localeText, /"gameinput_trigger_unavailable":/)
  }
})
