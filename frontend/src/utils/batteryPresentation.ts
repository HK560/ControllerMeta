export interface BatteryStateContext {
  connected?: boolean
  batteryPercent?: number
  batteryCharging?: boolean
  layoutType?: string
  deviceName?: string
  profileName?: string
}

export function isDsControllerDevice(ctx: BatteryStateContext): boolean {
  if (!ctx.connected) return false
  const layout = ctx.layoutType?.toLowerCase() || ''
  const devName = (ctx.deviceName || '').toLowerCase()
  const profName = (ctx.profileName || '').toLowerCase()
  return (
    layout === 'playstation' ||
    layout === 'ds4' ||
    layout === 'ds5' ||
    layout === 'dse' ||
    devName.includes('dualsense') ||
    devName.includes('dualshock') ||
    profName.includes('dualsense') ||
    profName.includes('dualshock') ||
    profName.includes('ps4') ||
    profName.includes('ps5')
  )
}

export function shouldShowBatteryIndicator(ctx: BatteryStateContext): boolean {
  if (!ctx.connected) return false
  if (ctx.batteryPercent === undefined || ctx.batteryPercent < 0) return false
  return isDsControllerDevice(ctx)
}

export function getBatteryLevelCategory(
  batteryPercent: number,
  batteryCharging: boolean
): 'charging' | 'critical' | 'low' | 'medium' | 'full' {
  if (batteryCharging) return 'charging'
  if (batteryPercent <= 15) return 'critical'
  if (batteryPercent <= 30) return 'low'
  if (batteryPercent <= 75) return 'medium'
  return 'full'
}

export function getBatteryStatusLabel(
  batteryPercent: number,
  batteryCharging: boolean,
  t: (key: string) => string
): string {
  if (batteryCharging) {
    return batteryPercent >= 100 ? t('battery.full') : t('battery.charging')
  }
  return t('battery.discharging')
}

export function formatBatteryTooltip(
  batteryPercent: number,
  batteryCharging: boolean,
  t: (key: string, args?: Record<string, any>) => string
): string {
  const status = getBatteryStatusLabel(batteryPercent, batteryCharging, t)
  return t('battery.tooltip', { percent: batteryPercent, status })
}
