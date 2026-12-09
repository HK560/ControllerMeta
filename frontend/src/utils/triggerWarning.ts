import { isDsControllerDevice } from './batteryPresentation.ts'

export interface HidTriggerWarningContext {
  connected?: boolean
  dataSource?: string
  dataSourceLocked?: boolean
  protocol?: string
  protocolLabel?: string
  layoutType?: string
  deviceName?: string
  profileName?: string
}

/**
 * 判断是否应在仪表盘扳机区域展示“HID 数据源可能合轴”半透明提示遮罩。
 * 后端纯 HID 路径通过“协议分离/锁定（dataSourceLocked=true）+ protocol=HID”表达（dataSource 仍为 auto），
 * 仅在已连接、生效为纯 HID 且非 PlayStation DS4/DS5 系列手柄时展示。
 */
export function shouldShowHidTriggerCombinedWarning(ctx: HidTriggerWarningContext): boolean {
  if (!ctx.connected) return false

  const dataSource = (ctx.dataSource || '').toLowerCase()
  const protocol = (ctx.protocol || ctx.protocolLabel || '').toLowerCase()
  const isPureHidSource =
    dataSource === 'hid' ||
    (ctx.dataSourceLocked === true && protocol === 'hid')

  if (!isPureHidSource) return false

  return !isDsControllerDevice({
    connected: ctx.connected,
    layoutType: ctx.layoutType,
    deviceName: ctx.deviceName,
    profileName: ctx.profileName,
  })
}
