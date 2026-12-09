import assert from 'node:assert/strict'
import test from 'node:test'

import {
  findDebugAxisForResolutionAxis,
  getLatestRawValueForResolutionAxis,
  getRawValueCountForDebugAxis,
} from '../resolutionAxisRaw.ts'

test('uses latest stick sample raw value for the selected axis', () => {
  assert.equal(
    getLatestRawValueForResolutionAxis(
      'lx',
      [{ x: 0.12, y: 0.95, t: 1, rawX: 12345, rawY: 36031 }],
      [],
    ),
    12345,
  )
})

test('matches debug axes by role when Xbox HID axis order differs from display order', () => {
  const debugAxes = [
    { page: 1, usage: 0x31, raw: 36031, norm: 0.95, min: 0, max: 65535, bits: 16, role: 'LeftStickY' },
    { page: 1, usage: 0x30, raw: 12345, norm: 0.12, min: 0, max: 65535, bits: 16, role: 'LeftStickX' },
  ]

  assert.equal(findDebugAxisForResolutionAxis('lx', debugAxes)?.raw, 12345)
  assert.equal(findDebugAxisForResolutionAxis('ly', debugAxes)?.raw, 36031)
})

test('keeps index fallback for older payloads without axis roles', () => {
  const debugAxes = [
    { page: 1, usage: 0x30, raw: 111, norm: 0.1, min: 0, max: 255, bits: 8 },
    { page: 1, usage: 0x31, raw: 222, norm: 0.2, min: 0, max: 255, bits: 8 },
  ]

  assert.equal(findDebugAxisForResolutionAxis('lx', debugAxes)?.raw, 111)
  assert.equal(getRawValueCountForDebugAxis(debugAxes[0]), 256)
})
