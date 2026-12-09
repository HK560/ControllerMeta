export interface DeviceDumpProtocolDriverNode {
  service: string
  className: string
  description: string
}

export interface DeviceDumpProtocolCapabilities {
  containerId: string
  activeProtocol: string
  hidProtocol: string
  hidProtocolReason: string
  driverProtocols: string[]
  apiSupport: string[]
  driverNodes: DeviceDumpProtocolDriverNode[]
}

export interface NotableDriverDump {
  driver: string
  category: string
  note: string
}

export interface UsbEndpointDump {
  endpointAddress: number
  endpointAddressHex: string
  direction: string
  transferType: string
  maxPacketSize: number
  bInterval: number
  pollingIntervalMs: number
  nominalPollingRateHz: number
}

export interface UsbInfoDump {
  available: boolean
  reason: string
  hubInstanceId: string
  usbDeviceInstanceId: string
  portNumber?: number
  deviceAddress?: number
  speedRaw?: number
  speedName?: string
  bcdUsb?: number
  bcdUsbStr?: string
  bcdDevice?: number
  bcdDeviceStr?: string
  deviceClass?: number
  deviceSubClass?: number
  deviceProtocol?: number
  maxPacketSize0?: number
  numConfigurations?: number
  currentConfigurationValue?: number
  connectionStatus?: number
  connectionStatusName?: string
  isHub?: boolean
  endpoints?: UsbEndpointDump[]
}

export interface PnpNodeDump {
  instanceId: string
  parentInstanceId: string
  inContainer: boolean
  isPresent: boolean
  isStarted?: boolean
  statusHex: string
  statusFlags: string[]
  problemCode: number
  problemName: string
  friendlyName: string
  deviceDesc: string
  busReportedDeviceDesc: string
  manufacturer: string
  className: string
  classGuid: string
  enumerator: string
  service: string
  upperFilters: string[]
  lowerFilters: string[]
  driverKey: string
  driverVersion: string
  driverDate: string
  driverProvider: string
  driverInfPath: string
  driverInfSection: string
  locationInfo: string
  locationPaths: string[]
  hardwareIds: string[]
  compatibleIds: string[]
  deviceAddress?: number
  children?: PnpNodeDump[]
}

export interface HidLinkCollectionDump {
  index: number
  usagePage: number
  usagePageName: string
  usage: number
  usageName: string
  parent: number
  numberOfChildren: number
  nextSibling: number
  firstChild: number
  collectionType: number
  collectionTypeName: string
  isAlias: boolean
}

export interface HidValueCapDump {
  usagePage: number
  usagePageName: string
  usageMin: number
  usageMax: number
  usageName: string
  isRange: boolean
  reportId: number
  bitSize: number
  reportCount: number
  logicalMin: number
  logicalMax: number
  physicalMin: number
  physicalMax: number
  units: number
  isAbsolute: boolean
  hasNull: boolean
  linkCollection: number
}

export interface HidButtonCapDump {
  usagePage: number
  usagePageName: string
  usageMin: number
  usageMax: number
  usageName: string
  count: number
  isRange: boolean
  reportId: number
  dataIndexMin: number
  dataIndexMax: number
  linkCollection: number
}

export interface HidInterfaceDump {
  path: string
  instanceId: string
  containerId: string
  inRawInput: boolean
  isGamepadClass: boolean
  queryOpenOk: boolean
  queryOpenErrorCode: number
  queryOpenError: string
  readAccessOk: boolean
  readAccessErrorCode: number
  readAccessError: string
  vendorId: number
  productId: number
  versionNumber: number
  manufacturerString: string
  productString: string
  serialNumberString: string
  inputBufferCount: number
  hasCaps: boolean
  usagePage: number
  usagePageName: string
  usage: number
  usageName: string
  inputReportByteLength: number
  outputReportByteLength: number
  featureReportByteLength: number
  numberLinkCollectionNodes: number
  numberInputButtonCaps: number
  numberInputValueCaps: number
  numberInputDataIndices: number
  numberOutputButtonCaps: number
  numberOutputValueCaps: number
  numberOutputDataIndices: number
  numberFeatureButtonCaps: number
  numberFeatureValueCaps: number
  numberFeatureDataIndices: number
  inputReportIds: number[]
  outputReportIds: number[]
  featureReportIds: number[]
  linkCollections: HidLinkCollectionDump[]
  inputValueCaps: HidValueCapDump[]
  outputValueCaps: HidValueCapDump[]
  featureValueCaps: HidValueCapDump[]
  inputButtonCaps: HidButtonCapDump[]
  outputButtonCaps: HidButtonCapDump[]
  featureButtonCaps: HidButtonCapDump[]
}

export interface ControllerMetaRuntimeDump {
  id: string
  name: string
  driverName: string
  layoutType: string
  protocol: string
  dataSource: string
  vendorId: number
  productId: number
  containerId: string
  isConnected: boolean
  hasProfile: boolean
  hasProtocolHandler: boolean
  hasIMU: boolean
  hasNativeRumble: boolean
  hasAdaptiveTriggers: boolean
  supportsXInput: boolean
  xinputIndex: number
  resolvedXInputIndex: number
  steamInputHandle: number
  matchedProfile: string
  matchMode: string
  reportRateHz: number
  jitterMs: number
  latencyMs: number
  directPollActive: boolean
  hidWriteHandleOpen: boolean
  pairingMethod: string
  triggerSource: string
  hasXInputTriggers: boolean
}

export interface XInputSlotDump {
  userIndex: number
  packetNumber: number
  type: number
  subType: number
  subTypeName: string
  flags: number
  flagsHex: string
  flagNames: string[]
  supportedButtonsMask: number
  supportedButtonsHex: string
  supportsVibration: boolean
  leftMotorResolution: number
  rightMotorResolution: number
  batteryQueryAvailable: boolean
  batteryType: string
  batteryLevel: string
}

export interface DirectInputDeviceDump {
  instanceGuid: string
  productGuid: string
  vendorId: number
  productId: number
  productName: string
  instanceName: string
  devType: number
  devTypeHex: string
  devTypeName: string
  capsFlags: number
  capsFlagsHex: string
  capsFlagNames: string[]
  axes: number
  buttons: number
  povs: number
  ffSamplePeriod: number
  ffMinTimeResolution: number
  firmwareRevision: number
  hardwareRevision: number
  ffDriverVersion: number
  joystickId: number
  hidPath: string
  isXInputIG: boolean
  containerId: string
}

export interface GameInputDeviceDump {
  id: string
  displayName: string
  pnpPath: string
  containerId: string
  vendorId: number
  productId: number
  revisionNumber: number
  supportedInputMask: number
  supportedInputHex: string
  supportedInputNames: string[]
  supportedRumbleMask: number
  supportedRumbleNames: string[]
  hasMotion: boolean
}

export interface SteamInputDeviceDump {
  handle: number
  handleStr?: string
  handleHex: string
  typeName: string
  typeId: number
  gamepadIndex: number
  hasMotion: boolean
}

export interface BlockedRecordDump {
  protocol: string
  displayName: string
  matchedRuleId: string
  blockReason: string
  propagateToContainer: boolean
  devicePath: string
  instanceId: string
  containerId: string
  service: string
  vendorId: number
  productId: number
}

export interface DiagnosticHintDump {
  severity: 'info' | 'warn' | 'error'
  code: string
  params: Record<string, string>
}

export interface PhysicalDeviceDump {
  key: string
  containerId: string
  containerIdGuid: string
  displayName: string
  manufacturer: string
  serialNumber: string
  vendorId: number
  productId: number
  vidHex: string
  pidHex: string
  versionNumber: number
  bcdDeviceStr: string
  transport: string
  protocolCapabilities: DeviceDumpProtocolCapabilities
  notableDrivers: NotableDriverDump[]
  usbInfo: UsbInfoDump
  deviceTree: PnpNodeDump[]
  pnpNodes: PnpNodeDump[]
  hidInterfaces: HidInterfaceDump[]
  controllerMetaDevices: ControllerMetaRuntimeDump[]
  xinputSlots: XInputSlotDump[]
  directInputDevices: DirectInputDeviceDump[]
  gameInputDevices: GameInputDeviceDump[]
  steamInputDevices: SteamInputDeviceDump[]
  blockedRecords: BlockedRecordDump[]
  diagnostics: DiagnosticHintDump[]
}

export interface LoadedModuleDump {
  name: string
  path: string
  version?: string
  error: number
}

export interface GameInputServiceDump {
  name: string
  displayName: string
  state: number
  stateName: string
  processId: number
  startType?: number
  binaryPath?: string
  suspectedStalled?: boolean
  configError?: number
}

export interface DumpEnvironment {
  osMajor?: number
  osMinor?: number
  osBuild?: number
  pointerBits?: number
  processId?: number
  processIsForeground?: boolean
  loadedModules?: {
    error: number
    entries: LoadedModuleDump[]
  }
  gameInputServices?: {
    error: number
    entries: GameInputServiceDump[]
  }
  xinput?: {
    available: boolean
    loadedDll: string
    dllVersion: string
    supportsGuideButton: boolean
    supportsBatteryQuery: boolean
  }
  directInput?: {
    available: boolean
    attachedCount: number
  }
  gameInput?: {
    runtimeUnsupported: boolean
    deviceCount: number
  }
  steam?: {
    isSteamBuild: boolean
    isAvailable: boolean
    controllerCount: number
  }
  controllerMeta?: {
    unifiedRecognitionEnabled: boolean
    unifiedRecognitionDegraded: boolean
    directHidMode: boolean
    crossProtocolAssistsEnabled: boolean
    filterRuleCount: number
    activeManagedCount: number
  }
}

export interface DeviceDumpSummary {
  physicalDeviceCount: number
  hidInterfaceCount: number
  xinputSlotCount: number
  directInputCount: number
  gameInputCount: number
  steamInputCount: number
  blockedDeviceCount: number
}

export interface DeviceDumpReport {
  schemaVersion: number
  generatedAt: string
  scanDurationMs: number
  includePhantomNodes: boolean
  includeAllHidSiblings: boolean
  summary: DeviceDumpSummary
  devices: PhysicalDeviceDump[]
  unpairedApis: {
    xinput: XInputSlotDump[]
    steamInput: SteamInputDeviceDump[]
  }
  blockedDevices: BlockedRecordDump[]
  environment: DumpEnvironment
}
