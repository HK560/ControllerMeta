import type { DsDiagnosticsSection, DsHardwareSection, LabeledRow, NumericRow } from './types'

const KEY_PREFIX = 'tools.items.ds_info.'

/**
 * 将秒数格式化为 `Xd Xh Xm Xs`（省略为 0 的高位单位）
 */
export function formatDuration(totalSeconds?: number): string {
  const s = Math.max(0, Math.floor(totalSeconds ?? 0))
  const days = Math.floor(s / 86400)
  const hours = Math.floor((s % 86400) / 3600)
  const minutes = Math.floor((s % 3600) / 60)
  const seconds = s % 60

  const parts: string[] = []
  if (days) parts.push(`${days}d`)
  if (hours || days) parts.push(`${hours}h`)
  if (minutes || hours || days) parts.push(`${minutes}m`)
  parts.push(`${seconds}s`)
  return parts.join(' ')
}

export function buildHardwareRows(
  hw: DsHardwareSection | undefined,
  resolveColor: (code?: string) => string,
): LabeledRow[] {
  if (!hw) return []

  const rows: LabeledRow[] = []
  const push = (suffix: string, val?: string, highlight = false) => {
    if (val && val.trim().length > 0) {
      rows.push({ labelKey: `${KEY_PREFIX}${suffix}`, value: val, highlight })
    }
  }

  push('hw_build_time', hw.buildTime)
  push('hw_info', hw.hwInfoHex)
  push('hw_device_info', hw.deviceInfoHex)
  push('hw_fw_type', hw.fwTypeHex)
  push('hw_sw_series', hw.swSeriesHex)
  push('hw_update_version', hw.updateVersion, true)
  push('hw_sbl_fw', hw.sblFwVersion)
  push('hw_main_fw', hw.mainFwVersion)
  push('hw_dsp_fw', hw.dspFwVersion)
  push('hw_mcu_dsp_fw', hw.mcuDspFwVersion)
  push('hw_bt_patch', hw.btPatchVersion)
  push('hw_pcba_id', hw.pcbaId)
  push('hw_serial', hw.serialNumber, true)
  push('hw_color', resolveColor(hw.colorCode))
  push('hw_board_model', hw.boardModel, true)
  push('hw_assemble_parts', hw.assemblePartsInfo)
  push('hw_battery_barcode', hw.batteryBarcode)

  const vcmParts: string[] = []
  if (hw.vcmLeftBarcode) vcmParts.push(`${hw.vcmLeftBarcode} (L)`)
  if (hw.vcmRightBarcode) vcmParts.push(`${hw.vcmRightBarcode} (R)`)
  if (vcmParts.length > 0) {
    push('hw_vcm_barcode', vcmParts.join(' / '))
  }

  push('hw_unique_id', hw.uniqueId)
  push('hw_bt_mac', hw.btMacAddress)
  push('hw_touchpad_id', hw.touchpadId)
  push('hw_touchpad_fw', hw.touchpadFwVersion)
  push('hw_battery_voltage', hw.batteryVoltage)
  return rows
}

export function buildUsageTimeRows(diag: DsDiagnosticsSection | undefined): LabeledRow[] {
  if (!diag?.available) return []

  const rows: LabeledRow[] = []
  if (diag.fullBlock) {
    rows.push({ labelKey: `${KEY_PREFIX}diag_total_records`, value: String(diag.totalRecordCount ?? 0) })
  }
  rows.push({ labelKey: `${KEY_PREFIX}diag_total_active_time`, value: formatDuration(diag.totalActiveTime) })
  if (diag.fullBlock) {
    rows.push({ labelKey: `${KEY_PREFIX}diag_total_charge_time`, value: formatDuration(diag.totalChargeTime) })
    rows.push({ labelKey: `${KEY_PREFIX}diag_haptic_active_time`, value: formatDuration(diag.hapticDeviceActiveTime) })
    rows.push({ labelKey: `${KEY_PREFIX}diag_at_left_time`, value: formatDuration(diag.adaptiveTriggerLeftActiveTime) })
    rows.push({ labelKey: `${KEY_PREFIX}diag_at_right_time`, value: formatDuration(diag.adaptiveTriggerRightActiveTime) })
  }
  return rows
}

const CONN_BATTERY_FIELDS: ReadonlyArray<readonly [keyof DsDiagnosticsSection, string]> = [
  ['usbConnectCount', 'diag_usb_connect'],
  ['bluetoothConnectCount', 'diag_bt_connect'],
  ['bluetoothConnectTimeoutCount', 'diag_bt_timeout'],
  ['usbSdpDetectCount', 'diag_usb_sdp'],
  ['usbCdpDetectCount', 'diag_usb_cdp'],
  ['usbDcpDetectCount', 'diag_usb_dcp'],
  ['usbTypec15DetectCount', 'diag_usb_typec_15'],
  ['usbTypec30DetectCount', 'diag_usb_typec_30'],
  ['usbUnknownDetectCount', 'diag_usb_unknown'],
  ['batteryChargerConnectCount', 'diag_charger_connect'],
  ['batteryChargeCount', 'diag_charge_cycles'],
  ['batteryFullChargeCount', 'diag_full_charge'],
  ['headsetDetectCount', 'diag_headset_detect'],
  ['headphoneDetectCount', 'diag_headphone_detect'],
  ['batteryChargeVoltageErrorCount', 'diag_voltage_err'],
  ['batteryChargeTemperatureErrorCount', 'diag_temp_err'],
  ['batteryChargePmicErrorCount', 'diag_pmic_err'],
  ['subcpuStartupErrorCount', 'diag_subcpu_err'],
  ['authChallengeCount', 'diag_auth_challenge'],
  ['authSuccessCount', 'diag_auth_success'],
  ['authFailCount', 'diag_auth_fail'],
]

export function buildConnBatteryRows(diag: DsDiagnosticsSection | undefined): NumericRow[] {
  if (!diag?.available || !diag.fullBlock) return []

  return CONN_BATTERY_FIELDS.map(([field, suffix]) => ({
    labelKey: `${KEY_PREFIX}${suffix}`,
    value: Number(diag[field] ?? 0),
  }))
}

const BUTTON_COUNT_FIELDS: ReadonlyArray<readonly [string, string]> = [
  ['dpadUp', 'btn_dpad_up'],
  ['dpadDown', 'btn_dpad_down'],
  ['dpadLeft', 'btn_dpad_left'],
  ['dpadRight', 'btn_dpad_right'],
  ['triangle', 'btn_triangle'],
  ['cross', 'btn_cross'],
  ['square', 'btn_square'],
  ['circle', 'btn_circle'],
  ['l1', 'btn_l1'],
  ['l2', 'btn_l2'],
  ['l3', 'btn_l3'],
  ['r1', 'btn_r1'],
  ['r2', 'btn_r2'],
  ['r3', 'btn_r3'],
  ['touchpadTouch', 'btn_touchpad_touch'],
  ['touchpadPress', 'btn_touchpad_press'],
  ['options', 'btn_options'],
  ['create', 'btn_create'],
  ['ps', 'btn_ps'],
  ['mute', 'btn_mute'],
  ['backLeft', 'btn_back_left'],
  ['backRight', 'btn_back_right'],
]

export function buildButtonRows(buttons: Record<string, number> | undefined): NumericRow[] {
  if (!buttons) return []

  return BUTTON_COUNT_FIELDS
    .filter(([key]) => typeof buttons[key] === 'number')
    .map(([key, suffix]) => ({
      labelKey: `${KEY_PREFIX}${suffix}`,
      value: buttons[key],
    }))
}
