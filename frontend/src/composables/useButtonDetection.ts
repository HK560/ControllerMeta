import { readonly, ref, type Ref } from 'vue'

import type { GamepadDataPayload } from '../types/ipc'
import {
  createButtonDetectionRecorder,
  createDpadCrosstalkRecorder,
  type ButtonDetectionEvent,
  type ButtonDetectionPauseReason,
  type ButtonDetectionSample,
  type ButtonDetectionSnapshot,
  type ButtonDetectionStatus,
  type ControllerLayout,
  type DpadCrosstalkEntry,
  type DpadCrosstalkSnapshot,
  type DpadCrosstalkStatus,
} from '../utils/buttonDetection'
import { resolveControllerLayout } from '../utils/buttonPresentation'

export type ButtonDetectionMessage = GamepadDataPayload

export interface ButtonDetectionControllerOptions {
  readonly monotonicNow?: () => number
  readonly epochNow?: () => number
}

export interface ButtonDetectionController {
  readonly status: Readonly<Ref<ButtonDetectionStatus>>
  readonly historyVersion: Readonly<Ref<number>>
  readonly pauseReason: Readonly<Ref<ButtonDetectionPauseReason>>
  readonly dpadCrosstalkStatus: Readonly<Ref<DpadCrosstalkStatus>>
  readonly dpadCrosstalkVersion: Readonly<Ref<number>>
  setPageActive(active: boolean): void
  start(sample: ButtonDetectionSample, nowMs?: number, epochMs?: number): void
  pause(reason?: ButtonDetectionPauseReason, nowMs?: number): void
  clear(sample: ButtonDetectionSample, nowMs?: number, epochMs?: number): void
  processMessage(
    msg: ButtonDetectionMessage,
    selectedDeviceId?: string,
    nowMs?: number,
    epochMs?: number,
  ): void
  handleDisconnect(nowMs?: number): void
  historyEntry(index: number): ButtonDetectionEvent | undefined
  snapshot(nowMs?: number): ButtonDetectionSnapshot
  historyLength(): number
  isRecording(): boolean
  startDpadCrosstalk(
    sample: ButtonDetectionSample,
    target: number,
    includeDiagonals?: boolean,
    nowMs?: number,
    independentCounting?: boolean,
  ): void
  stopDpadCrosstalk(): void
  resetDpadCrosstalk(): void
  dpadCrosstalkEntry(index: number): DpadCrosstalkEntry | undefined
  dpadCrosstalkSnapshot(): DpadCrosstalkSnapshot
}

interface RawSampleMetadata {
  readonly deviceName: string
  readonly profileName: string
  readonly dataSource: string
  readonly protocol: string
}

interface LatestRawSample {
  readonly sample: ButtonDetectionSample
  readonly metadata: RawSampleMetadata
}

function defaultMonotonicNow(): number {
  return globalThis.performance?.now() ?? Date.now()
}

function emptyMetadata(): RawSampleMetadata {
  return {
    deviceName: '',
    profileName: '',
    dataSource: '',
    protocol: '',
  }
}

function fallbackDeviceKey(metadata: RawSampleMetadata): string {
  return [
    metadata.deviceName,
    metadata.dataSource,
    metadata.protocol,
  ].map(value => `${value.length}:${value}`).join('|')
}

function valueKey(prefix: string, value: string | number): string {
  return `${prefix}:${String(value)}`
}

function hasFallbackIdentityChange(
  msg: ButtonDetectionMessage,
  previous: RawSampleMetadata,
): boolean {
  return (
    (msg.deviceName !== undefined && msg.deviceName !== previous.deviceName)
    || (msg.dataSource !== undefined && msg.dataSource !== previous.dataSource)
    || (msg.protocol !== undefined && msg.protocol !== previous.protocol)
  )
}

function mergeMetadata(
  msg: ButtonDetectionMessage,
  previous: RawSampleMetadata | undefined,
): RawSampleMetadata {
  return {
    deviceName: msg.deviceName ?? previous?.deviceName ?? '',
    profileName: msg.profileName ?? previous?.profileName ?? '',
    dataSource: msg.dataSource ?? previous?.dataSource ?? '',
    protocol: msg.protocol ?? previous?.protocol ?? '',
  }
}

function currentMessageMetadata(msg: ButtonDetectionMessage): RawSampleMetadata {
  return {
    deviceName: msg.deviceName ?? '',
    profileName: msg.profileName ?? '',
    dataSource: msg.dataSource ?? '',
    protocol: msg.protocol ?? '',
  }
}

function resolveDeviceKey(
  msg: ButtonDetectionMessage,
  selectedDeviceId: string,
  metadata: RawSampleMetadata,
  previous: LatestRawSample | null,
): string {
  if (selectedDeviceId) {
    return valueKey('selected', selectedDeviceId)
  }
  if (msg.steamHandle) {
    return valueKey('steam', msg.steamHandle)
  }
  if (msg.deviceId) {
    return valueKey('device', msg.deviceId)
  }
  if (msg.port !== undefined) {
    return valueKey('port', msg.port)
  }
  if (
    previous !== null
    && !previous.sample.deviceKey.startsWith('selected:')
    && !hasFallbackIdentityChange(msg, previous.metadata)
  ) {
    return previous.sample.deviceKey
  }
  return fallbackDeviceKey(metadata)
}

export function createButtonDetectionController(
  options: ButtonDetectionControllerOptions = {},
): ButtonDetectionController {
  const monotonicNow = options.monotonicNow ?? defaultMonotonicNow
  const epochNow = options.epochNow ?? Date.now
  const recorder = createButtonDetectionRecorder()
  const dpadRecorder = createDpadCrosstalkRecorder()
  const explicitLayoutByDevice = new Map<string, ControllerLayout>()
  const mutableStatus = ref<ButtonDetectionStatus>(recorder.status)
  const mutableHistoryVersion = ref(0)
  const mutablePauseReason = ref<ButtonDetectionPauseReason>(recorder.pauseReason)
  const mutableDpadCrosstalkStatus = ref<DpadCrosstalkStatus>(dpadRecorder.status)
  const mutableDpadCrosstalkVersion = ref(0)
  let latestRawSample: LatestRawSample | null = null
  let pageActive = false

  const syncRecorderState = (): void => {
    if (mutableStatus.value !== recorder.status) {
      mutableStatus.value = recorder.status
    }
    if (mutablePauseReason.value !== recorder.pauseReason) {
      mutablePauseReason.value = recorder.pauseReason
    }
    if (mutableDpadCrosstalkStatus.value !== dpadRecorder.status) {
      mutableDpadCrosstalkStatus.value = dpadRecorder.status
    }
  }

  const resolveSampleLayout = (
    msg: ButtonDetectionMessage,
    deviceKey: string,
    metadata: RawSampleMetadata,
  ): ControllerLayout => {
    if (msg.layoutType !== undefined) {
      const layout = resolveControllerLayout(msg.layoutType)
      explicitLayoutByDevice.set(deviceKey, layout)
      return layout
    }

    const explicitLayout = explicitLayoutByDevice.get(deviceKey)
    if (explicitLayout !== undefined) {
      return explicitLayout
    }

    const isSteamInput =
      metadata.dataSource === 'steaminput'
      || metadata.protocol === 'SteamInput'
      || msg.dataSource === 'steaminput'
      || msg.protocol === 'SteamInput'
      || !!msg.steamInputActive
      || !!msg.steamHandle

    const candidateName = [metadata.deviceName, msg.steamInputType].filter(Boolean).join(' ')
    const resolved = resolveControllerLayout(
      undefined,
      metadata.profileName,
      candidateName,
    )

    if (resolved === 'generic' && isSteamInput) {
      return 'xbox'
    }

    return resolved
  }

  const mergeRawSample = (
    msg: ButtonDetectionMessage,
    selectedDeviceId: string,
  ): ButtonDetectionSample => {
    const previous = latestRawSample
    let metadata = mergeMetadata(msg, previous?.metadata)
    let deviceKey = resolveDeviceKey(
      msg,
      selectedDeviceId,
      metadata,
      previous,
    )
    const isSameDevice = previous?.sample.deviceKey === deviceKey

    if (!isSameDevice) {
      metadata = currentMessageMetadata(msg)
      deviceKey = resolveDeviceKey(msg, selectedDeviceId, metadata, null)
    }

    const sample: ButtonDetectionSample = {
      connected: msg.connected !== false,
      deviceKey,
      buttons: msg.buttons ?? (isSameDevice ? previous.sample.buttons : 0),
      triggerL: msg.triggerL ?? (isSameDevice ? previous.sample.triggerL : 0),
      triggerR: msg.triggerR ?? (isSameDevice ? previous.sample.triggerR : 0),
      layout: resolveSampleLayout(msg, deviceKey, metadata),
    }
    latestRawSample = { sample, metadata }
    return sample
  }

  const alignLifecycleSample = (
    sample: ButtonDetectionSample,
  ): ButtonDetectionSample => {
    if (latestRawSample === null) {
      return sample
    }
    return {
      ...sample,
      deviceKey: latestRawSample.sample.deviceKey,
    }
  }

  return {
    status: readonly(mutableStatus),
    historyVersion: readonly(mutableHistoryVersion),
    pauseReason: readonly(mutablePauseReason),
    dpadCrosstalkStatus: readonly(mutableDpadCrosstalkStatus),
    dpadCrosstalkVersion: readonly(mutableDpadCrosstalkVersion),

    setPageActive(active: boolean): void {
      pageActive = active
      if (!active) {
        if (recorder.status === 'recording') {
          recorder.pause(monotonicNow(), 'view_left')
        }
        if (dpadRecorder.status === 'recording') {
          dpadRecorder.stop()
          mutableDpadCrosstalkVersion.value += 1
        }
        latestRawSample = null
        explicitLayoutByDevice.clear()
      }
      syncRecorderState()
    },

    start(sample, nowMs, epochMs): void {
      recorder.start(
        alignLifecycleSample(sample),
        nowMs ?? monotonicNow(),
        epochMs ?? epochNow(),
      )
      syncRecorderState()
    },

    pause(reason = null, nowMs): void {
      recorder.pause(nowMs ?? monotonicNow(), reason)
      syncRecorderState()
    },

    clear(sample, nowMs, epochMs): void {
      recorder.clear(
        alignLifecycleSample(sample),
        nowMs ?? monotonicNow(),
        epochMs ?? epochNow(),
      )
      mutableHistoryVersion.value += 1
      syncRecorderState()
    },

    processMessage(msg, selectedDeviceId = '', nowMs, epochMs): void {
      if (!pageActive) {
        return
      }

      const sample = mergeRawSample(msg, selectedDeviceId)
      const shouldRecordButtons = recorder.status === 'recording'
      const shouldRecordDpad = dpadRecorder.status === 'recording'
      const currentNowMs = shouldRecordButtons || shouldRecordDpad
        ? nowMs ?? monotonicNow()
        : 0
      if (shouldRecordButtons) {
        const event = recorder.consume(
          sample,
          currentNowMs,
          epochMs ?? epochNow(),
        )
        if (event !== null) {
          mutableHistoryVersion.value += 1
        }
      }
      if (shouldRecordDpad) {
        const previousStatus = dpadRecorder.status
        const entry = dpadRecorder.consume(sample, currentNowMs)
        if (entry !== null || dpadRecorder.status !== previousStatus) {
          mutableDpadCrosstalkVersion.value += 1
        }
      }
      syncRecorderState()
    },

    handleDisconnect(nowMs): void {
      if (!pageActive) {
        return
      }

      const previous = latestRawSample
      const sample: ButtonDetectionSample = {
        connected: false,
        deviceKey: previous?.sample.deviceKey ?? fallbackDeviceKey(emptyMetadata()),
        buttons: 0,
        triggerL: 0,
        triggerR: 0,
        layout: previous?.sample.layout ?? 'generic',
      }
      latestRawSample = {
        sample,
        metadata: previous?.metadata ?? emptyMetadata(),
      }

      if (recorder.status === 'recording') {
        recorder.consume(sample, nowMs ?? monotonicNow(), 0)
      }
      if (dpadRecorder.status === 'recording') {
        dpadRecorder.consume(sample, nowMs ?? monotonicNow())
        mutableDpadCrosstalkVersion.value += 1
      }
      syncRecorderState()
    },

    historyEntry(index): ButtonDetectionEvent | undefined {
      return recorder.historyAtNewest(index)
    },

    snapshot(nowMs): ButtonDetectionSnapshot {
      return recorder.getSnapshot(nowMs ?? monotonicNow())
    },

    historyLength(): number {
      return recorder.historyLength
    },

    isRecording(): boolean {
      return recorder.status === 'recording'
    },

    startDpadCrosstalk(sample, target, includeDiagonals = true, nowMs, independentCounting = false): void {
      dpadRecorder.start(
        alignLifecycleSample(sample),
        target,
        nowMs ?? monotonicNow(),
        includeDiagonals,
        independentCounting,
      )
      mutableDpadCrosstalkVersion.value += 1
      syncRecorderState()
    },

    stopDpadCrosstalk(): void {
      const previousStatus = dpadRecorder.status
      dpadRecorder.stop()
      if (dpadRecorder.status !== previousStatus) {
        mutableDpadCrosstalkVersion.value += 1
      }
      syncRecorderState()
    },

    resetDpadCrosstalk(): void {
      dpadRecorder.reset()
      mutableDpadCrosstalkVersion.value += 1
      syncRecorderState()
    },

    dpadCrosstalkEntry(index): DpadCrosstalkEntry | undefined {
      return dpadRecorder.historyAt(index)
    },

    dpadCrosstalkSnapshot(): DpadCrosstalkSnapshot {
      return dpadRecorder.getSnapshot()
    },
  }
}

const defaultController = createButtonDetectionController()

export const buttonDetectionStatus = defaultController.status
export const buttonDetectionHistoryVersion = defaultController.historyVersion
export const buttonDetectionPauseReason = defaultController.pauseReason
export const dpadCrosstalkStatus = defaultController.dpadCrosstalkStatus
export const dpadCrosstalkVersion = defaultController.dpadCrosstalkVersion

export function setButtonDetectionPageActive(active: boolean): void {
  defaultController.setPageActive(active)
}

export function startButtonDetection(
  sample: ButtonDetectionSample,
  nowMs?: number,
  epochMs?: number,
): void {
  defaultController.start(sample, nowMs, epochMs)
}

export function pauseButtonDetection(
  reason?: ButtonDetectionPauseReason,
  nowMs?: number,
): void {
  defaultController.pause(reason, nowMs)
}

export function clearButtonDetection(
  sample: ButtonDetectionSample,
  nowMs?: number,
  epochMs?: number,
): void {
  defaultController.clear(sample, nowMs, epochMs)
}

export function processButtonDetectionMessage(
  msg: ButtonDetectionMessage,
  selectedDeviceId = '',
  nowMs?: number,
  epochMs?: number,
): void {
  defaultController.processMessage(msg, selectedDeviceId, nowMs, epochMs)
}

export function handleButtonDetectionDisconnect(nowMs?: number): void {
  defaultController.handleDisconnect(nowMs)
}

export function getButtonDetectionHistoryEntry(
  index: number,
): ButtonDetectionEvent | undefined {
  return defaultController.historyEntry(index)
}

export function getButtonDetectionSnapshot(
  nowMs?: number,
): ButtonDetectionSnapshot {
  return defaultController.snapshot(nowMs)
}

export function getButtonDetectionHistoryLength(): number {
  return defaultController.historyLength()
}

export function isButtonDetectionRecording(): boolean {
  return defaultController.isRecording()
}

export function startDpadCrosstalkDetection(
  sample: ButtonDetectionSample,
  target: number,
  includeDiagonals = true,
  nowMs?: number,
  independentCounting = false,
): void {
  defaultController.startDpadCrosstalk(sample, target, includeDiagonals, nowMs, independentCounting)
}

export function stopDpadCrosstalkDetection(): void {
  defaultController.stopDpadCrosstalk()
}

export function resetDpadCrosstalkDetection(): void {
  defaultController.resetDpadCrosstalk()
}

export function getDpadCrosstalkHistoryEntry(
  index: number,
): DpadCrosstalkEntry | undefined {
  return defaultController.dpadCrosstalkEntry(index)
}

export function getDpadCrosstalkSnapshot(): DpadCrosstalkSnapshot {
  return defaultController.dpadCrosstalkSnapshot()
}
