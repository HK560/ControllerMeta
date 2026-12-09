import test from 'node:test'
import assert from 'node:assert/strict'

import {
  StickStepWindowTracker,
  formatStickStepBadge,
  formatStickStepPercent,
  formatStickStepValue,
  resolveStickStepOverlayOptions,
} from '../stickStepOverlay.ts'

test('resolves sensible defaults when no query params are provided', () => {
  const options = resolveStickStepOverlayOptions('http://localhost:24560/#stick-step-overlay')

  assert.equal(options.stick, 'left')
  assert.equal(options.axis, 'xy')
  assert.equal(options.timeWindowSec, 5)
  assert.equal(options.topCount, 3)
  assert.equal(options.source, 'auto')
  assert.equal(options.showBits, false)
  assert.equal(options.showCount, true)
  assert.equal(options.showUnique, false)
  assert.equal(options.showRibbon, true)
  assert.equal(options.showHeader, true)
  assert.equal(options.showFooter, false)
  assert.equal(options.holdLast, false)
  assert.equal(options.transparentBg, false)
  assert.equal(options.percentDecimals, 1)
})

test('parses axis shorthands, window, top count, source, hold, and visibility flags', () => {
  const options = resolveStickStepOverlayOptions(
    'http://localhost:24560/#stick-step-overlay?rx&window=10&top=4&source=norm&bits=1&count=0&unique=1&bar=0&header=0&footer=1&hold=1&bg=transparent&decimals=0',
  )

  assert.equal(options.stick, 'right')
  assert.equal(options.axis, 'x')
  assert.equal(options.timeWindowSec, 10)
  assert.equal(options.topCount, 4)
  assert.equal(options.source, 'norm')
  assert.equal(options.showBits, true)
  assert.equal(options.showCount, false)
  assert.equal(options.showUnique, true)
  assert.equal(options.showRibbon, false)
  assert.equal(options.showHeader, false)
  assert.equal(options.showFooter, true)
  assert.equal(options.holdLast, true)
  assert.equal(options.transparentBg, true)
  assert.equal(options.percentDecimals, 0)
})

test('clamps extreme parameters safely', () => {
  const options = resolveStickStepOverlayOptions(
    'http://localhost:24560/#stick-step-overlay?r&window=999&top=99&decimals=9',
  )

  assert.equal(options.stick, 'right')
  assert.equal(options.axis, 'xy')
  assert.equal(options.timeWindowSec, 30)
  assert.equal(options.topCount, 5)
  assert.equal(options.percentDecimals, 2)
})

test('tracks sliding window step distribution, top buckets, and other remainder', () => {
  const options = resolveStickStepOverlayOptions('http://localhost:24560/#stick-step-overlay?lx&window=2&top=2')
  const tracker = new StickStepWindowTracker(options)

  // Raw steps: +1 (x5), +2 (x3), +4 (x2) => total 10 events
  const rawSeries = [100, 101, 102, 103, 104, 105, 107, 109, 111, 115, 119]
  const batch = rawSeries.map((rawX) => ({
    x: rawX / 32768,
    y: 0,
    rawX,
    rawY: 0,
    t: 0,
  }))

  tracker.pushBatch(batch, 1000)
  const snap = tracker.getSnapshot(1000, 65536)

  assert.equal(snap.activeSource, 'raw')
  assert.equal(snap.totalCount, 10)
  assert.equal(snap.uniqueStepCount, 3)
  assert.equal(snap.topBuckets.length, 2)
  assert.equal(snap.topBuckets[0].step, 1)
  assert.equal(snap.topBuckets[0].count, 5)
  assert.equal(snap.topBuckets[0].percentLabel, '50.0%')
  assert.equal(snap.topBuckets[1].step, 2)
  assert.equal(snap.topBuckets[1].count, 3)
  assert.equal(snap.topBuckets[1].percentLabel, '30.0%')
  assert.equal(snap.otherCount, 2)
  assert.equal(snap.otherStepCount, 1)
  assert.ok(Math.abs(snap.otherRatio - 0.2) < 1e-6)

  // After window expires (2s -> at 3500ms all events < 1500ms expire)
  const expired = tracker.getSnapshot(3500, 65536)
  assert.equal(expired.totalCount, 0)
  assert.equal(expired.uniqueStepCount, 0)
  assert.equal(expired.topBuckets.length, 0)
  assert.equal(expired.isHolding, false)
})

test('dynamically updates uniqueStepCount as old step buckets slide out of the window', () => {
  const options = resolveStickStepOverlayOptions('http://localhost:24560/#stick-step-overlay?lx&window=2')
  const tracker = new StickStepWindowTracker(options)

  // t=1000ms: steps 16 and 32
  tracker.pushBatch([
    { x: 0, y: 0, rawX: 0, rawY: 0, t: 0 },
    { x: 0.001, y: 0, rawX: 16, rawY: 0, t: 0 },
    { x: 0.003, y: 0, rawX: 48, rawY: 0, t: 0 },
  ], 1000)

  // t=2200ms: only step 16 continues
  tracker.pushBatch([
    { x: 0.004, y: 0, rawX: 64, rawY: 0, t: 0 },
    { x: 0.005, y: 0, rawX: 80, rawY: 0, t: 0 },
  ], 2200)

  const snapAt2200 = tracker.getSnapshot(2200, 65536)
  assert.equal(snapAt2200.uniqueStepCount, 2)
  assert.equal(snapAt2200.topBuckets[0].count, 3)

  // At t=3200ms (cutoff=1200ms): t=1000ms batch (including step 32 and one 16) expires, leaving two 16s
  const snapAt3200 = tracker.getSnapshot(3200, 65536)
  assert.equal(snapAt3200.uniqueStepCount, 1)
  assert.equal(snapAt3200.topBuckets[0].step, 16)
  assert.equal(snapAt3200.topBuckets[0].count, 2)
})

test('supports holdLast mode when sliding window expires', () => {
  const options = resolveStickStepOverlayOptions('http://localhost:24560/#stick-step-overlay?lx&window=2&hold=1')
  const tracker = new StickStepWindowTracker(options)

  tracker.pushBatch([
    { x: 0, y: 0, rawX: 0, rawY: 0, t: 0 },
    { x: 0.01, y: 0, rawX: 256, rawY: 0, t: 0 },
    { x: 0.02, y: 0, rawX: 512, rawY: 0, t: 0 },
  ], 1000)

  const live = tracker.getSnapshot(1000, 65536)
  assert.equal(live.totalCount, 2)
  assert.equal(live.isHolding, false)

  const held = tracker.getSnapshot(5000, 65536)
  assert.equal(held.totalCount, 2)
  assert.equal(held.isHolding, true)
  assert.equal(held.topBuckets[0].step, 256)
})

test('formats step labels, percentages, and stick-axis badges cleanly', () => {
  assert.equal(formatStickStepValue(256, true), '256')
  assert.equal(formatStickStepValue(0.003906, false), '0.00391')
  assert.equal(formatStickStepValue(0.000031, false), '0.000031')
  assert.equal(formatStickStepPercent(0.6423, 1), '64.2%')
  assert.equal(formatStickStepPercent(0.6423, 0), '64%')
  assert.equal(formatStickStepBadge('left', 'xy'), 'LS / XY')
  assert.equal(formatStickStepBadge('right', 'x'), 'RS / X')
})

test('supports optional algorithm switches (gcd, merge, clip, dejitter) in StickStepWindowTracker', () => {
  const options = resolveStickStepOverlayOptions(
    'http://localhost:24560/#stick-step-overlay?lx&window=5&gcd=1&merge=1&clip=1&dejitter=1',
  )
  assert.equal(options.robustGcd, true)
  assert.equal(options.mergeAdjacent, true)
  assert.equal(options.filterBoundary, true)
  assert.equal(options.filterJitter, true)

  const tracker = new StickStepWindowTracker(options)

  // Feed stationary +-1 jitter first -> should be completely filtered by dejitter
  tracker.pushBatch(
    [1000, 1001, 1000, 1001, 1000].map((rawX) => ({
      x: rawX / 32768,
      y: 0,
      rawX,
      rawY: 0,
      t: 0,
    })),
    1000,
    { x: { min: 0, max: 65535 } },
  )
  assert.equal(tracker.getSnapshot(1000, 65536).totalCount, 0)

  // Feed fast monotonic sweep: first +512 reverses direction (-1 -> +1) and is dropped by dejitter,
  // leaving 4x +512 and 3x +768, plus a saturated endpoint rail jump to 65535
  const sweepRaw = [1000, 1512, 2024, 2536, 3048, 3560, 4328, 5096, 5864, 65535]
  tracker.pushBatch(
    sweepRaw.map((rawX, idx) => ({
      x: rawX === 65535 ? 1.0 : rawX / 65535,
      y: 0,
      rawX,
      rawY: 0,
      t: 1_000_000 + idx * 1000,
    })),
    1200,
    { x: { min: 0, max: 65535 } },
  )
  const snap = tracker.getSnapshot(1200, 65536)
  // Top buckets reflect raw observed harmonics (4x 512 & 3x 768), endpoint residual is filtered out
  assert.equal(snap.totalCount, 7)
  assert.equal(snap.topBuckets[0].step, 512)
  assert.equal(snap.topBuckets[0].count, 4)
  assert.equal(snap.topBuckets[1].step, 768)
  assert.equal(snap.topBuckets[1].count, 3)
  // Robust GCD recovers base quantization step 256 (8 bits)
  assert.equal(snap.effectiveStep, 256)
  assert.equal(snap.effectiveBitDepth?.toFixed(1), '8.0')
})
