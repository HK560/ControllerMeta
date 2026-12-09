/**
 * useTriggerInspection.ts
 * 扳机 256 分度检测的运行时状态。
 *
 * 设计要点：
 * 1. 记录发生在 IPC 入站路径（见 `queueGamepadData`），而不是渲染帧里：同一帧到达的多个推送包、
 *    以及单个包里的 `triggerBatchL/R` 全部元素都会被逐条累加，不会被 requestAnimationFrame 合并。
 * 2. 派生值（独立值数、采样数、平均采样率）统一由命中表重算，不存在与实际记录漂移的独立计数器。
 * 3. 命中表是可变 TypedArray，靠 `triggerInspectionTick` 让 Vue 重新派生；该节拍按最长
 *    `TRIGGER_INSPECTION_RENDER_INTERVAL_MS` 一次推进，避免每个推送包都触发 512 条 SVG 重绘。
 */

import { ref } from 'vue'
import {
  TRIGGER_SLOT_COUNT,
  clampTriggerSlotIndex,
  recordTriggerSample,
  summarizeTriggerHits,
  type TriggerHitSummary,
} from '../utils/triggerInspection.ts'

/**
 * 面板是否正在记录。仅控制高级扳机分度检测面板的记录与采样率统计，
 * 不影响外侧仪表盘"唯一值"的持续检测。
 */
export const triggerInspectionActive = ref(true)
/** 视图重绘节拍：命中表内容变化后由它驱动派生值刷新 */
export const triggerInspectionTick = ref(0)
export const triggerInspectionLeftHitCounts = new Uint32Array(TRIGGER_SLOT_COUNT)
export const triggerInspectionRightHitCounts = new Uint32Array(TRIGGER_SLOT_COUNT)
export const triggerInspectionLeftSummary = ref<TriggerHitSummary>({ unique: 0, total: 0 })
export const triggerInspectionRightSummary = ref<TriggerHitSummary>({ unique: 0, total: 0 })
/** 外侧仪表盘持续检测用的独立命中位图与唯一值计数，始终保持记录不受面板暂停影响 */
const dashboardTriggerLeftHits = new Uint8Array(TRIGGER_SLOT_COUNT)
const dashboardTriggerRightHits = new Uint8Array(TRIGGER_SLOT_COUNT)
export const dashboardTriggerLeftUnique = ref(0)
export const dashboardTriggerRightUnique = ref(0)
/** 最近一次采样窗口的平均采样率 (Hz)，用于和 `state.reportRate` 对照判断是否欠采样 */
export const triggerInspectionSampleRate = ref(0)
/** 后端因推送积压覆盖掉的样本数累计（正常为 0，非 0 说明这段时间的中间值没记全） */
export const triggerInspectionDroppedSamples = ref(0)

/** 一次推送包中与扳机采样有关的最小字段集 */
export interface TriggerInspectionIngressPayload {
  triggerL?: number
  triggerR?: number
  /** 本推送周期内观测到的全部扳机值（0-255）；存在即代表该数据源支持按报文记录 */
  triggerBatchL?: readonly number[]
  triggerBatchR?: readonly number[]
  triggerBatchDropped?: number
  /** 占位包（数据源尚未产出首帧），不得计入采样 */
  inputPending?: boolean
}

/** 视图重绘的最大频率（10Hz 足够人眼读累积值，同时让 512 条 SVG 只按此节拍重放） */
const TRIGGER_INSPECTION_RENDER_INTERVAL_MS = 100
/** 采样率统计窗口：至少累计 1s 才输出一次，避免瞬时抖动 */
const TRIGGER_INSPECTION_RATE_WINDOW_MS = 1000

let rateWindowStartMs = 0
let rateWindowSamples = 0
let pendingRender = false
let lastRenderMs = Number.NEGATIVE_INFINITY

function nowMs(): number {
  return typeof performance !== 'undefined' ? performance.now() : Date.now()
}

function refreshDerivedState(currentMs: number): void {
  const left = summarizeTriggerHits(triggerInspectionLeftHitCounts)
  const right = summarizeTriggerHits(triggerInspectionRightHitCounts)
  triggerInspectionLeftSummary.value = left
  triggerInspectionRightSummary.value = right

  if (rateWindowStartMs === 0) {
    rateWindowStartMs = currentMs
    return
  }
  const elapsedMs = currentMs - rateWindowStartMs
  if (elapsedMs < TRIGGER_INSPECTION_RATE_WINDOW_MS) return

  triggerInspectionSampleRate.value = Math.round((rateWindowSamples * 1000) / elapsedMs)
  rateWindowStartMs = currentMs
  rateWindowSamples = 0
}

/** 开始记录时立即重绘一次；暂停时只停记录，不清理已有结果 */
export function setTriggerInspectionActive(active: boolean): void {
  if (triggerInspectionActive.value === active) return
  triggerInspectionActive.value = active
  if (active) {
    pendingRender = true
    lastRenderMs = Number.NEGATIVE_INFINITY
  }
}

/** 清空面板分度统计结果（保留实时值显示与外侧仪表盘唯一值） */
export function resetTriggerInspectionStats(): void {
  triggerInspectionLeftHitCounts.fill(0)
  triggerInspectionRightHitCounts.fill(0)
  triggerInspectionLeftSummary.value = { unique: 0, total: 0 }
  triggerInspectionRightSummary.value = { unique: 0, total: 0 }
  triggerInspectionSampleRate.value = 0
  triggerInspectionDroppedSamples.value = 0
  rateWindowStartMs = 0
  rateWindowSamples = 0
  pendingRender = false
  lastRenderMs = Number.NEGATIVE_INFINITY
  triggerInspectionTick.value++
}

/** 重置外侧仪表盘的扳机唯一值计数（可按左/右单独重置，不传则两侧都重置） */
export function resetDashboardTriggerUnique(side?: 'left' | 'right'): void {
  if (!side || side === 'left') {
    dashboardTriggerLeftHits.fill(0)
    dashboardTriggerLeftUnique.value = 0
  }
  if (!side || side === 'right') {
    dashboardTriggerRightHits.fill(0)
    dashboardTriggerRightUnique.value = 0
  }
}

function recordDashboardTriggerSample(side: 'left' | 'right', value: number): void {
  const slot = clampTriggerSlotIndex(value)
  if (side === 'left') {
    if (dashboardTriggerLeftHits[slot] === 0) {
      dashboardTriggerLeftHits[slot] = 1
      dashboardTriggerLeftUnique.value++
    }
    return
  }
  if (dashboardTriggerRightHits[slot] === 0) {
    dashboardTriggerRightHits[slot] = 1
    dashboardTriggerRightUnique.value++
  }
}

/**
 * 在 IPC 入站处记录一次推送包中的扳机值。
 *
 * 优先级：`triggerBatchL/R`（逐报文数组）> 单值 `triggerL/R`（向后兼容）。
 * 数组存在时**只**记录数组元素：空数组代表本周期没有新样本，不能退回记录单值，
 * 否则同一个值会被重复计数。
 * 外侧仪表盘唯一值始终记录，不受面板暂停状态影响。
 */
export function recordTriggerInspectionIngress(payload: TriggerInspectionIngressPayload): void {
  if (payload.inputPending) return

  const inspectionActive = triggerInspectionActive.value

  if (inspectionActive) {
    const dropped = payload.triggerBatchDropped
    if (typeof dropped === 'number' && dropped > 0) {
      triggerInspectionDroppedSamples.value += dropped
      pendingRender = true
    }
  }

  const batchL = payload.triggerBatchL
  const batchR = payload.triggerBatchR
  if (Array.isArray(batchL) || Array.isArray(batchR)) {
    let recorded = false
    if (Array.isArray(batchL)) {
      for (const value of batchL) {
        if (!Number.isFinite(value)) continue
        recordDashboardTriggerSample('left', value)
        if (inspectionActive) {
          recordTriggerSample(triggerInspectionLeftHitCounts, value)
          rateWindowSamples++
          recorded = true
        }
      }
    }
    if (Array.isArray(batchR)) {
      for (const value of batchR) {
        if (!Number.isFinite(value)) continue
        recordDashboardTriggerSample('right', value)
        if (inspectionActive) {
          recordTriggerSample(triggerInspectionRightHitCounts, value)
          recorded = true
        }
      }
    }
    // 空批次 = 本周期没有新样本：既不能退回记录单值，也不必触发重绘
    if (recorded) pendingRender = true
    return
  }

  // 兼容路径：数据源尚未提供批次时，一个推送包算一个样本
  if (typeof payload.triggerL === 'number' && Number.isFinite(payload.triggerL)) {
    recordDashboardTriggerSample('left', payload.triggerL)
    if (inspectionActive) {
      recordTriggerSample(triggerInspectionLeftHitCounts, payload.triggerL)
      rateWindowSamples++
      pendingRender = true
    }
  }
  if (typeof payload.triggerR === 'number' && Number.isFinite(payload.triggerR)) {
    recordDashboardTriggerSample('right', payload.triggerR)
    if (inspectionActive) {
      recordTriggerSample(triggerInspectionRightHitCounts, payload.triggerR)
      pendingRender = true
    }
  }
}

/**
 * 由渲染帧调用：有新的记录且距离上次重绘达到节拍间隔时推进一次，顺带重算派生值。
 */
export function flushTriggerInspectionRenderTick(currentMs: number): void {
  if (!pendingRender) return
  if (currentMs - lastRenderMs < TRIGGER_INSPECTION_RENDER_INTERVAL_MS) return
  pendingRender = false
  lastRenderMs = currentMs
  refreshDerivedState(currentMs)
  triggerInspectionTick.value++
}
