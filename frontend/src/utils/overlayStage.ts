import type { DesktopOverlayTemplateId } from '../types/desktopOverlay'
import { getDesktopOverlayTemplate } from './overlayTemplates.ts'

export interface OverlayStageSize {
  readonly width: number
  readonly height: number
}

export interface OverlayStageResolutionOptions {
  /** 单摇杆模式（#overlay?l 或 #overlay?r） */
  readonly singleStick?: boolean
  /** 陀螺仪仅状态栏模式（#gyro-overlay?s） */
  readonly gyroStatusOnly?: boolean
}

const MIN_OVERLAY_STAGE_SCALE = 0.05

/**
 * 解析覆盖层模板的设计基准尺寸（用于按设定比例进行等比缩放）。
 * 默认直接复用模板注册表中的 defaultWidth / defaultHeight，保证三端载体（OBS / 桌面悬浮窗 / 预览）比例一致。
 */
export function resolveOverlayStageSize(
  templateId: DesktopOverlayTemplateId,
  options: OverlayStageResolutionOptions = {},
): OverlayStageSize {
  const template = getDesktopOverlayTemplate(templateId)

  if (templateId === 'sticks' && options.singleStick) {
    return {
      width: template.defaultHeight,
      height: template.defaultHeight,
    }
  }

  if (templateId === 'gyro' && options.gyroStatusOnly) {
    return {
      width: template.defaultWidth,
      height: 136,
    }
  }

  // 按键覆盖层默认按键视觉高度基于 116px 设计，换算为与 defaultWidth:defaultHeight 严格一致的逻辑基准尺寸
  if (templateId === 'buttons') {
    const baseHeight = 116
    const aspectRatio = template.defaultWidth / template.defaultHeight
    return {
      width: Math.round(baseHeight * aspectRatio * 100) / 100,
      height: baseHeight,
    }
  }

  return {
    width: template.defaultWidth,
    height: template.defaultHeight,
  }
}

/**
 * 根据视口尺寸与基准舞台尺寸计算保持宽高比的缩放系数（contain 模式）。
 */
export function computeOverlayStageScale(
  viewportWidth: number,
  viewportHeight: number,
  baseWidth: number,
  baseHeight: number,
): number {
  if (
    !Number.isFinite(viewportWidth) ||
    !Number.isFinite(viewportHeight) ||
    !Number.isFinite(baseWidth) ||
    !Number.isFinite(baseHeight) ||
    viewportWidth <= 0 ||
    viewportHeight <= 0 ||
    baseWidth <= 0 ||
    baseHeight <= 0
  ) {
    return 1
  }

  const rawScale = Math.min(viewportWidth / baseWidth, viewportHeight / baseHeight)
  return Math.max(MIN_OVERLAY_STAGE_SCALE, rawScale)
}
