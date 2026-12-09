import type { ControllerLayout } from './buttonDetection'
import { CM_BTN } from './GamepadButtons.ts'

export type ButtonTokenKind =
  | 'face'
  | 'dpad'
  | 'shoulder'
  | 'trigger'
  | 'stick'
  | 'system'
  | 'extra'

export type ButtonTokenTone =
  | 'blue'
  | 'green'
  | 'red'
  | 'orange'
  | 'purple'
  | 'neutral'

export interface ButtonTokenPresentation {
  readonly key: string
  readonly label: string
  readonly kind: ButtonTokenKind
  readonly tone: ButtonTokenTone
  readonly mask?: number
}

type PresentationGroup =
  | 'dpad'
  | 'face'
  | 'shoulder'
  | 'stick'
  | 'system'
  | 'special'
  | 'extra'

interface ButtonDescriptorShape {
  readonly mask: number
  readonly key: string
  readonly kind: ButtonTokenKind
  readonly group: PresentationGroup
  readonly label: string
}

type NamedControllerLayout = Exclude<ControllerLayout, 'generic'>
type TriggerSide = 'left' | 'right'
type RawButtonVariant = 'direct' | 'unknown'

const BUTTON_DESCRIPTORS = [
  { mask: CM_BTN.UP, key: 'dpad-up', kind: 'dpad', group: 'dpad', label: 'Up' },
  { mask: CM_BTN.DOWN, key: 'dpad-down', kind: 'dpad', group: 'dpad', label: 'Down' },
  { mask: CM_BTN.LEFT, key: 'dpad-left', kind: 'dpad', group: 'dpad', label: 'Left' },
  { mask: CM_BTN.RIGHT, key: 'dpad-right', kind: 'dpad', group: 'dpad', label: 'Right' },
  { mask: CM_BTN.A, key: 'face-a', kind: 'face', group: 'face', label: 'A' },
  { mask: CM_BTN.B, key: 'face-b', kind: 'face', group: 'face', label: 'B' },
  { mask: CM_BTN.X, key: 'face-x', kind: 'face', group: 'face', label: 'X' },
  { mask: CM_BTN.Y, key: 'face-y', kind: 'face', group: 'face', label: 'Y' },
  { mask: CM_BTN.LB, key: 'shoulder-left', kind: 'shoulder', group: 'shoulder', label: 'LB' },
  { mask: CM_BTN.RB, key: 'shoulder-right', kind: 'shoulder', group: 'shoulder', label: 'RB' },
  { mask: CM_BTN.L3, key: 'stick-left', kind: 'stick', group: 'stick', label: 'LS' },
  { mask: CM_BTN.R3, key: 'stick-right', kind: 'stick', group: 'stick', label: 'RS' },
  { mask: CM_BTN.BACK, key: 'system-back', kind: 'system', group: 'system', label: 'View' },
  { mask: CM_BTN.START, key: 'system-start', kind: 'system', group: 'system', label: 'Menu' },
  { mask: CM_BTN.GUIDE, key: 'system-guide', kind: 'system', group: 'system', label: 'Xbox' },
  { mask: CM_BTN.TOUCHPAD, key: 'special-touchpad', kind: 'system', group: 'special', label: 'Touchpad' },
  { mask: CM_BTN.MUTE, key: 'special-mute', kind: 'system', group: 'special', label: 'Mute' },
  { mask: CM_BTN.PADDLE_1, key: 'extra-paddle-1', kind: 'extra', group: 'extra', label: 'P1' },
  { mask: CM_BTN.PADDLE_2, key: 'extra-paddle-2', kind: 'extra', group: 'extra', label: 'P2' },
  { mask: CM_BTN.PADDLE_3, key: 'extra-paddle-3', kind: 'extra', group: 'extra', label: 'P3' },
  { mask: CM_BTN.PADDLE_4, key: 'extra-paddle-4', kind: 'extra', group: 'extra', label: 'P4' },
  { mask: CM_BTN.EXTRA_1, key: 'extra-1', kind: 'extra', group: 'extra', label: 'M1' },
  { mask: CM_BTN.EXTRA_2, key: 'extra-2', kind: 'extra', group: 'extra', label: 'M2' },
] as const satisfies readonly ButtonDescriptorShape[]

type ButtonDescriptor = (typeof BUTTON_DESCRIPTORS)[number]
type FaceButtonKey = Extract<ButtonDescriptor, { readonly group: 'face' }>['key']
type LayoutButtonKey = Extract<
  ButtonDescriptor,
  { readonly group: 'shoulder' | 'stick' | 'system' }
>['key']
type GenericSemanticKey = Extract<
  ButtonDescriptor,
  { readonly group: 'face' | 'shoulder' | 'stick' | 'system' }
>['key']

const BUTTON_DESCRIPTOR_BY_MASK = new Map<number, ButtonDescriptor>(
  BUTTON_DESCRIPTORS.map(descriptor => [descriptor.mask >>> 0, descriptor]),
)
const KNOWN_BUTTON_MASK = BUTTON_DESCRIPTORS.reduce(
  (buttons, descriptor) => (buttons | descriptor.mask) >>> 0,
  0,
)

const CONTROLLER_LAYOUTS = new Set<ControllerLayout>([
  'xbox',
  'playstation',
  'ds4',
  'ds5',
  'dse',
  'nintendo',
  'generic',
])

const PLAYSTATION_FACE_PRESENTATION = {
  'face-a': { label: '×', tone: 'blue' },
  'face-b': { label: '○', tone: 'red' },
  'face-x': { label: '□', tone: 'purple' },
  'face-y': { label: '△', tone: 'green' },
} as const satisfies Record<FaceButtonKey, Pick<ButtonTokenPresentation, 'label' | 'tone'>>

const FACE_PRESENTATIONS = {
  xbox: {
    'face-a': { label: 'A', tone: 'green' },
    'face-b': { label: 'B', tone: 'red' },
    'face-x': { label: 'X', tone: 'blue' },
    'face-y': { label: 'Y', tone: 'orange' },
  },
  playstation: PLAYSTATION_FACE_PRESENTATION,
  ds4: PLAYSTATION_FACE_PRESENTATION,
  ds5: PLAYSTATION_FACE_PRESENTATION,
  dse: PLAYSTATION_FACE_PRESENTATION,
  nintendo: {
    'face-a': { label: 'B', tone: 'orange' },
    'face-b': { label: 'A', tone: 'red' },
    'face-x': { label: 'Y', tone: 'green' },
    'face-y': { label: 'X', tone: 'blue' },
  },
} as const satisfies Record<
  NamedControllerLayout,
  Record<FaceButtonKey, Pick<ButtonTokenPresentation, 'label' | 'tone'>>
>

const PLAYSTATION_BASE_LABELS = {
  'shoulder-left': 'L1',
  'shoulder-right': 'R1',
  'stick-left': 'L3',
  'stick-right': 'R3',
  'system-back': 'Create',
  'system-start': 'Options',
  'system-guide': 'PS',
} as const satisfies Record<LayoutButtonKey, string>

const LAYOUT_LABELS = {
  xbox: {
    'shoulder-left': 'LB',
    'shoulder-right': 'RB',
    'stick-left': 'LS',
    'stick-right': 'RS',
    'system-back': 'View',
    'system-start': 'Menu',
    'system-guide': 'Xbox',
  },
  playstation: PLAYSTATION_BASE_LABELS,
  ds4: {
    ...PLAYSTATION_BASE_LABELS,
    'system-back': 'Share',
  },
  ds5: PLAYSTATION_BASE_LABELS,
  dse: PLAYSTATION_BASE_LABELS,
  nintendo: {
    'shoulder-left': 'L',
    'shoulder-right': 'R',
    'stick-left': 'LS',
    'stick-right': 'RS',
    'system-back': '−',
    'system-start': '+',
    'system-guide': 'Home',
  },
} as const satisfies Record<NamedControllerLayout, Record<LayoutButtonKey, string>>

const GENERIC_LABELS = {
  'face-a': 'Face 1',
  'face-b': 'Face 2',
  'face-x': 'Face 3',
  'face-y': 'Face 4',
  'shoulder-left': 'Shoulder L',
  'shoulder-right': 'Shoulder R',
  'stick-left': 'Stick L',
  'stick-right': 'Stick R',
  'system-back': 'Back',
  'system-start': 'Start',
  'system-guide': 'Home',
} as const satisfies Record<GenericSemanticKey, string>

const TRIGGER_LABELS = {
  xbox: { left: 'LT', right: 'RT' },
  playstation: { left: 'L2', right: 'R2' },
  ds4: { left: 'L2', right: 'R2' },
  ds5: { left: 'L2', right: 'R2' },
  dse: { left: 'L2', right: 'R2' },
  nintendo: { left: 'ZL', right: 'ZR' },
  generic: { left: 'LT', right: 'RT' },
} as const satisfies Record<ControllerLayout, Record<TriggerSide, string>>

function rawButtonNumber(mask: number): number | null {
  const normalizedMask = mask >>> 0
  if (normalizedMask === 0) {
    return null
  }

  return 32 - Math.clz32(normalizedMask & -normalizedMask)
}

function rawButtonLabel(
  buttonNumber: number | null,
  prefix: 'Button' | 'Unknown',
): string {
  return buttonNumber === null ? `${prefix} ?` : `${prefix} ${buttonNumber}`
}

function rawButtonToken(mask: number, variant: RawButtonVariant): ButtonTokenPresentation {
  const normalizedMask = mask >>> 0
  const buttonNumber = rawButtonNumber(normalizedMask)
  const isDirectInput = variant === 'direct'
  const keyPrefix = isDirectInput ? 'button' : 'unknown'
  const unknownKey = isDirectInput ? 'button-unknown' : 'unknown-button'

  return {
    key: buttonNumber === null ? unknownKey : `${keyPrefix}-${buttonNumber}`,
    label: rawButtonLabel(buttonNumber, isDirectInput ? 'Button' : 'Unknown'),
    kind: 'extra',
    tone: 'neutral',
    mask: normalizedMask,
  }
}

function appendRawButtonTokens(
  tokens: ButtonTokenPresentation[],
  bits: number,
  variant: RawButtonVariant,
): void {
  for (let bitIndex = 0; bitIndex < 32; bitIndex += 1) {
    const mask = (1 << bitIndex) >>> 0
    if ((bits & mask) !== 0) {
      tokens.push(rawButtonToken(mask, variant))
    }
  }
}

function facePresentation(
  key: FaceButtonKey,
  layout: NamedControllerLayout,
): Pick<ButtonTokenPresentation, 'label' | 'tone'> {
  return FACE_PRESENTATIONS[layout][key]
}

function layoutLabel(descriptor: ButtonDescriptor, layout: ControllerLayout): string {
  if (layout === 'generic') {
    if (
      descriptor.group === 'face'
      || descriptor.group === 'shoulder'
      || descriptor.group === 'stick'
      || descriptor.group === 'system'
    ) {
      return GENERIC_LABELS[descriptor.key]
    }
    return descriptor.label
  }

  if (descriptor.group === 'face') {
    return facePresentation(descriptor.key, layout).label
  }

  if (
    descriptor.group === 'shoulder'
    || descriptor.group === 'stick'
    || descriptor.group === 'system'
  ) {
    return LAYOUT_LABELS[layout][descriptor.key]
  }

  if (layout === 'dse') {
    if (descriptor.mask === CM_BTN.EXTRA_1) return 'Fn L'
    if (descriptor.mask === CM_BTN.EXTRA_2) return 'Fn R'
    if (descriptor.mask === CM_BTN.PADDLE_1) return 'BL'
    if (descriptor.mask === CM_BTN.PADDLE_2) return 'BR'
  }

  return descriptor.label
}

export function resolveControllerLayout(
  layoutType?: string,
  profileName?: string,
  deviceName?: string,
): ControllerLayout {
  const normalizedLayout = layoutType?.trim().toLowerCase() as ControllerLayout | undefined
  if (normalizedLayout && CONTROLLER_LAYOUTS.has(normalizedLayout)) {
    return normalizedLayout
  }

  const name = `${profileName ?? ''} ${deviceName ?? ''}`.toLowerCase()
  if (name.includes('edge') || name.includes('0df2')) {
    return 'dse'
  }
  if (
    name.includes('dualsense')
    || name.includes('dualshock')
    || name.includes('playstation')
    || name.includes('ps3')
    || name.includes('ps4')
    || name.includes('ps5')
  ) {
    return 'playstation'
  }
  if (
    name.includes('switch')
    || name.includes('nintendo')
    || name.includes('joy-con')
  ) {
    return 'nintendo'
  }
  if (
    name.includes('xbox')
    || name.includes('xinput')
    || name.includes('steam deck')
    || name.includes('steam controller')
    || name.includes('steam input')
    || name.includes('steaminput')
  ) {
    return 'xbox'
  }

  return 'generic'
}

export function getButtonToken(
  mask: number,
  layout: ControllerLayout,
): ButtonTokenPresentation {
  const normalizedMask = mask >>> 0
  const descriptor = BUTTON_DESCRIPTOR_BY_MASK.get(normalizedMask)
  if (!descriptor) {
    return rawButtonToken(normalizedMask, 'unknown')
  }

  let tone: ButtonTokenTone = 'neutral'
  if (layout !== 'generic' && descriptor.group === 'face') {
    tone = facePresentation(descriptor.key, layout).tone
  }

  return {
    key: descriptor.key,
    label: layoutLabel(descriptor, layout),
    kind: descriptor.kind,
    tone,
    mask: normalizedMask,
  }
}

export function getPressedButtonTokens(
  buttons: number,
  layout: ControllerLayout,
  directInput = false,
): readonly ButtonTokenPresentation[] {
  const normalizedButtons = buttons >>> 0
  if (directInput) {
    const tokens: ButtonTokenPresentation[] = []
    appendRawButtonTokens(tokens, normalizedButtons, 'direct')
    return tokens
  }

  const tokens: ButtonTokenPresentation[] = []
  for (const descriptor of BUTTON_DESCRIPTORS) {
    if ((normalizedButtons & descriptor.mask) !== 0) {
      tokens.push(getButtonToken(descriptor.mask, layout))
    }
  }

  const unknownButtons = (normalizedButtons & ~KNOWN_BUTTON_MASK) >>> 0
  appendRawButtonTokens(tokens, unknownButtons, 'unknown')

  return tokens
}

export function getTriggerToken(
  side: TriggerSide,
  layout: ControllerLayout,
): ButtonTokenPresentation {
  return {
    key: `trigger-${side}`,
    label: TRIGGER_LABELS[layout][side],
    kind: 'trigger',
    tone: 'neutral',
  }
}
