export interface OverlayRuntimeContextInput {
  href: string
  hasWebView2: boolean
  inIframe: boolean
}

export interface OverlayRuntimeContext {
  isDesktopOverlayHost: boolean
  desktopOverlayId: string
  initialDesktopOverlayEditMode: boolean
  isOverlayServerClient: boolean
  isOverlayMode: boolean
  isGamepadOverlayMode: boolean
  isMotionOverlayMode: boolean
  isStatsOverlayMode: boolean
  isGyroOverlayMode: boolean
  isButtonOverlayMode: boolean
  isStickWaveOverlayMode: boolean
  isStickStepOverlayMode: boolean
}

export function resolveOverlayRuntimeContext(input: OverlayRuntimeContextInput): OverlayRuntimeContext {
  const url = new URL(input.href)
  const hash = url.hash || ''
  const isDesktopOverlayHost = url.searchParams.get('desktop-overlay') === '1'
  const desktopOverlayId = url.searchParams.get('overlay-id') ?? ''
  const initialDesktopOverlayEditMode = isDesktopOverlayHost && url.searchParams.get('edit-mode') === '1'
  const isOverlayServerClient = !input.hasWebView2 || input.inIframe || isDesktopOverlayHost

  return {
    isDesktopOverlayHost,
    desktopOverlayId,
    initialDesktopOverlayEditMode,
    isOverlayServerClient,
    isOverlayMode: isOverlayServerClient && hash.startsWith('#overlay'),
    isGamepadOverlayMode: isOverlayServerClient && hash.startsWith('#gamepad-overlay'),
    isMotionOverlayMode: isOverlayServerClient && hash.startsWith('#motion-overlay'),
    isStatsOverlayMode: isOverlayServerClient && hash.startsWith('#stats-overlay'),
    isGyroOverlayMode: isOverlayServerClient && hash.startsWith('#gyro-overlay'),
    isButtonOverlayMode: isOverlayServerClient && hash.startsWith('#button-overlay'),
    isStickWaveOverlayMode: isOverlayServerClient && hash.startsWith('#stick-wave-overlay'),
    isStickStepOverlayMode: isOverlayServerClient && hash.startsWith('#stick-step-overlay'),
  }
}
