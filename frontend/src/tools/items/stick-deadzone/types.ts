/**
 * 摇杆内死区测量小工具（stick-deadzone）核心类型与常量定义
 */

export type StickSide = 'left' | 'right'

export type DirectionCount = 4 | 8 | 12

export type SequenceMode = 'round-robin' | 'per-direction'

export type DeadzonePhase =
  | 'idle'
  | 'pull_out'
  | 'hold_outer'
  | 'wait_release'
  | 'settling'
  | 'paused_disconnected'
  | 'completed'

export interface Point2D {
  x: number
  y: number
}

export interface TimedStickInput {
  x: number
  y: number
  t: number
}

export interface DeadzoneSettings {
  stick: StickSide
  directionCount: DirectionCount
  repeatsPerDirection: number
  sequenceMode: SequenceMode
  outerThreshold: number
  settleDurationMs: number
  stabilityRadius: number
  settleSpikeTolerance: number
  settleTimeoutMs: number
  safetyMargin: number
  showAxialBox: boolean
  showTrail: boolean
}

export const DEADZONE_SETTINGS_STORAGE_KEY = 'cm_tool_stick_deadzone_settings_v1'

export const DEFAULT_DEADZONE_SETTINGS: Readonly<DeadzoneSettings> = Object.freeze({
  stick: 'left',
  directionCount: 8,
  repeatsPerDirection: 2,
  sequenceMode: 'round-robin',
  outerThreshold: 0.9,
  settleDurationMs: 400,
  stabilityRadius: 0.012,
  settleSpikeTolerance: 0.05,
  settleTimeoutMs: 0,
  safetyMargin: 0.005,
  showAxialBox: true,
  showTrail: true,
})

/** 状态机内部固定工程参数 */
export const ENGINE_CONSTANTS = Object.freeze({
  /** 外圈防扫过最小保持时长 (ms) */
  holdDurationMs: 120,
  /** 保持外圈的半径退出迟滞 */
  holdRadiusHysteresis: 0.05,
  /** 保持外圈的角度退出迟滞 (度) */
  holdAngleHysteresisDeg: 3,
  /** 判定用户已释放进入回中区域的半径阈值 */
  releaseThreshold: 0.5,
})

export interface DirectionSpec {
  index: number
  /** 标准数学角（度）：90 = 正上 (12点)，0 = 正右 (3点)，270 = 正下 (6点)，180 = 正左 (9点) */
  angleDeg: number
  /** 对应表盘时钟标签（如 12:00 / 1:30 / 3:00） */
  clockLabel: string
  /** 方向 i18n 键后缀（如 dir_n / dir_ne / dir_clock_1） */
  labelKey: string
  unitX: number
  unitY: number
  toleranceDeg: number
  /** 用于特写图散点与明细表的区分色 */
  color: string
}

export interface TestStep {
  stepIndex: number
  directionIndex: number
  roundIndex: number
  targetAngleDeg: number
  toleranceDeg: number
}

export interface DeadzoneSample {
  id: number
  directionIndex: number
  roundIndex: number
  targetAngleDeg: number
  x: number
  y: number
  r: number
  timestampMs: number
  peakOuterRadius: number
}

export interface DirectionStats {
  directionIndex: number
  angleDeg: number
  completedCount: number
  targetCount: number
  rMax: number
  rAvg: number
  meanX: number
  meanY: number
}

export interface CentroidMetrics {
  x: number
  y: number
  offset: number
  angleDeg: number
  spreadRadius: number
}

export interface DeadzoneSummary {
  sampleCount: number
  rMax: number
  rRecommended: number
  rAvg: number
  rP95: number
  centroid: CentroidMetrics
  axialX: number
  axialY: number
  convexHull: Point2D[]
  hullArea: number
  directions: DirectionStats[]
}

export interface DeadzoneSessionSnapshot {
  phase: DeadzonePhase
  currentStepIndex: number
  totalSteps: number
  currentStep: TestStep | null
  /** hold_outer 阶段保持进度 0..1 */
  holdProgress: number
  /** settling 阶段稳定收敛进度 0..1 */
  settleProgress: number
  /** 当前中心区实时抖动半径（P95，非中心区或样本不足时为 0） */
  liveJitterRadius: number
  /** 本次进入 settling 以来累计停留毫秒数 */
  settlingElapsedMs: number
  inTargetSector: boolean
  inOuterRing: boolean
  lastPoint: Point2D
  lastRadius: number
  samples: DeadzoneSample[]
  lastCapturedSampleId: number | null
}

export interface DeadzoneDeviceMeta {
  id: string
  name: string
  dataSource: string
}

export interface DeadzoneReportJson {
  schemaVersion: 1
  tool: 'stick-deadzone'
  generatedAt: string
  device: DeadzoneDeviceMeta
  settings: DeadzoneSettings
  summary: {
    sampleCount: number
    rMax: number
    rRecommended: number
    rAvg: number
    rP95: number
    centroid: CentroidMetrics
    axial: {
      x: number
      y: number
    }
    hullArea: number
  }
  convexHull: Point2D[]
  directions: Array<{
    index: number
    angleDeg: number
    count: number
    targetCount: number
    rMax: number
    rAvg: number
    meanX: number
    meanY: number
  }>
  samples: Array<{
    id: number
    directionIndex: number
    roundIndex: number
    targetAngleDeg: number
    x: number
    y: number
    r: number
    timestampMs: number
    peakOuterRadius: number
  }>
}
