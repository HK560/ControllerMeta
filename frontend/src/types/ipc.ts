/**
 * ipc.ts
 * Standardizing the IPC message structures and global state for ControllerMeta.
 */

export interface Vec2 {
  x: number;
  y: number;
}

export interface StickPoint extends Vec2 {
  t: number; // performance.now() timestamp
  rawX?: number;
  rawY?: number;
}

export interface DebugAxis {
  page: number;
  usage: number;
  raw: number;
  norm: number;
  min: number;
  max: number;
  bits: number;
  role?: string;
}

export interface HidMonitorPayload {
  type: 'hid_monitor_data';
  data: {
    enabled?: boolean;
    connected?: boolean;
    unsupported?: boolean;
    error?: string;
    device?: {
      name?: string;
      protocol?: string;
      connectionType?: string;
      controllerFamily?: string;
      dataSource?: string;
      vendorId?: number;
      productId?: number;
      devicePath?: string;
      usagePage?: number;
      usage?: number;
      inputReportByteLength?: number;
      outputReportByteLength?: number;
      featureReportByteLength?: number;
    };
    runtime?: {
      timestampUs?: number;
      reportId?: number;
      reportRateHz?: number;
      jitterMs?: number;
      latencyMs?: number;
      buttons?: number;
      buttonsHex?: string;
      triggerL?: number;
      triggerR?: number;
      leftStickX?: number;
      leftStickY?: number;
      rightStickX?: number;
      rightStickY?: number;
      hatAvailable?: boolean;
      hatValue?: number;
      hasProtocolHandler?: boolean;
      protocolName?: string;
    };
    rawInputReport?: {
      timestampUs?: number;
      reportId?: number;
      byteLength?: number;
      hex?: string;
      bytes?: number[];
    };
    buttons?: {
      pressedUsages?: number[];
      pressedConsumerUsages?: number[];
      guidePressed?: boolean;
    };
    axes?: Array<{
      usagePage: number;
      usage: number;
      raw: number;
      signedRaw: number;
      logicalMin: number;
      logicalMax: number;
      physicalMin: number;
      physicalMax: number;
      bitSize: number;
      reportCount: number;
      reportId: number;
      normalized: number;
      role: string;
    }>;
    descriptors?: {
      hidCaps?: Record<string, number>;
      inputValueCaps?: Record<string, number | boolean>[];
      outputValueCaps?: Record<string, number | boolean>[];
      featureValueCaps?: Record<string, number | boolean>[];
      inputButtonCaps?: Record<string, number | boolean>[];
      outputButtonCaps?: Record<string, number | boolean>[];
      featureButtonCaps?: Record<string, number | boolean>[];
      linkCollections?: Record<string, number | boolean>[];
      reportDescriptor?: {
        loaded?: boolean;
        available?: boolean;
        error?: string;
        payload?: { byteLength?: number; hex?: string; bytes?: number[] };
      };
      physicalDescriptor?: {
        loaded?: boolean;
        available?: boolean;
        error?: string;
        payload?: { byteLength?: number; hex?: string; bytes?: number[] };
      };
      preparsedData?: { byteLength?: number; hex?: string };
    };
    protocolNotes?: Record<string, string | boolean>;
  };
}

export interface HidMonitorProbeResultPayload {
  type: 'hid_monitor_probe_result';
  data: {
    featureReports?: Array<{
      reportId: number;
      byteLength: number;
      success?: boolean;
      hex?: string;
      bytes?: number[];
      error?: string;
    }>;
    errors?: string[];
    timestampUs?: number;
    error?: string;
  };
}

export interface IMUSample {
  gx: number;
  gy: number;
  gz: number;
  ax: number;
  ay: number;
  az: number;
  qx?: number;
  qy?: number;
  qz?: number;
  qw?: number;
  t: number;
}

export interface GyroCalibrationStatus {
  state: 'idle' | 'preparing' | 'collecting' | 'completed' | 'failed';
  progress: number;
  biasX?: number;
  biasY?: number;
  biasZ?: number;
  timestamp?: number;
}

export interface GamepadDataPayload {
  type: 'gamepad_data';
  connected?: boolean;
  dataSource?: DeviceDataSource;
  deviceName?: string;
  customName?: string;
  profileName?: string;
  layoutType?: 'xbox' | 'playstation' | 'ds4' | 'ds5' | 'dse' | 'nintendo' | 'generic';
  protocol?: string;
  samplingRate?: number;
  reportRate?: number;
  jitter?: number;
  latency?: number;
  buttons?: number;
  triggerL?: number;
  triggerR?: number;
  /**
   * 本次推送周期内数据源观测到的全部扳机值（0-255，最旧在前）。
   * 存在即代表该数据源支持按报文记录；空数组代表本周期没有新样本。
   */
  triggerBatchL?: number[];
  triggerBatchR?: number[];
  /** 因推送积压被覆盖的样本数（仅在实际丢弃时出现） */
  triggerBatchDropped?: number;
  /** 占位包（数据源尚未产出首帧）：不得计入扳机采样 */
  inputPending?: boolean;
  /** triggerL/R 由 XInput/GameInput 补强快照覆盖；批次仍来自 HID 报告 */
  triggerAssisted?: boolean;
  /** HID 报告中 LT/RT 为组合轴（同时按下会互相抵消） */
  triggerCombinedAxis?: boolean;
  triggerStopL?: number; // 0 = Full, 1 = Med, 2 = Short
  triggerStopR?: number; // 0 = Full, 1 = Med, 2 = Short
  hasAdaptiveTriggers?: boolean;
  batteryPercent?: number;
  batteryCharging?: boolean;
  touchpad?: Array<{ active: boolean; id: number; x: number; y: number }>;
  timestamp?: number;
  qpc?: string;
  hidActive?: boolean;
  xinputActive?: boolean;
  dinputActive?: boolean;
  gameInputActive?: boolean;
  steamInputActive?: boolean;
  steamInputType?: string;
  steamHandle?: string;
  pairingId?: string;
  deviceId?: string;
  port?: number;
  hasIMU?: boolean;
  leftStick?: StickPoint[];
  rightStick?: StickPoint[];
  newLatencySamples?: {
    t: Float64Array | number[];
    v: Float64Array | number[];
  };
  debugAxes?: DebugAxis[];
  latencyOnlyOnStickChange?: boolean;
  latencyRecording?: boolean;
  reportWindow?: number;
  vibrationLeft?: number;
  vibrationRight?: number;
  statsOnlyRawLatency?: boolean;
  isDirectActive?: boolean;
}

export interface IMUDataPayload {
  type: 'imu_data';
  samples: IMUSample[];
  calibrationStatus?: GyroCalibrationStatus;
}

export interface DeviceFeatures {
  gripRumble: boolean | null;
  leftTriggerRumble: boolean | null;
  rightTriggerRumble: boolean | null;
  adaptiveTriggers: boolean;
  motion: boolean;
  gyroCalibration: boolean;
  statsOnly: boolean;
  rawLatency: boolean;
  rumbleReason: string;
}

export interface DeviceInfo {
  id: string;
  name: string;
  connected: boolean;
  dataSource?: DeviceDataSource;
  protocol?: string;
  protocolLabel?: string;
  layoutType?: string;
  dataSourceLocked?: boolean;
  gameInputSupported?: boolean;
  xinputSupported?: boolean;
  xinputPaired?: boolean;
  xinputSelectable?: boolean;
  steamInputSupported?: boolean;
  steamType?: string;
  steamHandle?: string;
  features?: DeviceFeatures;
}

export type DeviceDataSource = 'auto' | 'xinput' | 'gameinput' | 'steaminput';

export interface DeviceListPayload {
  type: 'device_list';
  devices: DeviceInfo[];
  selectedId: string;
  rumbleSession?: string;
  unifiedDeviceRecognitionEnabled?: boolean;
  unifiedRecognitionDegraded?: boolean;
  blockedDeviceCount?: number;
  enabledFilterRuleCount?: number;
}

export interface LogPayload {
  type: 'log';
  level: 'info' | 'warn' | 'error';
  message: string;
}

export interface UISyncData {
  lang?: string;
  theme?: string;
  glass?: boolean | string;
  g_op?: number | string;
  g_bl?: number | string;
  bg_f?: string;
  bg_br?: number | string;
  bg_bl?: number | string;
  metrics_ms?: number | string;
}

export interface ThemeUpdatePayload {
  type: 'theme_update';
  theme?: string;
  ui_sync?: UISyncData;
}

export interface SettingsUpdatePayload {
  type: 'settings_update';
  maxPoints?: number;
}

export interface UISyncPayload {
  type: 'ui_sync';
  data: UISyncData;
}

export interface ClearLatencyHistoryPayload {
  type: 'clear_latency_history';
}

export interface UpdateCheckPayload {
  type: 'update_check_result';
  status: 'idle' | 'checking' | 'available' | 'up_to_date' | 'error';
  currentVersion?: string;
  latestVersion?: string;
  releaseUrl?: string;
  releaseNotes?: string;
  publishedAt?: string;
  downloadUrl?: string;
  autoUpdateAvailable?: boolean;
}

export interface UpdateDownloadProgressPayload {
  type: 'update_download_progress';
  downloaded: number;
  total: number;
  progress: number;
}

export interface UpdateDownloadCompletePayload {
  type: 'update_download_complete';
}

export interface UpdateDownloadCancelledPayload {
  type: 'update_download_cancelled';
}

export interface UpdateDownloadErrorPayload {
  type: 'update_download_error';
  error: string;
  code?: string;
}

export interface SteamStatusPayload {
  type: 'steam_status';
  available: boolean;
  isSteamBuild?: boolean;
  steamInputDataMode?: boolean;
  steamInputActive?: boolean;
  controllerCount?: number;
  controllers?: Array<{
    handle: number | string;
    type: string;
  }>;
}

export interface ToastPayload {
  type: 'toast_notification';
  message: string;
  level: 'success' | 'error' | 'warn' | 'info';
  duration?: number;
}

export interface DesktopOverlayItemPayload {
  id: string;
  templateId: 'gamepad' | 'sticks' | 'motion' | 'stats' | 'gyro';
  route: string;
  x: number;
  y: number;
  width: number;
  height: number;
  alwaysOnTop: boolean;
}

export interface DesktopOverlayListPayload {
  type: 'desktop_overlay_list' | 'desktop_overlay_state_changed';
  items: DesktopOverlayItemPayload[];
  editMode?: boolean;
}

export interface ToolWindowsChangedPayload {
  type: 'tool_windows_changed';
  openToolIds: string[];
}

export interface ToolResponsePayload {
  type: 'tool_response';
  toolId: string;
  requestId: string;
  ok: boolean;
  data?: unknown;
  error?: string;
}

export interface ToolEventPayload {
  type: 'tool_event';
  toolId: string;
  event: string;
  payload?: unknown;
}

export type BackendMessage =
  | { type: 'rumble_session'; session: string }
  | GamepadDataPayload
  | IMUDataPayload
  | HidMonitorPayload
  | HidMonitorProbeResultPayload
  | DeviceListPayload
  | LogPayload
  | UpdateCheckPayload
  | UpdateDownloadProgressPayload
  | UpdateDownloadCompletePayload
  | UpdateDownloadCancelledPayload
  | UpdateDownloadErrorPayload
  | SteamStatusPayload
  | ThemeUpdatePayload
  | SettingsUpdatePayload
  | UISyncPayload
  | ClearLatencyHistoryPayload
  | ToastPayload
  | DesktopOverlayListPayload
  | ToolWindowsChangedPayload
  | ToolResponsePayload
  | ToolEventPayload
  | SetAdaptiveTriggerPayload;

export type AdaptiveTriggerMode = 'off' | 'feedback' | 'weapon' | 'vibration' | 'slope' | 'machine';

export interface AdaptiveTriggerEffect {
  mode: AdaptiveTriggerMode;
  startPos?: number;
  endPos?: number;
  strength?: number;
  endStrength?: number;
  frequency?: number;
}

export interface SetAdaptiveTriggerPayload {
  type: 'set_adaptive_trigger';
  left?: AdaptiveTriggerEffect;
  right?: AdaptiveTriggerEffect;
}

export interface AppState {
  currentView: string;
  connected: boolean;
  deviceName: string;
  customName: string;
  profileName: string;
  layoutType: string;
  hasAdaptiveTriggers?: boolean;
  reportRate: number;
  latency: number;
  jitter: number;
  gamepadDataTick: number;
  totalSamples: number;
  buttons: number;
  triggerL: number;
  triggerR: number;
  hidActive: boolean;
  xinputActive: boolean;
  dinputActive: boolean;
  gameInputActive: boolean;
  steamInputActive: boolean;
  /** 当前推送包声明的数据源（auto / xinput / gameinput / steaminput），用于能力提示 */
  dataSource: string;
  /** 扳机实时值来自 XInput/GameInput 补强快照（批次仍取自 HID 逐报文数据） */
  triggerAssisted: boolean;
  /** 当前 HID 设备存在合轴扳机（LT/RT 互相抵消） */
  triggerCombinedAxis: boolean;
  triggerStepL: number;
  triggerStepR: number;
  leftStickCurrent: Vec2;
  rightStickCurrent: Vec2;
  debugAxes: DebugAxis[];
  logHistory: any[];
  maxSamples: number;
  backendLogs: any[];
  isMockMode: boolean;
  vibrationLeft: number;
  vibrationRight: number;
  devices: DeviceInfo[];
  selectedDeviceId: string;
  rumbleSession: string;
  unifiedDeviceRecognitionEnabled: boolean;
  unifiedRecognitionDegraded: boolean;
  blockedDeviceCount: number;
  enabledFilterRuleCount: number;
  /** 从设备详情/设备栏跳转至设置页设备屏蔽面板时，需要定位展开的目标设备 ID */
  deviceFilterFocusTarget: string;
  deviceFilterFocusNonce: number;
  latencyBuf: {
    t: Float64Array;
    v: Float64Array;
    head: number;
    count: number;
    capacity: number;
  };
  latencyBufTick: number;
  latencyOnlyOnStickChange: boolean;
  reportWindow: number;
  latencyRecording: boolean;
  statsOnlyRawLatency: boolean;
  steamAvailable: boolean;
  isSteamBuild: boolean;
  steamInputType: string;
  hasMotion: boolean;
  motionSettings: {
    autoResetEnabled: boolean;
    autoResetThreshold: number;
    autoResetTimeMs: number;
    resetViewMode: string;
    selectedModel: string;
  };
  motionResetSignal: number;
  enableGamepadNav: boolean;
  connectedCount: number;
  updateStatus: string;
  updateInfo: {
    version: string;
    url: string;
    notes: string;
  };
  gyro: Vec2 & { z: number };
  accel: Vec2 & { z: number };
  quat: { w: number; x: number; y: number; z: number };
  maxPoints: number;
  latencyHistory: number[];
  batteryPercent: number;
  batteryCharging: boolean;
  triggerStopL?: number;
  triggerStopR?: number;
  isDirectActive: boolean;
  touchpad: Array<{ active: boolean; id: number; x: number; y: number }>;
  hidMonitor: {
    enabled: boolean;
    connected: boolean;
    unsupported: boolean;
    error: string;
    snapshot: HidMonitorPayload['data'] | null;
    probeResult: HidMonitorProbeResultPayload['data'] | null;
    lastUpdated: number;
  };
  /** 当前已打开的独立工具窗口 ID 列表 */
  openToolIds: string[];
}
