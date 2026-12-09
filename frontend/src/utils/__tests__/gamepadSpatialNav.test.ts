import { test } from 'node:test'
import assert from 'node:assert/strict'
import { findSpatialCandidate, type Direction } from '../useGamepadNav.ts'

// Helper to create mock HTMLElements with getBoundingClientRect
function createMockEl(rect: { left: number; top: number; width: number; height: number }, id = ''): HTMLElement {
  const el = {
    id,
    getBoundingClientRect: () => ({
      left: rect.left,
      top: rect.top,
      width: rect.width,
      height: rect.height,
      right: rect.left + rect.width,
      bottom: rect.top + rect.height,
      x: rect.left,
      y: rect.top,
      toJSON: () => {},
    }),
  } as unknown as HTMLElement
  return el
}

test('findSpatialCandidate correctly navigates horizontal row of elements', () => {
  // Simulating RubberSegment items: left button at x=100, right button at x=200 on same row (y=50)
  const btn1 = createMockEl({ left: 100, top: 50, width: 80, height: 36 }, 'btn1')
  const btn2 = createMockEl({ left: 190, top: 50, width: 80, height: 36 }, 'btn2')
  const btn3 = createMockEl({ left: 280, top: 50, width: 80, height: 36 }, 'btn3')
  const candidates = [btn1, btn2, btn3]

  // From btn1 to right -> btn2
  const nextR1 = findSpatialCandidate(btn1, 'right', candidates)
  assert.equal(nextR1, btn2)

  // From btn2 to right -> btn3
  const nextR2 = findSpatialCandidate(btn2, 'right', candidates)
  assert.equal(nextR2, btn3)

  // From btn3 to right -> null (boundary reached)
  const nextR3 = findSpatialCandidate(btn3, 'right', candidates)
  assert.equal(nextR3, null)

  // From btn3 to left -> btn2
  const nextL3 = findSpatialCandidate(btn3, 'left', candidates)
  assert.equal(nextL3, btn2)

  // From btn2 to left -> btn1
  const nextL2 = findSpatialCandidate(btn2, 'left', candidates)
  assert.equal(nextL2, btn1)

  // From btn1 to left -> null (boundary reached, which triggers switchZone to sidebar in useGamepadNav)
  const nextL1 = findSpatialCandidate(btn1, 'left', candidates)
  assert.equal(nextL1, null)
})

test('findSpatialCandidate correctly navigates vertical column and grid layout', () => {
  // Row 1
  const r1c1 = createMockEl({ left: 100, top: 50, width: 100, height: 40 }, 'r1c1')
  const r1c2 = createMockEl({ left: 220, top: 50, width: 100, height: 40 }, 'r1c2')
  // Row 2
  const r2c1 = createMockEl({ left: 100, top: 120, width: 100, height: 40 }, 'r2c1')
  const r2c2 = createMockEl({ left: 220, top: 120, width: 100, height: 40 }, 'r2c2')

  const candidates = [r1c1, r1c2, r2c1, r2c2]

  // Down from r1c1 should prefer aligned r2c1
  const downFromR1C1 = findSpatialCandidate(r1c1, 'down', candidates)
  assert.equal(downFromR1C1, r2c1)

  // Down from r1c2 should prefer aligned r2c2
  const downFromR1C2 = findSpatialCandidate(r1c2, 'down', candidates)
  assert.equal(downFromR1C2, r2c2)

  // Up from r2c1 should prefer aligned r1c1
  const upFromR2C1 = findSpatialCandidate(r2c1, 'up', candidates)
  assert.equal(upFromR2C1, r1c1)

  // Up from r1c1 should return null (top boundary)
  const upFromR1C1 = findSpatialCandidate(r1c1, 'up', candidates)
  assert.equal(upFromR1C1, null)

  // Down from r2c1 should return null (bottom boundary)
  const downFromR2C1 = findSpatialCandidate(r2c1, 'down', candidates)
  assert.equal(downFromR2C1, null)
})

test('findSpatialCandidate ignores zero-size elements and handles slight vertical misalignment in rows', () => {
  // item1 at y=50, item2 slightly offset at y=54, both height 36 (they overlap vertically by 32px)
  const item1 = createMockEl({ left: 10, top: 50, width: 60, height: 36 }, 'item1')
  const zeroEl = createMockEl({ left: 75, top: 50, width: 0, height: 0 }, 'zeroEl')
  const item2 = createMockEl({ left: 80, top: 54, width: 60, height: 36 }, 'item2')

  const candidates = [item1, zeroEl, item2]

  const nextR = findSpatialCandidate(item1, 'right', candidates)
  assert.equal(nextR, item2, 'Must skip zero-size element and pick item2 despite slight vertical difference')

  const nextL = findSpatialCandidate(item2, 'left', candidates)
  assert.equal(nextL, item1, 'Must navigate back from item2 to item1')
})

