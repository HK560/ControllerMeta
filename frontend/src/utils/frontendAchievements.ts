import { CM_BTN } from './GamepadButtons.ts'

export const FRONTEND_ACHIEVEMENT_IPC_TYPE = 'unlock_frontend_achievement'
export const CONTRA_CODE_ACHIEVEMENT_ID = 'contra_code'

export const CONTRA_CODE_SEQUENCE = [
  CM_BTN.UP,
  CM_BTN.DOWN,
  CM_BTN.UP,
  CM_BTN.DOWN,
  CM_BTN.LEFT,
  CM_BTN.RIGHT,
  CM_BTN.LEFT,
  CM_BTN.RIGHT,
  CM_BTN.B,
  CM_BTN.A,
  CM_BTN.B,
  CM_BTN.A,
] as const
export const CONTRA_CODE_SEQUENCE_NINTENDO_PHYSICAL = [
  CM_BTN.UP,
  CM_BTN.DOWN,
  CM_BTN.UP,
  CM_BTN.DOWN,
  CM_BTN.LEFT,
  CM_BTN.RIGHT,
  CM_BTN.LEFT,
  CM_BTN.RIGHT,
  CM_BTN.A,
  CM_BTN.B,
  CM_BTN.A,
  CM_BTN.B,
] as const

export interface FrontendAchievementGamepadData {
  connected?: boolean
  buttons?: number
  leftStick?: Array<{ x: number; y: number }>
}

export interface FrontendAchievementTrigger {
  processGamepadData(data: FrontendAchievementGamepadData): boolean
}

export interface FrontendAchievementDefinition {
  id: string
  trigger: FrontendAchievementTrigger
}

interface FrontendAchievementBridgeOptions {
  achievements: FrontendAchievementDefinition[]
  postMessage: (message: string) => void
  isDisabled?: () => boolean
  log?: (message: string) => void
}

interface ButtonSequenceTriggerOptions {
  label?: string
  includeLeftStickDirections?: boolean
  log?: (message: string) => void
}

function hasSingleBit(value: number): boolean {
  return value !== 0 && (value & (value - 1)) === 0
}

function normalizeSequences(sequenceOrAlternatives: readonly number[] | readonly (readonly number[])[]): readonly (readonly number[])[] {
  if (sequenceOrAlternatives.length === 0) return []
  return typeof sequenceOrAlternatives[0] === 'number'
    ? [sequenceOrAlternatives as readonly number[]]
    : sequenceOrAlternatives as readonly (readonly number[])[]
}

function buttonName(button: number): string {
  const found = Object.entries(CM_BTN).find(([, mask]) => mask === button)
  return found ? found[0] : `0x${button.toString(16)}`
}

function resolveLeftStickDirection(data: FrontendAchievementGamepadData): number {
  const latest = data.leftStick?.[data.leftStick.length - 1]
  if (!latest) return 0

  const absX = Math.abs(latest.x)
  const absY = Math.abs(latest.y)
  const threshold = 0.65
  const dominance = 1.2

  if (absY >= threshold && absY >= absX * dominance) {
    return latest.y > 0 ? CM_BTN.UP : CM_BTN.DOWN
  }
  if (absX >= threshold && absX >= absY * dominance) {
    return latest.x > 0 ? CM_BTN.RIGHT : CM_BTN.LEFT
  }
  return 0
}

function longestSuffixPrefixLength(inputs: readonly number[], sequences: readonly (readonly number[])[]): number {
  let best = 0
  for (const sequence of sequences) {
    const maxLength = Math.min(inputs.length, sequence.length)
    for (let length = maxLength; length > best; --length) {
      const offset = inputs.length - length
      let matched = true
      for (let i = 0; i < length; ++i) {
        if (inputs[offset + i] !== sequence[i]) {
          matched = false
          break
        }
      }
      if (matched) {
        best = length
        break
      }
    }
  }
  return best
}

export function createButtonSequenceTrigger(
  sequenceOrAlternatives: readonly number[] | readonly (readonly number[])[],
  options: ButtonSequenceTriggerOptions = {}
): FrontendAchievementTrigger {
  const sequences = normalizeSequences(sequenceOrAlternatives)
  const maxSequenceLength = sequences.reduce((max, sequence) => Math.max(max, sequence.length), 0)
  const trackedButtonMask = sequences
    .flatMap((sequence) => [...sequence])
    .reduce((mask, button) => mask | button, 0)
  let previousButtons = 0
  let previousStickDirection = 0
  let recentInputs: number[] = []

  const logInput = (message: string): void => {
    const label = options.label ? ` ${options.label}` : ''
    options.log?.(`[Steam] Achievement input${label}: ${message}`)
  }

  return {
    processGamepadData(data: FrontendAchievementGamepadData): boolean {
      if (data.connected === false) {
        previousButtons = 0
        previousStickDirection = 0
        recentInputs = []
        return false
      }

      const buttons = data.buttons ?? previousButtons
      const newlyPressedButtons = buttons & ~previousButtons
      const newlyPressed = newlyPressedButtons & trackedButtonMask
      previousButtons = buttons

      const unrelatedButtons = newlyPressedButtons & ~trackedButtonMask
      if (unrelatedButtons !== 0) {
        if (recentInputs.length > 0) {
          recentInputs = []
        }
        if (options.log) {
          logInput(
            `reset by unrelated buttons 0x${unrelatedButtons.toString(16).toUpperCase()}`
          )
        }
        if (newlyPressed === 0) {
          return false
        }
      }

      if (newlyPressed === 0) {
        if (!options.includeLeftStickDirections) {
          return false
        }

        const stickDirection = resolveLeftStickDirection(data)
        if (stickDirection === 0) {
          previousStickDirection = 0
          return false
        }
        if (stickDirection === previousStickDirection) {
          return false
        }
        previousStickDirection = stickDirection
        recentInputs.push(stickDirection)
      } else {
        previousStickDirection = 0
        recentInputs.push(newlyPressed)
      }

      if (newlyPressed !== 0 && !hasSingleBit(newlyPressed)) {
        recentInputs = []
        if (options.log) {
          logInput(
            `reset by simultaneous tracked buttons 0x${newlyPressed.toString(16).toUpperCase()}`
          )
        }
        return false
      }

      if (recentInputs.length > maxSequenceLength) {
        recentInputs.shift()
      }

      const progress = longestSuffixPrefixLength(recentInputs, sequences)
      if (options.log && progress > 0) {
        const currentInput = recentInputs[recentInputs.length - 1]
        logInput(`${buttonName(currentInput)} (${progress}/${maxSequenceLength})`)
      }

      if (recentInputs.length < maxSequenceLength) {
        return false
      }

      return sequences.some((sequence) => {
        if (sequence.length !== recentInputs.length) {
          return false
        }
        return sequence.every((button, index) => recentInputs[index] === button)
      })
    },
  }
}

export function createContraCodeDetector() {
  const trigger = createButtonSequenceTrigger(CONTRA_CODE_SEQUENCE)
  let unlocked = false

  return {
    processButtons(buttons: number): boolean {
      if (unlocked) return false
      const matched = trigger.processGamepadData({ connected: true, buttons })
      if (!matched) return false

      unlocked = true
      return true
    },
  }
}

export function createFrontendAchievementDefinitions(options: { log?: (message: string) => void } = {}): FrontendAchievementDefinition[] {
  return [
    {
      id: CONTRA_CODE_ACHIEVEMENT_ID,
      trigger: createButtonSequenceTrigger(
        [CONTRA_CODE_SEQUENCE, CONTRA_CODE_SEQUENCE_NINTENDO_PHYSICAL],
        { label: CONTRA_CODE_ACHIEVEMENT_ID, log: options.log }
      ),
    },
  ]
}

export function createFrontendAchievementBridge(options: FrontendAchievementBridgeOptions) {
  const unlockedAchievements = new Set<string>()

  function requestUnlock(achievementId: string) {
    options.log?.(`[Steam] Frontend achievement unlock requested: ${achievementId}`)
    options.postMessage(JSON.stringify({
      type: FRONTEND_ACHIEVEMENT_IPC_TYPE,
      achievement: achievementId,
    }))
  }

  return {
    processGamepadData(data: FrontendAchievementGamepadData) {
      if (options.isDisabled?.()) return

      for (const achievement of options.achievements) {
        if (unlockedAchievements.has(achievement.id)) {
          continue
        }

        if (!achievement.trigger.processGamepadData(data)) {
          continue
        }

        unlockedAchievements.add(achievement.id)
        requestUnlock(achievement.id)
      }
    },
  }
}
