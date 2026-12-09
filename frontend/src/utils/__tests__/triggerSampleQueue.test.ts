import test from 'node:test'
import assert from 'node:assert/strict'
import {
  applyPendingGamepadData,
  queueGamepadData,
  resetInputStateForDeviceChange,
  resetPendingState,
  resetTracking,
  resetTriggerUnique,
  state,
} from '../../composables/useAppState.ts'
import {
  flushTriggerInspectionRenderTick,
  recordTriggerInspectionIngress,
  resetTriggerInspectionStats,
  setTriggerInspectionActive,
  triggerInspectionDroppedSamples,
  triggerInspectionLeftHitCounts,
  triggerInspectionLeftSummary,
  triggerInspectionRightHitCounts,
  triggerInspectionRightSummary,
  triggerInspectionTick,
} from '../../composables/useTriggerInspection.ts'
import { summarizeTriggerHits } from '../../utils/triggerInspection.ts'

test('preserves every trigger sample queued before the next render frame', () => {
  resetPendingState()
  resetTracking()

  queueGamepadData({ type: 'gamepad_data', triggerL: 0, triggerR: 255 })
  queueGamepadData({ type: 'gamepad_data', triggerL: 128, triggerR: 64 })
  queueGamepadData({ type: 'gamepad_data', triggerL: 255, triggerR: 0 })
  applyPendingGamepadData(false, false)

  assert.equal(state.triggerL, 255)
  assert.equal(state.triggerR, 0)
  // 仪表盘"唯一值"直接取自分度命中表：0 / 128 / 255 三个不同值
  assert.equal(state.triggerStepL, 3)
  assert.equal(state.triggerStepR, 3)
})

test('dashboard unique counter and inspector panel share one sample stream', () => {
  resetTracking()
  setTriggerInspectionActive(true)

  // 一个推送包里 4 个左扳机采样、1 个右扳机采样：两处必须算出同一组唯一值
  queueGamepadData({
    type: 'gamepad_data',
    triggerL: 12,
    triggerR: 0,
    triggerBatchL: [10, 11, 11, 12],
    triggerBatchR: [0],
  })
  flushTriggerInspectionRenderTick(1e12)
  applyPendingGamepadData(false, false)

  assert.equal(state.triggerStepL, triggerInspectionLeftSummary.value.unique)
  assert.equal(state.triggerStepR, triggerInspectionRightSummary.value.unique)
  assert.equal(state.triggerStepL, 3)
  assert.equal(state.triggerStepR, 1)

  resetTracking()
  // 重置后两处共用同一份命中表：面板立刻归零，仪表盘在下一个渲染帧读到同一个 0
  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 0, total: 0 })
  assert.deepEqual(triggerInspectionRightSummary.value, { unique: 0, total: 0 })
})

test('device changes discard queued and displayed input from the previous controller', () => {
  queueGamepadData({
    type: 'gamepad_data',
    buttons: 1,
    triggerL: 255,
    leftStick: [{ x: 1, y: -1, t: 1 }],
  })
  resetInputStateForDeviceChange()
  applyPendingGamepadData(false, false)

  assert.equal(state.buttons, 0)
  assert.equal(state.triggerL, 0)
  assert.deepEqual(state.leftStickCurrent, { x: 0, y: 0 })
})

test('records every trigger payload at IPC ingress, before the render frame coalesces them', () => {
  resetPendingState()
  resetTracking()
  resetTriggerInspectionStats()
  setTriggerInspectionActive(true)

  queueGamepadData({ type: 'gamepad_data', triggerL: 1, triggerR: 96 })
  queueGamepadData({ type: 'gamepad_data', triggerL: 1, triggerR: 96 })
  queueGamepadData({ type: 'gamepad_data', triggerL: 230, triggerR: 255 })

  // 渲染帧还没跑，命中表也必须已经完整：这是"不丢包"的唯一保证点
  assert.equal(triggerInspectionLeftHitCounts[1], 2)
  assert.equal(triggerInspectionLeftHitCounts[230], 1)
  assert.equal(triggerInspectionRightHitCounts[96], 2)
  assert.equal(triggerInspectionRightHitCounts[255], 1)

  applyPendingGamepadData(false, false)

  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 2, total: 3 })
  assert.deepEqual(triggerInspectionRightSummary.value, { unique: 2, total: 3 })

  // 暂停后只停记录，不再累加
  setTriggerInspectionActive(false)
  queueGamepadData({ type: 'gamepad_data', triggerL: 7, triggerR: 7 })
  applyPendingGamepadData(false, false)
  assert.equal(triggerInspectionLeftHitCounts[7], 0)
  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 2, total: 3 })

  // 重置后不会把界面上的当前值伪造成一次采样
  resetTriggerInspectionStats()
  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 0, total: 0 })
  assert.deepEqual(triggerInspectionRightSummary.value, { unique: 0, total: 0 })
  assert.equal(triggerInspectionLeftHitCounts[0], 0)
})

test('records every report of a batched payload, not just the newest value', () => {
  resetTriggerInspectionStats()
  setTriggerInspectionActive(true)

  // 一个推送周期内，设备实际走过 4 个中间值，只有最后一个会进入 triggerL
  queueGamepadData({
    type: 'gamepad_data',
    triggerL: 200,
    triggerR: 200,
    triggerBatchL: [10, 11, 12, 200],
    triggerBatchR: [250, 251, 252, 200],
  })
  applyPendingGamepadData(false, false)

  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 4, total: 4 })
  assert.equal(triggerInspectionLeftHitCounts[10], 1)
  assert.equal(triggerInspectionLeftHitCounts[200], 1)
  assert.deepEqual(triggerInspectionRightSummary.value, { unique: 4, total: 4 })
  assert.equal(triggerInspectionRightHitCounts[250], 1)
})

test('an empty batch means "no new samples" and must not fall back to the scalar value', () => {
  resetTriggerInspectionStats()
  setTriggerInspectionActive(true)

  queueGamepadData({
    type: 'gamepad_data',
    triggerL: 77,
    triggerR: 77,
    triggerBatchL: [],
    triggerBatchR: [],
  })
  applyPendingGamepadData(false, false)
  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 0, total: 0 })

  // 没有批次字段的数据源仍按旧口径记录单值（命中表在入站处即已确定，与重绘节拍无关）
  queueGamepadData({ type: 'gamepad_data', triggerL: 77, triggerR: 77 })
  applyPendingGamepadData(false, false)
  assert.equal(triggerInspectionLeftHitCounts[77], 1)
  assert.deepEqual(summarizeTriggerHits(triggerInspectionLeftHitCounts), { unique: 1, total: 1 })
})

test('pending placeholder payloads and overwritten samples are both surfaced honestly', () => {
  resetTriggerInspectionStats()
  setTriggerInspectionActive(true)

  // 数据源尚未产出首帧：0 是占位值，不能当成一次采样
  queueGamepadData({
    type: 'gamepad_data',
    inputPending: true,
    triggerL: 0,
    triggerR: 0,
    triggerBatchL: [0, 0],
    triggerBatchR: [0, 0],
  })
  applyPendingGamepadData(false, false)
  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 0, total: 0 })

  queueGamepadData({
    type: 'gamepad_data',
    triggerL: 5,
    triggerR: 5,
    triggerBatchL: [5],
    triggerBatchR: [5],
    triggerBatchDropped: 9,
  })
  applyPendingGamepadData(false, false)
  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 1, total: 1 })
  assert.equal(triggerInspectionDroppedSamples.value, 9)

  resetTriggerInspectionStats()
  assert.equal(triggerInspectionDroppedSamples.value, 0)
  setTriggerInspectionActive(false)
})

test('inspector view tick is throttled so packets do not repaint the ring per sample', () => {
  resetTriggerInspectionStats()
  setTriggerInspectionActive(true)

  const startTick = triggerInspectionTick.value
  recordTriggerInspectionIngress({ triggerBatchL: [10], triggerBatchR: [20] })
  // 记录本身不推进重绘节拍
  assert.equal(triggerInspectionTick.value, startTick)

  flushTriggerInspectionRenderTick(5000)
  assert.equal(triggerInspectionTick.value, startTick + 1)

  recordTriggerInspectionIngress({ triggerBatchL: [11], triggerBatchR: [21] })
  flushTriggerInspectionRenderTick(5050)
  assert.equal(triggerInspectionTick.value, startTick + 1, 'under 100ms must not repaint')

  flushTriggerInspectionRenderTick(5100)
  assert.equal(triggerInspectionTick.value, startTick + 2)

  // 复位节拍，避免影响同进程内的其他用例
  resetTriggerInspectionStats()
  setTriggerInspectionActive(false)
})

test('dashboard unique counter stays active when inspector panel is paused and supports per-side reset', () => {
  resetPendingState()
  resetTracking()
  setTriggerInspectionActive(false)

  queueGamepadData({
    type: 'gamepad_data',
    triggerL: 20,
    triggerR: 30,
    triggerBatchL: [10, 20],
    triggerBatchR: [30],
  })
  applyPendingGamepadData(false, false)

  // 面板已暂停，不应记录；外侧仪表盘唯一值必须继续检测
  assert.deepEqual(triggerInspectionLeftSummary.value, { unique: 0, total: 0 })
  assert.deepEqual(triggerInspectionRightSummary.value, { unique: 0, total: 0 })
  assert.equal(state.triggerStepL, 2)
  assert.equal(state.triggerStepR, 1)

  // 单独重置左侧唯一值，不影响右侧
  resetTriggerUnique('left')
  assert.equal(state.triggerStepL, 0)
  assert.equal(state.triggerStepR, 1)

  // 重置后继续采集左侧新值，从 0 重新计数
  queueGamepadData({
    type: 'gamepad_data',
    triggerL: 10,
    triggerR: 30,
    triggerBatchL: [10],
    triggerBatchR: [30],
  })
  applyPendingGamepadData(false, false)
  assert.equal(state.triggerStepL, 1)
  assert.equal(state.triggerStepR, 1)

  // 单独重置右侧唯一值
  resetTriggerUnique('right')
  assert.equal(state.triggerStepL, 1)
  assert.equal(state.triggerStepR, 0)

  resetTracking()
})
