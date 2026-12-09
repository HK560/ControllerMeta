/**
 * GIP 震动报文离线解析与导入工具。
 *
 * 数据来源：用户自行抓取的 USB / 蓝牙链路层报文（USBPcap、usbmon 等）。
 * 这里只做**字节解析**，不产生任何震动数据，也不推断游戏内部逻辑。
 *
 * 已核实的两类报文（详见 docs/product-specs/gip-rumble-import.md）：
 *   - USB（13 字节，GIP 0x09）：
 *       [0]=0x09 [1]=options [2]=sequence [3]=0x09(payload len)
 *       [4]=mode  [5]=mask    [6]=LT [7]=RT [8]=left grip [9]=right grip
 *       [10]=duration [11]=delay [12]=repeat
 *   - 蓝牙（9 字节，HID 输出报告）：
 *       [0]=0x03 [1]=mask [2]=LT [3]=RT [4]=left grip [5]=right grip
 *       [6]=duration [7]=delay [8]=repeat
 *
 * mask 位定义（与 Linux xpad / xone、SDL3 一致）：
 *   bit0 = right grip (0x01)、bit1 = left grip (0x02)
 *   bit2 = right trigger (0x04)、bit3 = left trigger (0x08)
 *
 * 关键约束：
 *   1. mask 未置位的通道返回 null，**绝不补 0**；导入时遇到 mixed mask 直接拒绝。
 *   2. 强度字节 0~255 原样保留，不做任何缩放（固件标度因实现而异）。
 *   3. USB 帧的 byte2 是协议序号，不参与强度/时间语义。
 */

import { parseEzvgRumbleClip } from './ezvgRumble.ts'
import type { EzvgClip, EzvgEvent } from './ezvgRumble.ts'

/** USB GIP 震动指令字。 */
export const GIP_USB_RUMBLE_COMMAND = 0x09
/** USB GIP 震动帧总长度（4 字节头 + 9 字节 payload）。 */
export const GIP_USB_RUMBLE_LENGTH = 13
/** USB GIP 震动 payload 长度（byte3）。 */
export const GIP_USB_RUMBLE_PAYLOAD_LENGTH = 9
/** 蓝牙 HID 输出报告 ID。 */
export const BT_RUMBLE_REPORT_ID = 0x03
/** 蓝牙震动报告总长度（含报告 ID）。 */
export const BT_RUMBLE_LENGTH = 9

export const GIP_MOTOR_RIGHT_GRIP = 0x01
export const GIP_MOTOR_LEFT_GRIP = 0x02
export const GIP_MOTOR_RIGHT_TRIGGER = 0x04
export const GIP_MOTOR_LEFT_TRIGGER = 0x08
export const GIP_MOTOR_ALL = 0x0f

/** 导入到 EZVG 片段时写入的 source 标识。 */
export const GIP_RUMBLE_CAPTURE_SOURCE = 'gip-rumble-capture'

export type GipRumbleTransport = 'usb' | 'bt'

export type GipRumbleErrorCode =
  | 'invalid-bytes'
  | 'unsupported-command'
  | 'unsupported-length'
  | 'unsupported-payload-length'
  | 'unsupported-mixed-mask'
  | 'mixed-transport'
  | 'capture-empty'
  | 'capture-length-mismatch'
  | 'invalid-timestamp'
  | 'non-monotonic-timestamps'

/** 解析/导入失败时抛出；code 供调用方分支处理，message 供诊断。 */
export class GipRumbleImportError extends Error {
  readonly code: GipRumbleErrorCode

  constructor(code: GipRumbleErrorCode, message: string) {
    super(message)
    this.name = 'GipRumbleImportError'
    this.code = code
  }
}

/**
 * 单帧的四通道原始字节。
 * null 表示该通道在 mask 中未置位：调用方不得把 null 当作 0。
 */
export interface GipRumbleChannels {
  leftTrigger: number | null
  rightTrigger: number | null
  leftGrip: number | null
  rightGrip: number | null
}

export interface GipRumbleFrame {
  transport: GipRumbleTransport
  mask: number
  /** 仅 USB 有意义；蓝牙报告无 GIP 序号，恒为 null。 */
  sequence: number | null
  channels: GipRumbleChannels
  /** duration / delay / repeat 原样保留，不做语义解释。 */
  duration: number
  delay: number
  repeat: number
  /** 原始字节副本，便于溯源与再解析。 */
  bytes: readonly number[]
}

const CHANNEL_LABELS: Array<{ key: keyof GipRumbleChannels; bit: number; label: string }> = [
  { key: 'rightGrip', bit: GIP_MOTOR_RIGHT_GRIP, label: 'right grip motor' },
  { key: 'leftGrip', bit: GIP_MOTOR_LEFT_GRIP, label: 'left grip motor' },
  { key: 'rightTrigger', bit: GIP_MOTOR_RIGHT_TRIGGER, label: 'right trigger' },
  { key: 'leftTrigger', bit: GIP_MOTOR_LEFT_TRIGGER, label: 'left trigger' }
]

interface GipChannelOffsets {
  leftTrigger: number
  rightTrigger: number
  leftGrip: number
  rightGrip: number
}

const USB_CHANNEL_OFFSETS: GipChannelOffsets = {
  leftTrigger: 6,
  rightTrigger: 7,
  leftGrip: 8,
  rightGrip: 9
}

const BT_CHANNEL_OFFSETS: GipChannelOffsets = {
  leftTrigger: 2,
  rightTrigger: 3,
  leftGrip: 4,
  rightGrip: 5
}

function readMaskedByte(bytes: Uint8Array, mask: number, bit: number, offset: number): number | null {
  return (mask & bit) !== 0 ? bytes[offset] : null
}

function readRumbleChannels(
  bytes: Uint8Array,
  mask: number,
  offsets: GipChannelOffsets
): GipRumbleChannels {
  return {
    leftTrigger: readMaskedByte(bytes, mask, GIP_MOTOR_LEFT_TRIGGER, offsets.leftTrigger),
    rightTrigger: readMaskedByte(bytes, mask, GIP_MOTOR_RIGHT_TRIGGER, offsets.rightTrigger),
    leftGrip: readMaskedByte(bytes, mask, GIP_MOTOR_LEFT_GRIP, offsets.leftGrip),
    rightGrip: readMaskedByte(bytes, mask, GIP_MOTOR_RIGHT_GRIP, offsets.rightGrip)
  }
}

function toBytes(input: Uint8Array | readonly number[]): Uint8Array {
  return Uint8Array.from(input, (value, index) => {
    if (typeof value !== 'number' || !Number.isInteger(value) || value < 0 || value > 255) {
      throw new GipRumbleImportError(
        'invalid-bytes',
        `byte[${index}] must be an integer in 0..255`
      )
    }
    return value
  })
}

/**
 * 解析单帧 GIP 震动报文。
 * 只接受 13 字节 USB 帧或 9 字节蓝牙报告；其它长度直接拒绝。
 */
export function parseGipRumbleFrame(input: Uint8Array | readonly number[]): GipRumbleFrame {
  const bytes = toBytes(input)
  const command = bytes[0]

  if (command === GIP_USB_RUMBLE_COMMAND) {
    if (bytes.length !== GIP_USB_RUMBLE_LENGTH) {
      throw new GipRumbleImportError(
        'unsupported-length',
        `USB GIP rumble frame must be ${GIP_USB_RUMBLE_LENGTH} bytes, got ${bytes.length}`
      )
    }
    const payloadLength = bytes[3]
    if (payloadLength !== GIP_USB_RUMBLE_PAYLOAD_LENGTH) {
      throw new GipRumbleImportError(
        'unsupported-payload-length',
        `USB GIP rumble payload length must be ${GIP_USB_RUMBLE_PAYLOAD_LENGTH}, got ${payloadLength}`
      )
    }

    const mask = bytes[5]
    return {
      transport: 'usb',
      mask,
      // byte2 是协议序号，仅保留用于溯源，绝不当作强度或时间
      sequence: bytes[2],
      channels: readRumbleChannels(bytes, mask, USB_CHANNEL_OFFSETS),
      duration: bytes[10],
      delay: bytes[11],
      repeat: bytes[12],
      bytes: Array.from(bytes)
    }
  }

  if (command === BT_RUMBLE_REPORT_ID) {
    if (bytes.length !== BT_RUMBLE_LENGTH) {
      throw new GipRumbleImportError(
        'unsupported-length',
        `Bluetooth rumble report must be ${BT_RUMBLE_LENGTH} bytes, got ${bytes.length}`
      )
    }

    const mask = bytes[1]
    return {
      transport: 'bt',
      mask,
      sequence: null,
      channels: readRumbleChannels(bytes, mask, BT_CHANNEL_OFFSETS),
      duration: bytes[6],
      delay: bytes[7],
      repeat: bytes[8],
      bytes: Array.from(bytes)
    }
  }

  throw new GipRumbleImportError(
    'unsupported-command',
    `unsupported rumble command 0x${String(command ?? 0).padStart(2, '0')}; expected 0x09 (USB) or 0x03 (Bluetooth)`
  )
}

export interface GipRumbleImportOptions {
  name?: string
  id?: string
}

/** 与 EZVG v1 兼容的中间 JSON 结构（交给 parseEzvgRumbleClip 校验）。 */
export interface GipRumbleEzvgJson {
  format: 'ezvg-rumble'
  version: 1
  name: string
  source: typeof GIP_RUMBLE_CAPTURE_SOURCE
  time_unit: 'us'
  amplitude_max: 255
  transport: GipRumbleTransport
  duration_us: number
  initial_state: {
    large_motor: number
    small_motor: number
    left_trigger: number
    right_trigger: number
  }
  events: EzvgEvent[]
}

function assertTimestamps(timestampsUs: readonly number[], frameCount: number): void {
  if (timestampsUs.length !== frameCount) {
    throw new GipRumbleImportError(
      'capture-length-mismatch',
      `timestamps length (${timestampsUs.length}) must match frame count (${frameCount})`
    )
  }

  let previous = -1
  for (let i = 0; i < timestampsUs.length; i++) {
    const t = timestampsUs[i]
    if (typeof t !== 'number' || !Number.isFinite(t) || t < 0) {
      throw new GipRumbleImportError('invalid-timestamp', `timestamps[${i}] must be a finite number >= 0`)
    }
    if (t < previous) {
      throw new GipRumbleImportError(
        'non-monotonic-timestamps',
        `timestamps[${i}]=${t} is earlier than timestamps[${i - 1}]=${previous}`
      )
    }
    previous = t
  }
}

/**
 * 把一组已解析帧 + 外部时间戳转换成 EZVG 原始 JSON。
 * 任一帧存在 mask 未覆盖的通道时直接拒绝，不补零。
 */
export function toGipRumbleEzvgJson(
  frames: ReadonlyArray<GipRumbleFrame>,
  timestampsUs: readonly number[],
  options: GipRumbleImportOptions = {}
): GipRumbleEzvgJson {
  if (frames.length === 0) {
    throw new GipRumbleImportError('capture-empty', 'capture contains no rumble frames')
  }

  assertTimestamps(timestampsUs, frames.length)

  const transport = frames[0].transport
  for (let i = 1; i < frames.length; i++) {
    if (frames[i].transport !== transport) {
      throw new GipRumbleImportError(
        'mixed-transport',
        `frame ${i} is ${frames[i].transport} but frame 0 is ${transport}; do not mix USB and Bluetooth captures`
      )
    }
  }

  const events: EzvgEvent[] = frames.map((frame, index) => {
    const missing = CHANNEL_LABELS.filter(entry => frame.channels[entry.key] === null)
    if (missing.length > 0) {
      const detail = missing.map(entry => `${entry.label} (bit 0x${entry.bit.toString(16)})`).join(', ')
      throw new GipRumbleImportError(
        'unsupported-mixed-mask',
        `frame ${index} mask 0x${frame.mask.toString(16).padStart(2, '0')} does not cover: ${detail}; ` +
          'refusing to fabricate missing channels'
      )
    }

    return {
      t_us: Math.round(timestampsUs[index]),
      large_motor: frame.channels.leftGrip as number,
      small_motor: frame.channels.rightGrip as number,
      left_trigger: frame.channels.leftTrigger as number,
      right_trigger: frame.channels.rightTrigger as number
    }
  })

  const first = events[0]
  const lastT = events[events.length - 1].t_us

  return {
    format: 'ezvg-rumble',
    version: 1,
    name: options.name ?? 'GIP Rumble Capture',
    source: GIP_RUMBLE_CAPTURE_SOURCE,
    time_unit: 'us',
    amplitude_max: 255,
    transport,
    duration_us: lastT,
    initial_state: {
      large_motor: first.large_motor,
      small_motor: first.small_motor,
      left_trigger: first.left_trigger as number,
      right_trigger: first.right_trigger as number
    },
    events
  }
}

/**
 * 导入入口：报文数组 + 时间戳数组 -> EzvgClip。
 * 返回值直接复用 parseEzvgRumbleClip 的契约（source='gip-rumble-capture'）。
 */
export function importGipRumbleCapture(
  frames: ReadonlyArray<Uint8Array | readonly number[]>,
  timestampsUs: readonly number[],
  options: GipRumbleImportOptions = {}
): EzvgClip {
  const parsed = frames.map(frame => parseGipRumbleFrame(frame))
  const json = toGipRumbleEzvgJson(parsed, timestampsUs, options)
  return parseEzvgRumbleClip(json, options.id)
}
