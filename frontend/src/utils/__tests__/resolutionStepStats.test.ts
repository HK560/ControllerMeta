import test from 'node:test'
import assert from 'node:assert/strict'

import {
  AxisStepTransitionFilter,
  SlidingStepCounter,
  appendStepFrequencyEvent,
  buildStepFrequencyCountsFromEvents,
  estimateEffectiveStepFromCounts,
  getStepFrequencyCutoffTime,
  incrementStepFrequency,
  isNormalizedBoundaryValue,
  isRawBoundaryValue,
  pruneExpiredStepFrequencyEvents,
  quantizeBitDepth,
  summarizeStepFrequencies,
  stepToFullRangeBitDepth,
} from '../resolutionStepStats.ts'

test('groups normalized deltas into stable precision buckets', () => {
  const counts = new Map()

  incrementStepFrequency(counts, 0.12500001)
  incrementStepFrequency(counts, 0.12500002)
  incrementStepFrequency(counts, 0.25)

  assert.equal(counts.size, 2)
  assert.equal(counts.get(0.125), 2)
  assert.equal(counts.get(0.25), 1)
})

test('estimates effective step from the most frequent bucket', () => {
  const counts = new Map([
    [1, 1],
    [2, 12],
    [3, 8],
    [4, 2],
  ])

  const summary = summarizeStepFrequencies(counts, {
    minOccurrences: 3,
    candidateLimit: 2,
    topBucketCount: 4,
  })

  assert.equal(summary.minStep, 1)
  assert.equal(summary.totalCount, 23)
  assert.equal(summary.effectiveStep, 2)
  assert.equal(summary.weightedEffectiveStep, 2.4)
  assert.deepEqual(
    summary.topBuckets.map((bucket) => ({
      step: bucket.step,
      count: bucket.count,
      usedInEstimate: bucket.usedInEstimate,
    })),
    [
      { step: 2, count: 12, usedInEstimate: true },
      { step: 3, count: 8, usedInEstimate: false },
      { step: 4, count: 2, usedInEstimate: false },
      { step: 1, count: 1, usedInEstimate: false },
    ],
  )
})

test('falls back to the lowest buckets when the sample count is still too small', () => {
  const counts = new Map([
    [0.25, 1],
    [0.5, 1],
  ])

  const summary = summarizeStepFrequencies(counts, {
    minOccurrences: 3,
    candidateLimit: 2,
  })

  assert.equal(summary.minStep, 0.25)
  assert.equal(summary.effectiveStep, 0.25)
  assert.equal(summary.weightedEffectiveStep, 0.375)
  assert.equal(summary.candidateCount, 1)
})

test('sorts the display buckets by frequency descending', () => {
  const counts = new Map([
    [1, 4],
    [2, 11],
    [3, 7],
    [4, 2],
  ])

  const summary = summarizeStepFrequencies(counts, {
    topBucketCount: 4,
  })

  assert.deepEqual(
    summary.topBuckets.map((bucket) => bucket.step),
    [2, 3, 1, 4],
  )
})

test('quantizes estimated bit depth to an integer for display', () => {
  assert.equal(quantizeBitDepth(10.6), 11)
  assert.equal(quantizeBitDepth(10.4), 10)
  assert.equal(quantizeBitDepth(null), 0)
  assert.equal(quantizeBitDepth(Number.POSITIVE_INFINITY), 0)
})

test('converts raw and normalized steps to 16-bit full-scale bit depth', () => {
  assert.equal(
    stepToFullRangeBitDepth(4, { isRawStep: true }).toFixed(2),
    '14.00',
  )
  assert.equal(
    stepToFullRangeBitDepth(2 / 65535).toFixed(2),
    '16.00',
  )
  assert.equal(
    stepToFullRangeBitDepth(65535, { isRawStep: true }).toFixed(2),
    '0.00',
  )
  assert.equal(
    stepToFullRangeBitDepth(0, { isRawStep: true }),
    null,
  )
})

test('uses raw axis value count for protocol-aware raw bit depth estimates', () => {
  assert.equal(
    stepToFullRangeBitDepth(1, { isRawStep: true, rawValueCount: 256 }).toFixed(2),
    '8.00',
  )
  assert.equal(
    stepToFullRangeBitDepth(2, { isRawStep: true, rawValueCount: 256 }).toFixed(2),
    '7.00',
  )
})

test('keeps only recent step events inside the sliding window', () => {
  const counts = new Map<number, number>()
  const events = []

  appendStepFrequencyEvent(events, counts, 1_000, 32, 0)
  appendStepFrequencyEvent(events, counts, 4_000, 32, 0)
  appendStepFrequencyEvent(events, counts, 6_200, 64, 0)

  assert.equal(counts.get(32), 2)
  assert.equal(counts.get(64), 1)

  pruneExpiredStepFrequencyEvents(events, counts, 4_000)

  assert.equal(counts.get(32), 1)
  assert.equal(counts.get(64), 1)
  assert.deepEqual(events.map((event) => ({ t: event.t, step: event.step })), [
    { t: 4_000, step: 32 },
    { t: 6_200, step: 64 },
  ])

  pruneExpiredStepFrequencyEvents(events, counts, 9_500)

  assert.equal(counts.size, 0)
  assert.equal(events.length, 0)
})

test('computes cutoff time from toggle state and selected seconds', () => {
  assert.equal(getStepFrequencyCutoffTime(8_000, true, 5), 3_000)
  assert.equal(getStepFrequencyCutoffTime(8_000, true, 10), 0)
  assert.equal(getStepFrequencyCutoffTime(8_000, false, 5), null)
})

test('rebuilds counts from only the events inside the selected cutoff', () => {
  const counts = buildStepFrequencyCountsFromEvents([
    { t: 1_000, step: 32 },
    { t: 6_000, step: 32 },
    { t: 7_000, step: 64 },
  ], 5_500)

  assert.equal(counts.get(32), 1)
  assert.equal(counts.get(64), 1)
  assert.equal(counts.size, 2)
})

test('SlidingStepCounter handles wrap-around growth and dual-cursor sub-window switching', () => {
  const counter = new SlidingStepCounter(0, 64)

  // Push 100 events (triggers ring-buffer growth across wrap-around after partial prune)
  for (let i = 0; i < 40; i++) {
    counter.push(i * 100, 16)
  }
  // Prune first 20 so retainHead moves to 20
  counter.prune(2_000)
  assert.equal(counter.getActiveSize(), 20)

  // Push 70 more to force wrap-around + grow()
  for (let i = 40; i < 110; i++) {
    counter.push(i * 100, i < 80 ? 16 : 32)
  }
  assert.equal(counter.getRetainedSize(), 90)
  assert.equal(counter.getCounts().get(16), 60)
  assert.equal(counter.getCounts().get(32), 30)

  // Dual-cursor prune: active window >= 7000ms, retain history >= 4000ms
  counter.prune(7_000, 4_000)
  assert.equal(counter.getActiveSize(), 40) // t=7000..10900
  assert.equal(counter.getRetainedSize(), 70) // t=4000..10900
  assert.equal(counter.getCounts().get(16), 10)
  assert.equal(counter.getCounts().get(32), 30)

  // Expand active window back to 5000ms from retained buffer without losing data
  counter.setActiveCutoff(5_000)
  assert.equal(counter.getActiveSize(), 60)
  assert.equal(counter.getCounts().get(16), 30)
  assert.equal(counter.getCounts().get(32), 30)
})

test('AxisStepTransitionFilter rejects boundary clipping and stationary oscillation jitter', () => {
  const filter = new AxisStepTransitionFilter(0)
  const bounds = { min: 0, max: 255 }

  // Stationary jitter (+1 / -1) should produce 0 steps when filterJitter is enabled
  const jitterSeries = [128, 129, 128, 129, 128, 129]
  const jitterAccepted: number[] = []
  for (const v of jitterSeries) {
    const step = filter.push(v, isRawBoundaryValue(v, bounds), { filterJitter: true })
    if (step !== null) jitterAccepted.push(step)
  }
  assert.deepEqual(jitterAccepted, [])

  // Monotonic sweep with zero frames between steps keeps steady steps and drops boundary rail transitions
  filter.reset()
  const sweepSeries = [250, 251, 251, 252, 253, 255, 255, 254, 253, 252]
  const sweepAccepted: number[] = []
  for (const v of sweepSeries) {
    const step = filter.push(v, isRawBoundaryValue(v, bounds), {
      filterBoundary: true,
      filterJitter: true,
    })
    if (step !== null) sweepAccepted.push(step)
  }
  // 250->251 sets dir +1; 251->251 zero; 251->252 (+1 kept); 252->253 (+1 kept);
  // 253->255 touches max boundary (dropped); 255->254 leaves boundary (dropped, sets dir -1);
  // 254->253 (-1 kept); 253->252 (-1 kept)
  assert.deepEqual(sweepAccepted, [1, 1, 1, 1])
  assert.equal(isNormalizedBoundaryValue(0.999), true)
  assert.equal(isNormalizedBoundaryValue(0.99), false)
})

test('mergeAdjacent combines +-1 LSB mapping splits without collapsing 1/2/3 steps or altering raw topBuckets', () => {
  const splitCounts = new Map([
    [256, 90],
    [257, 95],
    [512, 20],
  ])
  const mergedSummary = summarizeStepFrequencies(splitCounts, {
    isRawStep: true,
    mergeAdjacent: true,
    topBucketCount: 3,
  })
  assert.ok(Math.abs(mergedSummary.effectiveStep - 256.5135) < 0.01)
  // Top buckets preserve raw unmerged entries
  assert.deepEqual(
    mergedSummary.topBuckets.map((b) => b.step),
    [257, 256, 512],
  )
  assert.equal(mergedSummary.topBuckets[0].usedInEstimate, true)
  assert.equal(mergedSummary.topBuckets[1].usedInEstimate, true)
  assert.equal(mergedSummary.topBuckets[2].usedInEstimate, false)

  // Low integer steps (1, 2, 3) must NOT be merged together
  const smallCounts = new Map([
    [1, 50],
    [2, 40],
    [3, 10],
  ])
  const smallSummary = summarizeStepFrequencies(smallCounts, {
    isRawStep: true,
    mergeAdjacent: true,
  })
  assert.equal(smallSummary.effectiveStep, 1)
})

test('robustGcd recovers underlying base quantization step under fast sweeps and mapping jitter', () => {
  // Fast 8-bit->16-bit sweep where 512 dominates over 256
  const fast8Bit = new Map([
    [256, 15],
    [512, 45],
    [768, 30],
    [1024, 10],
  ])
  assert.equal(
    estimateEffectiveStepFromCounts(fast8Bit, { isRawStep: true, robustGcd: true }),
    256,
  )

  // Fast 10-bit->16-bit sweep where base step 64 never even appeared directly
  const fast10Bit = new Map([
    [128, 40],
    [192, 35],
    [256, 25],
  ])
  assert.equal(
    estimateEffectiveStepFromCounts(fast10Bit, { isRawStep: true, robustGcd: true }),
    64,
  )

  // Fast 12-bit native sweep (2, 3, 4 -> base step 1)
  const fast12Bit = new Map([
    [2, 35],
    [3, 30],
    [4, 25],
  ])
  assert.equal(
    estimateEffectiveStepFromCounts(fast12Bit, { isRawStep: true, robustGcd: true }),
    1,
  )

  // Mapping jitter (256/257/513/770) must NOT collapse to 1 via naive Euclidean GCD
  const jittered8Bit = new Map([
    [256, 90],
    [257, 95],
    [513, 30],
    [770, 20],
  ])
  const est = estimateEffectiveStepFromCounts(jittered8Bit, {
    isRawStep: true,
    mergeAdjacent: true,
    robustGcd: true,
  })
  assert.ok(est >= 255.5 && est <= 257.5, `expected ~256.5, got ${est}`)

  // Single bucket must not over-divide
  const single = new Map([[256, 100]])
  assert.equal(
    estimateEffectiveStepFromCounts(single, { isRawStep: true, robustGcd: true }),
    256,
  )
})
