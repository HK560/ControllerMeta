import type { DesktopOverlayTemplate, DesktopOverlayTemplateId } from '../types/desktopOverlay'

const desktopOverlayTemplates: DesktopOverlayTemplate[] = [
  {
    id: 'gamepad',
    route: '#gamepad-overlay',
    titleKey: 'overlay.panel_gamepad_title',
    descriptionKey: 'overlay.panel_gamepad_desc',
    defaultWidth: 960,
    defaultHeight: 540,
  },
  {
    id: 'sticks',
    route: '#overlay',
    titleKey: 'overlay.panel_sticks_title',
    descriptionKey: 'overlay.panel_sticks_desc',
    defaultWidth: 720,
    defaultHeight: 420,
  },
  {
    id: 'stick-wave',
    route: '#stick-wave-overlay',
    titleKey: 'overlay.panel_stick_wave_title',
    descriptionKey: 'overlay.panel_stick_wave_desc',
    defaultWidth: 640,
    defaultHeight: 240,
  },
  {
    id: 'stick-step',
    route: '#stick-step-overlay',
    titleKey: 'overlay.panel_stick_step_title',
    descriptionKey: 'overlay.panel_stick_step_desc',
    defaultWidth: 320,
    defaultHeight: 184,
  },
  {
    id: 'motion',
    route: '#motion-overlay',
    titleKey: 'overlay.panel_motion_title',
    descriptionKey: 'overlay.panel_motion_desc',
    defaultWidth: 520,
    defaultHeight: 520,
  },
  {
    id: 'stats',
    route: '#stats-overlay',
    titleKey: 'overlay.panel_stats_title',
    descriptionKey: 'overlay.panel_stats_desc',
    defaultWidth: 560,
    defaultHeight: 320,
  },
  {
    id: 'gyro',
    route: '#gyro-overlay',
    titleKey: 'overlay.panel_gyro_title',
    descriptionKey: 'overlay.panel_gyro_desc',
    defaultWidth: 360,
    defaultHeight: 480,
  },
  {
    id: 'buttons',
    route: '#button-overlay',
    titleKey: 'overlay.panel_buttons_title',
    descriptionKey: 'overlay.panel_buttons_desc',
    defaultWidth: 640,
    defaultHeight: 180,
  },
]

export function getDesktopOverlayTemplates() {
  return desktopOverlayTemplates
}

export function buildDesktopOverlayRoute(templateId: DesktopOverlayTemplateId) {
  return desktopOverlayTemplates.find(template => template.id === templateId)?.route ?? '#overlay'
}

export function getDesktopOverlayTemplate(templateId: DesktopOverlayTemplateId) {
  return desktopOverlayTemplates.find(template => template.id === templateId) ?? desktopOverlayTemplates[0]
}

export function getDesktopOverlayAspectRatio(templateId: DesktopOverlayTemplateId) {
  const template = getDesktopOverlayTemplate(templateId)
  return template.defaultWidth / template.defaultHeight
}
