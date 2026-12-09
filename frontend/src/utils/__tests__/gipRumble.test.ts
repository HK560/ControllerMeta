import { test } from 'node:test'
import assert from 'node:assert/strict'
import {
  BT_RUMBLE_REPORT_ID,
  GIP_MOTOR_ALL,
  GIP_MOTOR_LEFT_GRIP,
  GIP_MOTOR_LEFT_TRIGGER,
  GIP_MOTOR_RIGHT_GRIP,
  GIP_MOTOR_RIGHT_TRIGGER,
  GIP_RUMBLE_CAPTURE_SOURCE,
  GipRumbleImportError,
  importGipRumbleCapture,
  parseGipRumbleFrame,
  toGipRumbleEzvgJson
} from '../gipRumble.ts'
import { parseEzvgRumbleClip, sampleRumble4At } from '../ezvgRumble.ts'

type UsbFrameFields = {
  mask?: number
  sequence?: number
  leftTrigger?: number
  rightTrigger?: number
  leftGrip?: number
  rightGrip?: number
  duration?: number
  delay?: number
  repeat?: number
  payloadLength?: number
  command?: number
}

/** 构造 13 字节 USB GIP 0x09 帧。 */
function usbFrame(fields: UsbFrameFields = {}): number[] {
  return [
    fields.command ?? 0x09,
    0x00,
    fields.sequence ?? 0x00,
    fields.payloadLength ?? 0x09,
    0x00,
    fields.mask ?? GIP_MOTOR_ALL,
    fields.leftTrigger ?? 0,
    fields.rightTrigger ?? 0,
    fields.leftGrip ?? 0,
    fields.rightGrip ?? 0,
    fields.duration ?? 0xff,
    fields.delay ?? 0x00,
    fields.repeat ?? 0xeb
  ]
}

/** 构造 9 字节蓝牙 HID 输出报告。 */
function btFrame(fields: UsbFrameFields = {}): number[] {
  return [
    BT_RUMBLE_REPORT_ID,
    fields.mask ?? GIP_MOTOR_ALL,
    fields.leftTrigger ?? 0,
    fields.rightTrigger ?? 0,
    fields.leftGrip ?? 0,
    fields.rightGrip ?? 0,
    fields.duration ?? 0xff,
    fields.delay ?? 0x00,
    fields.repeat ?? 0xeb
  ]
}

function expectGipError(fn: () => unknown, code: string): void {
  assert.throws(fn, (error: unknown) => {
    assert.ok(error instanceof GipRumbleImportError, `expected GipRumbleImportError, got ${String(error)}`)
    assert.equal(error.code, code)
    return true
  })
}

test('parses a valid USB GIP 0x09 frame with all four motors', () => {
  const frame = parseGipRumbleFrame(
    usbFrame({ leftTrigger: 11, rightTrigger: 22, leftGrip: 33, rightGrip: 44, sequence: 0x7f })
  )

  assert.equal(frame.transport, 'usb')
  assert.equal(frame.mask, GIP_MOTOR_ALL)
  assert.equal(frame.sequence, 0x7f)
  assert.deepEqual(frame.channels, {
    leftTrigger: 11,
    rightTrigger: 22,
    leftGrip: 33,
    rightGrip: 44
  })
  assert.equal(frame.duration, 0xff)
  assert.equal(frame.delay, 0x00)
  assert.equal(frame.repeat, 0xeb)
  assert.equal(frame.bytes.length, 13)
})

test('rejects USB frames with wrong length, command or payload length', () => {
  expectGipError(() => parseGipRumbleFrame(usbFrame().slice(0, 12)), 'unsupported-length')
  expectGipError(() => parseGipRumbleFrame([...usbFrame(), 0x00]), 'unsupported-length')
  expectGipError(() => parseGipRumbleFrame(usbFrame({ command: 0x08 })), 'unsupported-command')
  expectGipError(() => parseGipRumbleFrame(usbFrame({ payloadLength: 0x08 })), 'unsupported-payload-length')
  // 9 字节但以 0x09 开头：这是被截断的 USB 帧，不能按蓝牙帧接受
  expectGipError(() => parseGipRumbleFrame(usbFrame().slice(0, 9)), 'unsupported-length')
})

test('parses the Bluetooth report separately from USB framing', () => {
  const frame = parseGipRumbleFrame(btFrame({ leftTrigger: 5, rightTrigger: 6, leftGrip: 7, rightGrip: 8 }))

  assert.equal(frame.transport, 'bt')
  assert.equal(frame.mask, GIP_MOTOR_ALL)
  assert.equal(frame.sequence, null)
  assert.deepEqual(frame.channels, {
    leftTrigger: 5,
    rightTrigger: 6,
    leftGrip: 7,
    rightGrip: 8
  })
  assert.equal(frame.bytes.length, 9)
})

test('mask bits map to the documented channel order and offsets', () => {
  // 单通道掩码逐位验证：bit0 右握把、bit1 左握把、bit2 右扳机、bit3 左扳机
  const rightGrip = parseGipRumbleFrame(usbFrame({ mask: GIP_MOTOR_RIGHT_GRIP, rightGrip: 90 }))
  assert.deepEqual(rightGrip.channels, {
    leftTrigger: null,
    rightTrigger: null,
    leftGrip: null,
    rightGrip: 90
  })

  const leftGrip = parseGipRumbleFrame(usbFrame({ mask: GIP_MOTOR_LEFT_GRIP, leftGrip: 91 }))
  assert.deepEqual(leftGrip.channels, {
    leftTrigger: null,
    rightTrigger: null,
    leftGrip: 91,
    rightGrip: null
  })

  const rightTrigger = parseGipRumbleFrame(usbFrame({ mask: GIP_MOTOR_RIGHT_TRIGGER, rightTrigger: 92 }))
  assert.deepEqual(rightTrigger.channels, {
    leftTrigger: null,
    rightTrigger: 92,
    leftGrip: null,
    rightGrip: null
  })

  const leftTrigger = parseGipRumbleFrame(usbFrame({ mask: GIP_MOTOR_LEFT_TRIGGER, leftTrigger: 93 }))
  assert.deepEqual(leftTrigger.channels, {
    leftTrigger: 93,
    rightTrigger: null,
    leftGrip: null,
    rightGrip: null
  })
})

test('mask-clear channels stay null and the importer refuses to fabricate zeros', () => {
  // 掩码 0x07 = 右/左握把 + 右扳机，缺左扳机
  const frame = parseGipRumbleFrame(
    usbFrame({ mask: 0x07, leftTrigger: 0xee, rightTrigger: 20, leftGrip: 30, rightGrip: 40 })
  )

  assert.equal(frame.channels.leftTrigger, null)
  assert.equal(frame.channels.rightTrigger, 20)
  assert.equal(frame.channels.leftGrip, 30)
  assert.equal(frame.channels.rightGrip, 40)

  expectGipError(
    () => importGipRumbleCapture([usbFrame({ mask: 0x07, leftTrigger: 0xee })], [0]),
    'unsupported-mixed-mask'
  )

  // 混合掩码：第二帧缺左握把
  expectGipError(
    () =>
      importGipRumbleCapture(
        [usbFrame({ leftGrip: 1 }), usbFrame({ mask: GIP_MOTOR_ALL & ~GIP_MOTOR_LEFT_GRIP })],
        [0, 1000]
      ),
    'unsupported-mixed-mask'
  )
})

test('an explicit zero byte is preserved when the mask bit is set', () => {
  const clip = importGipRumbleCapture([usbFrame({ leftTrigger: 0, leftGrip: 0 })], [0])

  assert.equal(clip.events[0].left_trigger, 0)
  assert.equal(clip.events[0].large_motor, 0)
})

test('sequence byte is ignored and never used as intensity', () => {
  const low = parseGipRumbleFrame(
    usbFrame({ sequence: 0x00, leftTrigger: 10, rightTrigger: 20, leftGrip: 30, rightGrip: 40 })
  )
  const high = parseGipRumbleFrame(
    usbFrame({ sequence: 0xff, leftTrigger: 10, rightTrigger: 20, leftGrip: 30, rightGrip: 40 })
  )

  assert.equal(low.sequence, 0x00)
  assert.equal(high.sequence, 0xff)
  assert.deepEqual(high.channels, low.channels)

  const clipLow = importGipRumbleCapture([usbFrame({ sequence: 0x11, leftGrip: 30 })], [0])
  const clipHigh = importGipRumbleCapture([usbFrame({ sequence: 0xfe, leftGrip: 30 })], [0])
  assert.equal(clipLow.events[0].large_motor, 30)
  assert.equal(clipHigh.events[0].large_motor, 30)
})

test('imports a capture into the existing parseEzvgRumbleClip contract', () => {
  const frames = [
    usbFrame({ sequence: 1, leftTrigger: 12, rightTrigger: 34, leftGrip: 56, rightGrip: 78 }),
    usbFrame({ sequence: 2, leftTrigger: 0, rightTrigger: 255, leftGrip: 200, rightGrip: 100 })
  ]

  const clip = importGipRumbleCapture(frames, [0, 250_000], { name: 'USBPcap sample', id: 'gip_clip_1' })

  assert.equal(clip.id, 'gip_clip_1')
  assert.equal(clip.name, 'USBPcap sample')
  assert.equal(clip.format, 'ezvg-rumble')
  assert.equal(clip.source, GIP_RUMBLE_CAPTURE_SOURCE)
  assert.equal(clip.amplitude_max, 255)
  assert.equal(clip.hasTrigger, true)
  assert.equal(clip.duration_us, 250_000)
  assert.equal(clip.events.length, 2)

  // 原始 0~255 值必须原样保留，不得缩放
  assert.deepEqual(clip.events[0], {
    t_us: 0,
    large_motor: 56,
    small_motor: 78,
    left_trigger: 12,
    right_trigger: 34
  })
  assert.deepEqual(clip.events[1], {
    t_us: 250_000,
    large_motor: 200,
    small_motor: 100,
    left_trigger: 0,
    right_trigger: 255
  })

  // 阶梯采样：首帧之前沿用首帧值
  assert.deepEqual(sampleRumble4At(clip, 0), {
    large_motor: 56,
    small_motor: 78,
    left_trigger: 12,
    right_trigger: 34
  })
  assert.deepEqual(sampleRumble4At(clip, 249_999), {
    large_motor: 56,
    small_motor: 78,
    left_trigger: 12,
    right_trigger: 34
  })
  assert.deepEqual(sampleRumble4At(clip, 250_000), {
    large_motor: 200,
    small_motor: 100,
    left_trigger: 0,
    right_trigger: 255
  })
})

test('serialized capture JSON re-parses through parseEzvgRumbleClip', () => {
  const json = toGipRumbleEzvgJson(
    [parseGipRumbleFrame(btFrame({ leftTrigger: 1, rightTrigger: 2, leftGrip: 3, rightGrip: 4 }))],
    [1000]
  )

  assert.equal(json.source, GIP_RUMBLE_CAPTURE_SOURCE)
  assert.equal(json.transport, 'bt')
  assert.equal(json.amplitude_max, 255)

  const clip = parseEzvgRumbleClip(JSON.stringify(json))
  assert.equal(clip.source, GIP_RUMBLE_CAPTURE_SOURCE)
  assert.equal(clip.hasTrigger, true)
  assert.deepEqual(clip.events[0], {
    t_us: 1000,
    large_motor: 3,
    small_motor: 4,
    left_trigger: 1,
    right_trigger: 2
  })
})

test('refuses to mix USB and Bluetooth frames in one capture', () => {
  expectGipError(
    () => importGipRumbleCapture([usbFrame({ leftGrip: 1 }), btFrame({ leftGrip: 1 })], [0, 1000]),
    'mixed-transport'
  )
})

test('validates timestamps against frames', () => {
  expectGipError(() => importGipRumbleCapture([], []), 'capture-empty')
  expectGipError(() => importGipRumbleCapture([usbFrame()], []), 'capture-length-mismatch')
  expectGipError(() => importGipRumbleCapture([usbFrame()], [Number.NaN]), 'invalid-timestamp')
  expectGipError(() => importGipRumbleCapture([usbFrame(), usbFrame()], [10, 5]), 'non-monotonic-timestamps')
})

test('rejects non-byte values instead of silently truncating them', () => {
  expectGipError(() => parseGipRumbleFrame([0x09, 0x00, 0x00, 0x09, 0x00, 0x0f, 300]), 'invalid-bytes')
  expectGipError(() => parseGipRumbleFrame([0x03, 0x0f, 1.5]), 'invalid-bytes')
})
