/**
 * EZVG 震动文件解析与回放计算工具
 * 兼容 EZVG v1 (format: "ezvg-rumble") 导出的震动轨迹文件。
 *
 * v1 协议只定义了双主电机（large/small）。Xbox One / Xbox Series 的
 * 独立扳机震动（impulse trigger）在 EZVG 录制链路里不属于协议字段，
 * 因此这里把它们作为**可选扩展通道**读取：
 *   - left_trigger / right_trigger（等价别名 trigger_left / trigger_right）
 *   - 取值范围 0~255，与主电机一致
 * 缺失这些字段时按 0 处理，行为与旧版双通道完全一致。
 *
 * 关于 `source` 与 `provenance` 的分工（与 EZVG schema 一致）：
 *   - `source` 是闭合枚举，只表达**通道形态**（两马达 / 四马达），当前只有
 *     `vigem-x360-notification` 与 `hidmaestro-four-motor-feedback` 两个取值；
 *   - 数据究竟是硬件录制还是遥测重构，写在 `capture.provenance`，这里原样透出为
 *     `EzvgClip.provenance`，界面以 tooltip 展示，禁止用 `source` 推断真实性。
 */

/** 双主电机（旧版 v1 字段）。 */
export interface EzvgMotors {
  large_motor: number // 0 ~ 255 (大电机/低频/左马达)
  small_motor: number // 0 ~ 255 (小电机/高频/右马达)
}

/** 事件条目；扳机通道为可选扩展字段。 */
export interface EzvgEvent extends EzvgMotors {
  t_us: number // 时间戳，微秒 (1s = 1,000,000 us)
  left_trigger?: number
  right_trigger?: number
}

/** 解析后的四通道快照；扳机通道恒为数字，便于回放直接使用。 */
export interface EzvgChannels extends EzvgMotors {
  left_trigger: number
  right_trigger: number
}

/**
 * 发往后端的一帧震动指令（0~65535）。
 * triggerLeft/triggerRight 缺省表示「沿用旧的联动行为」，
 * 后端会退化为扳机跟随主电机。
 */
export interface RumbleFrame {
  left: number
  right: number
  triggerLeft?: number
  triggerRight?: number
}

export interface EzvgClip {
  id: string
  format: string
  version: number
  name: string
  source?: string
  time_unit?: string
  amplitude_max?: number
  duration_us: number
  initial_state: EzvgChannels
  events: EzvgEvent[]
  /** 文件是否携带扳机通道扩展字段。 */
  hasTrigger: boolean
  /** 抓包侧自述（`capture.provenance`）：说明数据是录制还是重构。 */
  provenance?: string
  isPreset?: boolean
}

const GAMEPAD_RUMBLE_MAX = 65535
const BYTE_TO_GAMEPAD_RUMBLE_SCALE = 257

const clampByte = (value: unknown): number | undefined => {
  if (typeof value !== 'number' || !Number.isFinite(value)) return undefined
  return Math.max(0, Math.min(255, Math.round(value)))
}

function toGamepadRumbleValue(byteValue: number): number {
  return Math.min(
    GAMEPAD_RUMBLE_MAX,
    Math.max(0, Math.round(byteValue * BYTE_TO_GAMEPAD_RUMBLE_SCALE))
  )
}

/** 读取扳机通道，兼容两种命名。 */
function readTrigger(source: any, primary: string, alias: string): number | undefined {
  if (!source || typeof source !== 'object') return undefined
  return clampByte(source[primary]) ?? clampByte(source[alias])
}

/**
 * 解析并校验 EZVG 震动文件 JSON 内容
 */
export function parseEzvgRumbleClip(raw: unknown, customId?: string): EzvgClip {
  let data: any = raw
  if (typeof raw === 'string') {
    try {
      data = JSON.parse(raw)
    } catch {
      throw new Error('Invalid JSON format')
    }
  }

  if (!data || typeof data !== 'object') {
    throw new Error('Rumble file must be a JSON object')
  }

  // 校验必须的 events 数组
  if (!Array.isArray(data.events)) {
    throw new Error('Rumble file must contain an events array')
  }

  const rawEvents = data.events
  const staged: EzvgEvent[] = []

  let triggerPresent = false

  for (let i = 0; i < rawEvents.length; i++) {
    const ev = rawEvents[i]
    if (!ev || typeof ev !== 'object') continue

    const t_us = typeof ev.t_us === 'number' && Number.isFinite(ev.t_us) ? Math.max(0, Math.round(ev.t_us)) : 0
    const large_motor = clampByte(ev.large_motor) ?? 0
    const small_motor = clampByte(ev.small_motor) ?? 0
    const left_trigger = readTrigger(ev, 'left_trigger', 'trigger_left')
    const right_trigger = readTrigger(ev, 'right_trigger', 'trigger_right')
    if (left_trigger !== undefined || right_trigger !== undefined) triggerPresent = true

    staged.push({ t_us, large_motor, small_motor, left_trigger, right_trigger })
  }

  // 按时间戳排序以保证阶跃采样单调性
  staged.sort((a, b) => a.t_us - b.t_us)

  const initialLeft = readTrigger(data.initial_state, 'left_trigger', 'trigger_left')
  const initialRight = readTrigger(data.initial_state, 'right_trigger', 'trigger_right')
  if (initialLeft !== undefined || initialRight !== undefined) triggerPresent = true

  const initial_state: EzvgChannels = {
    large_motor: clampByte(data.initial_state?.large_motor) ?? 0,
    small_motor: clampByte(data.initial_state?.small_motor) ?? 0,
    left_trigger: initialLeft ?? 0,
    right_trigger: initialRight ?? 0
  }

  /*
   * 扳机通道可能是稀疏的（只有变化帧才写）。这里按「保持上一有效值」补密，
   * 与阶梯采样语义一致；主电机字段在 v1 中恒存在，保持原值。
   */
  let lastLeftTrig = initial_state.left_trigger
  let lastRightTrig = initial_state.right_trigger

  const events: EzvgEvent[] = staged.map(ev => {
    if (ev.left_trigger !== undefined) lastLeftTrig = ev.left_trigger
    if (ev.right_trigger !== undefined) lastRightTrig = ev.right_trigger
    const dense: EzvgEvent = {
      t_us: ev.t_us,
      large_motor: ev.large_motor,
      small_motor: ev.small_motor
    }
    if (triggerPresent) {
      dense.left_trigger = lastLeftTrig
      dense.right_trigger = lastRightTrig
    }
    return dense
  })

  let duration_us = typeof data.duration_us === 'number' && Number.isFinite(data.duration_us)
    ? Math.max(0, Math.round(data.duration_us))
    : 0

  if (duration_us === 0 && events.length > 0) {
    duration_us = events[events.length - 1].t_us
  }
  if (duration_us === 0) {
    duration_us = 1_000_000 // 默认至少 1 秒
  }

  const name = typeof data.name === 'string' && data.name.trim()
    ? data.name.trim()
    : 'Custom Rumble Clip'

  const id = customId || (typeof data.id === 'string' && data.id ? data.id : `clip_${Date.now()}_${Math.random().toString(36).slice(2, 7)}`)

  // 抓包侧自述：只透传，不参与任何校验或分支。
  const provenance = typeof data.capture?.provenance === 'string' && data.capture.provenance.trim()
    ? data.capture.provenance.trim()
    : undefined

  return {
    id,
    format: data.format || 'ezvg-rumble',
    version: typeof data.version === 'number' ? data.version : 1,
    name,
    source: typeof data.source === 'string' ? data.source : undefined,
    time_unit: data.time_unit || 'us',
    amplitude_max: typeof data.amplitude_max === 'number' ? data.amplitude_max : 255,
    duration_us,
    initial_state,
    events,
    hasTrigger: triggerPresent,
    provenance,
    isPreset: Boolean(data.isPreset)
  }
}

/**
 * 二分查找获取指定时刻 t_us 下的事件索引（返回 <= t_us 的最大下标）。
 * 抽成独立函数供四条通道共用，避免重复二分。
 */
function findEventIndex(clip: EzvgClip, t_us: number): number {
  const events = clip.events
  if (!events || events.length === 0 || t_us < events[0].t_us) return -1

  let low = 0
  let high = events.length - 1
  let best = 0

  while (low <= high) {
    const mid = (low + high) >> 1
    if (events[mid].t_us <= t_us) {
      best = mid
      low = mid + 1
    } else {
      high = mid - 1
    }
  }
  return best
}

/**
 * 二分查找获取指定时刻 t_us 下的阶梯采样马达数值（旧版双通道接口）
 */
export function sampleRumbleAt(clip: EzvgClip, t_us: number): EzvgMotors {
  const index = findEventIndex(clip, t_us)
  if (index < 0) {
    return {
      large_motor: clip.initial_state.large_motor,
      small_motor: clip.initial_state.small_motor
    }
  }
  const ev = clip.events[index]
  return {
    large_motor: ev.large_motor,
    small_motor: ev.small_motor
  }
}

/**
 * 四通道阶梯采样：主电机 + 独立扳机。
 * 无扳机扩展字段时返回 0，调用方可据此跳过扳机输出。
 */
export function sampleRumble4At(clip: EzvgClip, t_us: number): EzvgChannels {
  const index = findEventIndex(clip, t_us)
  if (index < 0) {
    return { ...clip.initial_state }
  }
  const ev = clip.events[index]
  return {
    large_motor: ev.large_motor,
    small_motor: ev.small_motor,
    left_trigger: ev.left_trigger ?? 0,
    right_trigger: ev.right_trigger ?? 0
  }
}

/**
 * 将 EZVG 0~255 电机数值转换为 ControllerMeta 手柄 0~65535 数值
 */
export function ezvgToGamepadRumble(motors: EzvgMotors): { left: number; right: number } {
  return {
    left: toGamepadRumbleValue(motors.large_motor),
    right: toGamepadRumbleValue(motors.small_motor)
  }
}

/**
 * 四通道换算：主电机 + 独立扳机，统一到 0~65535。
 */
export function ezvgToGamepadRumble4(channels: EzvgChannels): {
  left: number
  right: number
  triggerLeft: number
  triggerRight: number
} {
  return {
    left: toGamepadRumbleValue(channels.large_motor),
    right: toGamepadRumbleValue(channels.small_motor),
    triggerLeft: toGamepadRumbleValue(channels.left_trigger ?? 0),
    triggerRight: toGamepadRumbleValue(channels.right_trigger ?? 0)
  }
}

/**
 * 格式化微秒时间为秒数字符串，如 "02.45s"
 */
export function formatUs(us: number): string {
  const s = Math.max(0, us) / 1_000_000
  return s.toFixed(2) + 's'
}

/**
 * 格式化微秒时间为分秒字符串，如 "00:04.2"
 */
export function formatTimeMMSS(us: number): string {
  const totalSeconds = Math.max(0, us) / 1_000_000
  const minutes = Math.floor(totalSeconds / 60)
  const seconds = totalSeconds % 60
  const mm = minutes.toString().padStart(2, '0')
  const ss = seconds.toFixed(1).padStart(4, '0')
  return `${mm}:${ss}`
}
