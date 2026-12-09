import { nextTick, ref, watch, type Ref } from 'vue'
import { driver, type Config, type Driver, type DriverHook, type DriveStep, type PopoverDOM } from 'driver.js'
import 'driver.js/dist/driver.css'

const GUIDE_ENABLED_KEY = 'cm_guide_enabled'
const GUIDE_COMPLETED_KEY = 'cm_guide_completed'
const GUIDE_POPOVER_CLASS = 'cm-guide-popover'

interface UseGuideOptions {
  t: (key: string) => string
  locale: Ref<string>
  getCurrentView: () => string
  setCurrentView: (view: string) => void
  isOverlay: boolean
}

interface GuideStepDefinition {
  key: string
  selector?: string
  view?: string
  side?: NonNullable<DriveStep['popover']>['side']
  align?: NonNullable<DriveStep['popover']>['align']
  showButtons?: Array<'next' | 'previous' | 'close'>
}

const GUIDE_STEPS: GuideStepDefinition[] = [
  {
    key: 'welcome',
    align: 'center',
    showButtons: ['next', 'close']
  },
  {
    key: 'sidebar',
    selector: '[data-guide="sidebar"]',
    side: 'right',
    align: 'start'
  },
  {
    key: 'status',
    selector: '[data-guide="header-status"]',
    side: 'bottom',
    align: 'end'
  },
  {
    key: 'dashboard',
    selector: '[data-guide="dashboard-overview"]',
    view: 'dashboard',
    side: 'bottom',
    align: 'center'
  },
  {
    key: 'sitck_plot',
    selector: '[data-guide="dashboard-stick-plot"]',
    view: 'dashboard',
    side: 'right',
    align: 'start'
  },
  {
    key: 'device_info',
    selector: '[data-guide="dashboard-device-info"]',
    view: 'dashboard',
    side: 'bottom',
    align: 'center'
  },
  {
    key: 'device_inspector',
    selector: '[data-guide="dashboard-device-inspector"]',
    view: 'dashboard',
    side: 'left',
    align: 'center'
  },
  {
    key: 'latency',
    selector: '[data-guide="latency-overview"]',
    view: 'latency',
    side: 'bottom',
    align: 'start'
  },
  {
    key: 'stick_test',
    selector: '[data-guide="stick-test-overview"]',
    view: 'tests',
    side: 'bottom',
    align: 'start'
  },
  {
    key: 'motion',
    selector: '[data-guide="motion-overview"]',
    view: 'motion',
    side: 'bottom',
    align: 'start'
  },
  {
    key: 'overlay',
    selector: '[data-guide="overlay-overview"]',
    view: 'obs',
    side: 'left',
    align: 'start'
  },
  {
    key: 'setting',
    selector: '[data-guide="settings-overview"]',
    view: 'settings',
    side: 'bottom',
    align: 'start'
  },
  {
    key: 'acquisition_mode',
    selector: '[data-guide="settings-acquisition-mode"]',
    view: 'settings',
    side: 'bottom',
    align: 'start'
  },
  {
    key: 'info',
    selector: '[data-guide="info-overview"]',
    view: 'info',
    side: 'bottom',
    align: 'start'
  },
  {
    key: 'finish',
    align: 'center'
  }
]

function isElementVisible(element: Element | null): element is HTMLElement {
  if (!(element instanceof HTMLElement)) return false
  const style = window.getComputedStyle(element)
  return style.display !== 'none' && style.visibility !== 'hidden' && element.getClientRects().length > 0
}

function getGuideElement(selector: string): Element | undefined {
  const element = document.querySelector(selector)
  return isElementVisible(element) ? element : undefined
}

function sleep(ms: number) {
  return new Promise((resolve) => window.setTimeout(resolve, ms))
}

function isScrollableContainer(element: HTMLElement) {
  const style = window.getComputedStyle(element)
  return /(auto|scroll|overlay)/.test(style.overflowY) && element.scrollHeight > element.clientHeight + 1
}

function getScrollableAncestors(element: HTMLElement) {
  const ancestors: HTMLElement[] = []
  let current = element.parentElement

  while (current) {
    if (isScrollableContainer(current)) {
      ancestors.push(current)
    }
    current = current.parentElement
  }

  return ancestors
}

function centerElementInContainer(element: HTMLElement, container: HTMLElement) {
  const elementRect = element.getBoundingClientRect()
  const containerRect = container.getBoundingClientRect()
  const offsetTop = elementRect.top - containerRect.top + container.scrollTop
  const targetTop = Math.max(0, offsetTop - (container.clientHeight - elementRect.height) / 2)

  container.scrollTo({
    top: targetTop,
    behavior: 'auto'
  })
}

function centerElementInViewport(element: HTMLElement) {
  const elementRect = element.getBoundingClientRect()
  const absoluteTop = elementRect.top + window.scrollY
  const targetTop = Math.max(0, absoluteTop - (window.innerHeight - elementRect.height) / 2)

  window.scrollTo({
    top: targetTop,
    behavior: 'auto'
  })
}

function scrollGuideElementIntoView(element: HTMLElement) {
  element.scrollIntoView({
    block: 'center',
    inline: 'nearest',
    behavior: 'auto'
  })

  const scrollableAncestors = getScrollableAncestors(element)
  scrollableAncestors.forEach((container) => {
    centerElementInContainer(element, container)
  })

  centerElementInViewport(element)
}

function queueGuideRefresh(driverInstance: Driver) {
  window.setTimeout(() => {
    if (driverInstance.isActive()) {
      driverInstance.refresh()
    }
  }, 80)
}

function createStepHighlightHook(selector: string): DriverHook {
  return (element, _step, { driver }) => {
    const target = (element instanceof HTMLElement ? element : getGuideElement(selector)) as HTMLElement | undefined
    if (!target) return

    scrollGuideElementIntoView(target)
    queueGuideRefresh(driver)
  }
}

function createPopoverDecorator(t: UseGuideOptions['t']) {
  return (popover: PopoverDOM) => {
    popover.closeButton.textContent = t('guide.buttons.skip')
    popover.closeButton.setAttribute('aria-label', t('guide.buttons.skip'))
    popover.closeButton.setAttribute('title', t('guide.buttons.skip'))
  }
}

export function useGuide(options: UseGuideOptions) {
  const guideEnabled = ref(localStorage.getItem(GUIDE_ENABLED_KEY) !== 'false')
  let guideDriver: Driver | null = null

  const onPopoverRender = createPopoverDecorator(options.t)

  function markGuideCompleted() {
    localStorage.setItem(GUIDE_COMPLETED_KEY, 'true')
  }

  function setGuideEnabled(enabled: boolean) {
    guideEnabled.value = enabled
    localStorage.setItem(GUIDE_ENABLED_KEY, enabled ? 'true' : 'false')
  }

  function shouldAutoStartGuide() {
    if (options.isOverlay) return false
    return guideEnabled.value && localStorage.getItem(GUIDE_COMPLETED_KEY) !== 'true'
  }

  async function waitForGuideElement(selector: string) {
    for (let attempt = 0; attempt < 32; attempt++) {
      await nextTick()
      const element = getGuideElement(selector)
      if (element) return element
      await sleep(50)
    }

    return undefined
  }

  async function moveToStep(index: number) {
    if (!guideDriver) return

    const targetStep = GUIDE_STEPS[index]
    if (!targetStep) return

    if (targetStep.view && options.getCurrentView() !== targetStep.view) {
      options.setCurrentView(targetStep.view)
      await nextTick()
      await sleep(40)
    }

    if (targetStep.selector) {
      const element = await waitForGuideElement(targetStep.selector)
      if (element instanceof HTMLElement) {
        scrollGuideElementIntoView(element)
        await sleep(60)
      }
    }

    guideDriver.moveTo(index)
    queueGuideRefresh(guideDriver)
  }

  function moveToRelativeStep(currentIndex: number, offset: -1 | 1) {
    const nextIndex = currentIndex + offset
    if (nextIndex < 0 || nextIndex >= GUIDE_STEPS.length) return
    void moveToStep(nextIndex)
  }

  function buildStepElement(selector: string) {
    return (() => getGuideElement(selector) ?? document.body) as () => Element
  }

  function buildStep(definition: GuideStepDefinition, index: number): DriveStep {
    const isFirst = index === 0
    const isLast = index === GUIDE_STEPS.length - 1

    const popover: DriveStep['popover'] = {
      title: options.t(`guide.${definition.key}.title`),
      description: options.t(`guide.${definition.key}.description`),
      side: definition.side ?? 'bottom',
      align: definition.align ?? 'center',
      popoverClass: GUIDE_POPOVER_CLASS,
      onPopoverRender
    }

    if (definition.showButtons) {
      popover.showButtons = definition.showButtons
    }

    if (!isFirst) {
      popover.onPrevClick = () => {
        moveToRelativeStep(index, -1)
      }
    }

    if (!isLast) {
      popover.onNextClick = () => {
        moveToRelativeStep(index, 1)
      }
    }

    if (!definition.selector) {
      return { popover }
    }

    return {
      element: buildStepElement(definition.selector),
      onHighlightStarted: createStepHighlightHook(definition.selector),
      popover
    }
  }

  function buildSteps(): DriveStep[] {
    return GUIDE_STEPS.map((definition, index) => buildStep(definition, index))
  }

  function buildConfig(): Config {
    return {
      showProgress: true,
      allowClose: true,
      smoothScroll: false,
      stagePadding: 12,
      stageRadius: 18,
      popoverOffset: 14,
      overlayOpacity: 0.72,
      showButtons: ['previous', 'next', 'close'],
      nextBtnText: options.t('guide.buttons.next'),
      prevBtnText: options.t('guide.buttons.previous'),
      doneBtnText: options.t('guide.buttons.done'),
      popoverClass: GUIDE_POPOVER_CLASS,
      steps: buildSteps(),
      onPopoverRender,
      onDestroyed: () => {
        markGuideCompleted()
      }
    }
  }

  function ensureDriver() {
    if (!guideDriver) {
      guideDriver = driver(buildConfig())
      return
    }

    guideDriver.setConfig(buildConfig())
    guideDriver.setSteps(buildSteps())
  }

  async function startGuide(force = false) {
    if (options.isOverlay) return
    if (!force && !shouldAutoStartGuide()) return

    ensureDriver()

    if (options.getCurrentView() !== 'dashboard') {
      options.setCurrentView('dashboard')
      await nextTick()
      await sleep(40)
    }

    await nextTick()
    guideDriver?.drive(0)
  }

  function cleanupGuide() {
    if (guideDriver?.isActive()) {
      guideDriver.destroy()
    }
    guideDriver = null
  }

  watch(
    () => options.locale.value,
    () => {
      if (!guideDriver?.isActive()) return

      const activeIndex = guideDriver.getActiveIndex() ?? 0
      guideDriver.setConfig(buildConfig())
      guideDriver.setSteps(buildSteps())

      window.setTimeout(() => {
        guideDriver?.drive(activeIndex)
      }, 0)
    }
  )

  return {
    guideEnabled,
    startGuide,
    shouldAutoStartGuide,
    markGuideCompleted,
    setGuideEnabled,
    cleanupGuide
  }
}
