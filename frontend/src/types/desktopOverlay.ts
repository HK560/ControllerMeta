export type DesktopOverlayTemplateId = 'gamepad' | 'sticks' | 'stick-wave' | 'stick-step' | 'motion' | 'stats' | 'gyro' | 'buttons'

export interface DesktopOverlayTemplate {
  id: DesktopOverlayTemplateId
  route: string
  titleKey: string
  descriptionKey: string
  defaultWidth: number
  defaultHeight: number
}

export interface DesktopOverlayRecord {
  id: string
  templateId: DesktopOverlayTemplateId
  route: string
  x: number
  y: number
  width: number
  height: number
  alwaysOnTop: boolean
}
