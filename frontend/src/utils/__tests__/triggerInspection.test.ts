import test from 'node:test'
import assert from 'node:assert/strict'
import {
  TRIGGER_SLOT_COUNT,
  buildTriggerArcBand,
  clampTriggerSlotIndex,
  describeTriggerArc,
  getTriggerArcSweepRatio,
  getTriggerRangePercentage,
  getTriggerSlotAngleDeg,
  getTriggerSlotColor,
  getTriggerSlotHsl,
  polarFromTopClockwise,
  recordTriggerSample,
  resolveTriggerSlotFromOffset,
  summarizeTriggerHits,
} from '../triggerInspection.ts'

test('clampTriggerSlotIndex clamps and rounds raw trigger inputs into 0..255', () => {
  assert.equal(clampTriggerSlotIndex(-12), 0)
  assert.equal(clampTriggerSlotIndex(0), 0)
  assert.equal(clampTriggerSlotIndex(1.4), 1)
  assert.equal(clampTriggerSlotIndex(230), 230)
  assert.equal(clampTriggerSlotIndex(255), 255)
  assert.equal(clampTriggerSlotIndex(300), 255)
  assert.equal(clampTriggerSlotIndex(Number.NaN), 0)
})

test('getTriggerRangePercentage matches 0..255 full-scale ratio', () => {
  assert.equal(getTriggerRangePercentage(0), 0)
  assert.equal(getTriggerRangePercentage(255), 100)
  assert.equal(getTriggerRangePercentage(230).toFixed(1), '90.2')
  assert.equal(getTriggerRangePercentage(96).toFixed(1), '37.6')
})

test('getTriggerSlotHsl and getTriggerSlotColor transition smoothly across 0..255', () => {
  const start = getTriggerSlotHsl(0)
  const mid = getTriggerSlotHsl(96)
  const high = getTriggerSlotHsl(230)
  const end = getTriggerSlotHsl(255)

  assert.ok(start.h > mid.h, 'hue should shift from blue towards teal/green')
  assert.ok(mid.h > high.h, 'hue should shift from green towards orange')
  assert.ok(high.h > end.h, 'hue should shift from orange towards warm coral')

  const idleColor = getTriggerSlotColor(120, 'idle', false)
  const hitColor = getTriggerSlotColor(120, 'hit', false)
  const currentColor = getTriggerSlotColor(120, 'current', false)
  assert.notEqual(idleColor, hitColor)
  assert.notEqual(hitColor, currentColor)
})

test('recordTriggerSample accumulates into the 256-slot hit table', () => {
  const hitCounts = new Uint32Array(TRIGGER_SLOT_COUNT)

  assert.equal(recordTriggerSample(hitCounts, 1), 1)
  recordTriggerSample(hitCounts, 1)
  assert.equal(recordTriggerSample(hitCounts, 230), 230)
  // 越界与非法输入都归一到 0 / 255，而不是丢弃采样
  assert.equal(recordTriggerSample(hitCounts, 300), TRIGGER_SLOT_COUNT - 1)
  assert.equal(recordTriggerSample(hitCounts, Number.NaN), 0)

  assert.equal(hitCounts[0], 1)
  assert.equal(hitCounts[1], 2)
  assert.equal(hitCounts[230], 1)
  assert.equal(hitCounts[255], 1)

  assert.deepEqual(summarizeTriggerHits(hitCounts), { unique: 4, total: 5 })

  hitCounts.fill(0)
  assert.deepEqual(summarizeTriggerHits(hitCounts), { unique: 0, total: 0 })
})

test('polarFromTopClockwise and resolveTriggerSlotFromOffset map 256 slots around the circle', () => {
  assert.equal(getTriggerSlotAngleDeg(0), 0)
  assert.equal(getTriggerSlotAngleDeg(64), 90)
  assert.equal(getTriggerSlotAngleDeg(128), 180)
  assert.equal(getTriggerSlotAngleDeg(192), 270)

  for (const slot of [0, 1, 32, 64, 95, 96, 128, 192, 224, 230, 255]) {
    const angle = getTriggerSlotAngleDeg(slot)
    const pt = polarFromTopClockwise(0, 0, 100, angle)
    const resolved = resolveTriggerSlotFromOffset(pt.x, pt.y)
    assert.equal(resolved, slot, `slot ${slot} should round-trip through polar coordinates`)
  }
})

test('getTriggerArcSweepRatio maps the live value to an arc that ends on its own tick', () => {
  assert.equal(getTriggerArcSweepRatio(0), 0)
  assert.equal(getTriggerArcSweepRatio(127), 127 / TRIGGER_SLOT_COUNT)
  assert.equal(getTriggerArcSweepRatio(255), 255 / TRIGGER_SLOT_COUNT)
  // 终点角度必须与刻度线角度一致，否则端点会偏离当前刻度
  for (const slot of [0, 1, 23, 128, 230, 255]) {
    assert.equal(
      getTriggerArcSweepRatio(slot) * 360,
      getTriggerSlotAngleDeg(slot),
      `arc end for slot ${slot} must match its tick angle`,
    )
  }
  // 越界值按钳制后的槽位计算
  assert.equal(getTriggerArcSweepRatio(-20), 0)
  assert.ok(Math.abs(getTriggerArcSweepRatio(999) - 255 / TRIGGER_SLOT_COUNT) < 1e-12)
})

test('describeTriggerArc starts at the top and flags large arcs beyond a half turn', () => {
  const small = describeTriggerArc(160, 0, 90)
  assert.match(small, /^M 0\.00 -160\.00 A 160 160 0 0 1 160\.00 0\.00$/)

  const large = describeTriggerArc(160, 0, 270)
  assert.match(large, /A 160 160 0 1 1 /)
})

test('buildTriggerArcBand produces contiguous hue segments covering the whole circle', () => {
  const band = buildTriggerArcBand(160, 64)
  assert.equal(band.length, 64)
  assert.equal(band[0]!.slot, 3)
  assert.equal(band[band.length - 1]!.slot, TRIGGER_SLOT_COUNT - 1)
  assert.match(band[0]!.path, /^M 0\.00 -160\.00 A /)

  for (let i = 1; i < band.length; i++) {
    assert.ok(band[i]!.slot > band[i - 1]!.slot, 'segment colors must advance clockwise')
    assert.ok(band[i]!.path.startsWith('M '), 'every segment is an arc path')
  }
})
