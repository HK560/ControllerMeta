import test from 'node:test'
import assert from 'node:assert/strict'

import { computeOverlayStageScale, resolveOverlayStageSize } from '../overlayStage.ts'
import { getDesktopOverlayTemplate } from '../overlayTemplates.ts'

test('resolveOverlayStageSize uses template registry dimensions by default', () => {
  for (const id of ['gamepad', 'sticks', 'motion', 'stats', 'gyro'] as const) {
    const template = getDesktopOverlayTemplate(id)
    assert.deepEqual(resolveOverlayStageSize(id), {
      width: template.defaultWidth,
      height: template.defaultHeight,
    })
  }
})

test('resolveOverlayStageSize preserves buttons template aspect ratio at 116px design height', () => {
  const template = getDesktopOverlayTemplate('buttons')
  const stage = resolveOverlayStageSize('buttons')

  assert.equal(stage.height, 116)
  assert.ok(Math.abs(stage.width / stage.height - template.defaultWidth / template.defaultHeight) < 0.001)
})

test('resolveOverlayStageSize handles single-stick and gyro status-only variants', () => {
  assert.deepEqual(resolveOverlayStageSize('sticks', { singleStick: true }), {
    width: 420,
    height: 420,
  })
  assert.deepEqual(resolveOverlayStageSize('gyro', { gyroStatusOnly: true }), {
    width: 360,
    height: 136,
  })
})

test('computeOverlayStageScale fits viewport while preserving aspect ratio', () => {
  // 完全匹配基准尺寸
  assert.equal(computeOverlayStageScale(960, 540, 960, 540), 1)
  // 宽屏受限于高度
  assert.equal(computeOverlayStageScale(1920, 540, 960, 540), 1)
  // 窄屏受限于宽度
  assert.equal(computeOverlayStageScale(480, 1080, 960, 540), 0.5)
  // 等比放大 2 倍
  assert.equal(computeOverlayStageScale(1920, 1080, 960, 540), 2)
})

test('computeOverlayStageScale falls back safely on invalid dimensions and clamps minimum scale', () => {
  assert.equal(computeOverlayStageScale(0, 540, 960, 540), 1)
  assert.equal(computeOverlayStageScale(960, -10, 960, 540), 1)
  assert.equal(computeOverlayStageScale(Number.NaN, 540, 960, 540), 1)
  assert.equal(computeOverlayStageScale(10, 10, 960, 540), 0.05)
})
