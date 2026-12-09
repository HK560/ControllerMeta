export interface DsHardwareSection {
  buildTime?: string
  hwInfoHex?: string
  deviceInfoHex?: string
  fwTypeHex?: string
  swSeriesHex?: string
  updateVersion?: string
  sblFwVersion?: string
  mainFwVersion?: string
  dspFwVersion?: string
  mcuDspFwVersion?: string
  btPatchVersion?: string
  pcbaId?: string
  serialNumber?: string
  colorCode?: string
  boardModel?: string
  assemblePartsInfo?: string
  batteryBarcode?: string
  vcmLeftBarcode?: string
  vcmRightBarcode?: string
  uniqueId?: string
  btMacAddress?: string
  touchpadId?: string
  touchpadFwVersion?: string
  batteryVoltage?: string
}

export interface DsDiagnosticsSection {
  available: boolean
  fullBlock?: boolean
  totalRecordCount?: number
  totalActiveTime?: number
  totalChargeTime?: number
  hapticDeviceActiveTime?: number
  adaptiveTriggerLeftActiveTime?: number
  adaptiveTriggerRightActiveTime?: number
  usbConnectCount?: number
  bluetoothConnectCount?: number
  bluetoothConnectTimeoutCount?: number
  usbSdpDetectCount?: number
  usbCdpDetectCount?: number
  usbDcpDetectCount?: number
  usbTypec15DetectCount?: number
  usbTypec30DetectCount?: number
  usbUnknownDetectCount?: number
  batteryChargerConnectCount?: number
  batteryChargeCount?: number
  batteryFullChargeCount?: number
  headsetDetectCount?: number
  headphoneDetectCount?: number
  batteryChargeVoltageErrorCount?: number
  batteryChargeTemperatureErrorCount?: number
  batteryChargePmicErrorCount?: number
  subcpuStartupErrorCount?: number
  authChallengeCount?: number
  authSuccessCount?: number
  authFailCount?: number
  buttons?: Record<string, number>
}

export interface DsDiagnosticsPayload {
  connected: boolean
  error?: string
  deviceName?: string
  model?: string
  isEdge?: boolean
  connectionType?: string
  vendorId?: number
  productId?: number
  hardware?: DsHardwareSection
  diagnostics?: DsDiagnosticsSection
}

export interface LabeledRow {
  labelKey: string
  value: string
  highlight?: boolean
}

export interface NumericRow {
  labelKey: string
  value: number
}
