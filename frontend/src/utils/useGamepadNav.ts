import { ref, watch, onMounted, onBeforeUnmount, nextTick, type Ref } from 'vue'
import { CM_BTN } from './GamepadButtons.ts'

// ─── CM_BTN_* Button Constants ──────────────────────────────────────────────────
const BTN = {
  DPAD_UP:    CM_BTN.UP,
  DPAD_DOWN:  CM_BTN.DOWN,
  DPAD_LEFT:  CM_BTN.LEFT,
  DPAD_RIGHT: CM_BTN.RIGHT,
  A:          CM_BTN.A,
  B:          CM_BTN.B,
}

// ─── Timing Constants ─────────────────────────────────────────────────────────
const REPEAT_INITIAL_DELAY = 380  // ms before first repeat
const REPEAT_INTERVAL      = 140  // ms between subsequent repeats

// ─── Stick Constants ──────────────────────────────────────────────────────────
const STICK_DEADZONE       = 0.25   // ignore stick deflection below this threshold for scroll
const STICK_SCROLL_SPEED   = 12     // max pixels per frame at full deflection
const STICK_NAV_THRESHOLD  = 0.55   // stick deflection required to trigger directional navigation
const STICK_RESET_THRESHOLD = 0.32  // stick must return below this threshold to re-arm directional nav

export type Direction = 'up' | 'down' | 'left' | 'right'

export interface GamepadNavOptions {
  getCurrentView?: () => string;
  setCurrentView?: (view: string) => void;
  defaultView?: string;
  isDisabled?: () => boolean;
  getStickY?: () => number;
  getStick?: () => { x: number; y: number }; // x: right (+), left (-); y: up (+), down (-)
  t?: (key: string) => string;
  onExit?: () => void;
}

export interface GamepadNavReturn {
  focusedEl: Ref<HTMLElement | null>;
  isNavActive: Ref<boolean>;
  currentZone: Ref<string>;
  rescanAll: () => void;
  rescanContent: () => void;
  cleanup: () => void;
}

interface RepeatTimer {
  timeout: ReturnType<typeof setTimeout>;
  interval: ReturnType<typeof setInterval> | null;
}

// ─── 2D Spatial Navigation ────────────────────────────────────────────────────

function getElementCenter(rect: DOMRect) {
  return {
    x: rect.left + rect.width / 2,
    y: rect.top + rect.height / 2,
  }
}

/**
 * 2D 空间寻路算法
 * 按照人类视觉物理排布，寻找在当前方向上最合适的候选控件
 */
export function findSpatialCandidate(
  current: HTMLElement,
  direction: Direction,
  candidates: HTMLElement[]
): HTMLElement | null {
  const currentRect = current.getBoundingClientRect()
  const c = getElementCenter(currentRect)

  let bestEl: HTMLElement | null = null
  let bestScore = Infinity

  for (const target of candidates) {
    if (target === current) continue
    const targetRect = target.getBoundingClientRect()
    // 忽略未渲染或零尺寸元素
    if (targetRect.width <= 0 || targetRect.height <= 0) continue

    const t = getElementCenter(targetRect)
    const dx = t.x - c.x
    const dy = t.y - c.y

    const isHorizontal = direction === 'left' || direction === 'right'
    const isForward = direction === 'right' || direction === 'down'
    const primaryDelta = isHorizontal ? dx : dy
    const primaryDistance = isForward ? primaryDelta : -primaryDelta
    const secondaryDistance = isHorizontal ? Math.abs(dy) : Math.abs(dx)

    // 除中心点前进外，还要求目标前沿越过当前元素对应边界，避免重叠元素被误选。
    const leadingEdge = isHorizontal
      ? (isForward ? targetRect.left : targetRect.right)
      : (isForward ? targetRect.top : targetRect.bottom)
    const currentEdge = isHorizontal
      ? (isForward ? currentRect.left : currentRect.right)
      : (isForward ? currentRect.top : currentRect.bottom)
    const isAhead = isForward
      ? leadingEdge >= currentEdge + 2
      : leadingEdge <= currentEdge - 2
    if (primaryDistance <= 2 || !isAhead) continue

    const overlap = isHorizontal
      ? Math.max(0, Math.min(currentRect.bottom, targetRect.bottom) - Math.max(currentRect.top, targetRect.top))
      : Math.max(0, Math.min(currentRect.right, targetRect.right) - Math.max(currentRect.left, targetRect.left))
    const isAligned = overlap > 4
    const secondaryWeight = isAligned ? 0.4 : (isHorizontal ? 2.5 : 1.8)
    const crossAxisPenalty = isAligned ? 0 : (isHorizontal ? 120 : 80)

    // 评分策略：如果有投影重叠（属于同行/同列），次轴惩罚极小；否则施加偏角惩罚
    const score = primaryDistance + secondaryDistance * secondaryWeight + crossAxisPenalty

    if (score < bestScore) {
      bestScore = score
      bestEl = target
    }
  }

  return bestEl
}

/**
 * Gamepad Navigation Composable
 */
export function useGamepadNav(getButtons: () => number, options: GamepadNavOptions = {}): GamepadNavReturn {
  const {
    getCurrentView = () => 'dashboard',
    setCurrentView = () => {},
    defaultView = 'dashboard',
    isDisabled = () => false,
    getStickY = () => 0,
    getStick = () => ({ x: 0, y: 0 }),
    t = (s: string) => s,
    onExit = () => {},
  } = options

  // ─── State ────────────────────────────────────────────────────────────────
  const focusedEl = ref<HTMLElement | null>(null)         // currently focused DOM element
  const isNavActive = ref(false)      // becomes true once any D-pad / A / B is pressed
  const currentZone = ref('sidebar')  // 'sidebar' | 'content' | 'modal'

  let prevButtons = 0
  let sidebarItems: HTMLElement[] = []
  let contentItems: HTMLElement[] = []
  let modalItems: HTMLElement[] = []
  let sidebarIndex = 0
  let contentIndex = 0
  let modalIndex = 0

  // Key-repeat state (per direction / key)
  const repeatTimers: Record<string, RepeatTimer> = {}

  // Stick directional navigation state
  let currentStickNavDir: Direction | null = null

  // MutationObserver for content zone
  let contentObserver: MutationObserver | null = null
  let contentRescanTimer: ReturnType<typeof setTimeout> | null = null
  const delayedTasks = new Set<ReturnType<typeof setTimeout>>()
  let isDisposed = false

  // nextTick 可能晚于清理执行，调度和执行时都检查生命周期。
  function scheduleNavigationTask(action: () => void, delayMs: number) {
    if (isDisposed) return null
    const handle = setTimeout(() => {
      delayedTasks.delete(handle)
      if (!isDisposed) action()
    }, delayMs)
    delayedTasks.add(handle)
    return handle
  }

  // Stick scroll & nav RAF loop
  let scrollRafId: number | null = null

  // ─── Activity Timeout Logic ─────────────────────────────────────────────────
  let activityTimer: ReturnType<typeof setTimeout> | null = null
  const INACTIVITY_TIMEOUT = 2500

  function resetActivityTimer() {
    if (isDisposed) return
    if (activityTimer !== null) {
      clearTimeout(activityTimer)
      activityTimer = null
    }
    activityTimer = setTimeout(() => {
      clearFocus()
      isNavActive.value = false
    }, INACTIVITY_TIMEOUT)
  }

  // ─── DOM Scanning ─────────────────────────────────────────────────────────

  function scanZone(zoneName: string): HTMLElement[] {
    const zoneEls = document.querySelectorAll(`[data-gp-zone="${zoneName}"]`)
    if (zoneEls.length === 0) return []
    
    // Collect all focusables across all fragments describing this zone
    let focusables: HTMLElement[] = []
    zoneEls.forEach(zoneEl => {
      focusables.push(...Array.from(zoneEl.querySelectorAll('[data-gp-focusable]')) as HTMLElement[])
    })

    // Filter invisible or disabled
    focusables = focusables.filter(el => {
      if ((el as any).offsetParent === null && el.style.position !== 'fixed' && el.style.position !== 'absolute') return false
      if ((el as any).disabled) return false
      return true
    })

    // Reorder teleported elements instantly after their logical triggers
    const teleportPanels = Array.from(document.querySelectorAll(`[data-gp-teleport-from]`))
    teleportPanels.forEach(panel => {
      const triggerId = panel.getAttribute('data-gp-teleport-from')
      const triggerEl = document.querySelector(`[data-gp-id="${triggerId}"]`)
      if (triggerEl) {
        const panelFocusables = focusables.filter(f => panel.contains(f))
        if (panelFocusables.length > 0) {
          // Remove from natural DOM end
          focusables = focusables.filter(f => !panel.contains(f))
          // Inject right after the trigger
          const triggerF = focusables.find(f => triggerEl.contains(f) || triggerEl === f)
          if (triggerF) {
            const idx = focusables.indexOf(triggerF)
            focusables.splice(idx + 1, 0, ...panelFocusables)
          } else {
            focusables.push(...panelFocusables)
          }
        }
      }
    })

    return focusables
  }

  function rescanAll() {
    if (isDisposed) return
    const oldFocused = focusedEl.value
    sidebarItems = scanZone('sidebar')
    contentItems = scanZone('content')
    modalItems = scanZone('modal')

    // Highest priority: Modal
    if (modalItems.length > 0) {
      if (currentZone.value !== 'modal') {
        currentZone.value = 'modal'
        modalIndex = 0
      } else {
        const idx = oldFocused ? modalItems.indexOf(oldFocused) : -1
        if (idx !== -1) modalIndex = idx
        else if (modalIndex >= modalItems.length) modalIndex = Math.max(0, modalItems.length - 1)
      }
    } else if (currentZone.value === 'modal') {
      currentZone.value = 'sidebar'
    } else if (currentZone.value === 'sidebar') {
      const idx = oldFocused ? sidebarItems.indexOf(oldFocused) : -1
      if (idx !== -1) sidebarIndex = idx
      else if (sidebarIndex >= sidebarItems.length) sidebarIndex = Math.max(0, sidebarItems.length - 1)
    } else {
      const idx = oldFocused ? contentItems.indexOf(oldFocused) : -1
      if (idx !== -1) contentIndex = idx
      else if (contentIndex >= contentItems.length) contentIndex = Math.max(0, contentItems.length - 1)
    }

    if (isNavActive.value) applyFocus()
  }

  function rescanContent() {
    if (isDisposed) return
    const oldFocused = focusedEl.value
    contentItems = scanZone('content')
    modalItems = scanZone('modal')

    // If modal appeared, it takes precedence
    if (modalItems.length > 0) {
      if (currentZone.value !== 'modal') {
        currentZone.value = 'modal'
        modalIndex = 0
      }
    } else if (currentZone.value === 'modal') {
      currentZone.value = 'sidebar'
    }
    
    if (currentZone.value === 'content') {
      const idx = oldFocused ? contentItems.indexOf(oldFocused) : -1
      if (idx !== -1) contentIndex = idx
      else if (contentIndex >= contentItems.length) contentIndex = Math.max(0, contentItems.length - 1)
    } else if (currentZone.value === 'modal') {
      const idx = oldFocused ? modalItems.indexOf(oldFocused) : -1
      if (idx !== -1) modalIndex = idx
    }
      
    if (isNavActive.value) applyFocus()
  }

  // ─── Focus Management ─────────────────────────────────────────────────────

  function clearFocus() {
    if (focusedEl.value) {
      focusedEl.value.classList.remove('gp-focused')
      focusedEl.value = null
    }
  }

  function applyFocus() {
    if (isDisposed) return
    clearFocus()
    let items: HTMLElement[], idx: number
    if (currentZone.value === 'modal') {
      items = modalItems; idx = modalIndex
    } else if (currentZone.value === 'sidebar') {
      items = sidebarItems; idx = sidebarIndex
    } else {
      items = contentItems; idx = contentIndex
    }

    const el = items[idx]
    if (el) {
      el.classList.add('gp-focused')
      focusedEl.value = el
      // Scroll into view if needed
      el.scrollIntoView({ block: 'nearest', behavior: 'smooth' })
    }
  }

  function moveFocusLinear(delta: number) {
    let items: HTMLElement[], idx: number
    if (currentZone.value === 'modal') {
      items = modalItems; idx = modalIndex
    } else if (currentZone.value === 'sidebar') {
      items = sidebarItems; idx = sidebarIndex
    } else {
      items = contentItems; idx = contentIndex
    }

    if (items.length === 0) return

    idx += delta
    if (idx < 0) idx = items.length - 1
    if (idx >= items.length) idx = 0

    if (currentZone.value === 'modal') modalIndex = idx
    else if (currentZone.value === 'sidebar') sidebarIndex = idx
    else contentIndex = idx

    applyFocus()
  }

  function switchZone(targetZone: string) {
    if (modalItems.length > 0 && targetZone !== 'modal') return
    if (currentZone.value === targetZone) return

    let targetItems: HTMLElement[]
    if (targetZone === 'modal') targetItems = modalItems
    else if (targetZone === 'sidebar') targetItems = sidebarItems
    else targetItems = contentItems

    if (targetItems.length === 0) return

    currentZone.value = targetZone
    if (targetZone === 'content') {
      if (contentIndex < 0 || contentIndex >= contentItems.length) {
        contentIndex = 0
      }
    }
    applyFocus()
  }

  // ─── Directional Navigation (2D + Zone Handlers) ──────────────────────────

  function navigateDirection(direction: Direction) {
    resetActivityTimer()

    // 1. Modal Zone
    if (currentZone.value === 'modal') {
      const cur = focusedEl.value
      if (cur) {
        const next = findSpatialCandidate(cur, direction, modalItems)
        if (next) {
          modalIndex = modalItems.indexOf(next)
          applyFocus()
          return
        }
      }
      // Linear fallback
      moveFocusLinear(direction === 'up' || direction === 'left' ? -1 : 1)
      return
    }

    // 2. Sidebar Zone (vertical menu)
    if (currentZone.value === 'sidebar') {
      if (direction === 'up') {
        moveFocusLinear(-1)
      } else if (direction === 'down') {
        moveFocusLinear(1)
      } else if (direction === 'right') {
        // Enter content area
        rescanContent()
        if (contentItems.length > 0) {
          switchZone('content')
        }
      }
      return
    }

    // 3. Content Zone
    const cur = focusedEl.value
    if (!cur) {
      if (contentItems.length > 0) {
        contentIndex = 0
        applyFocus()
      } else {
        switchZone('sidebar')
      }
      return
    }

    // Special case: Range slider controls value on left/right
    if (cur.tagName.toLowerCase() === 'input' && cur.getAttribute('type') === 'range') {
      if (direction === 'left') {
        adjustRange(cur as HTMLInputElement, -1)
        return
      }
      if (direction === 'right') {
        adjustRange(cur as HTMLInputElement, 1)
        return
      }
    }

    // 2D Spatial search
    const spatialNext = findSpatialCandidate(cur, direction, contentItems)

    if (spatialNext) {
      contentIndex = contentItems.indexOf(spatialNext)
      applyFocus()
      return
    }

    // No spatial candidate in this direction
    if (direction === 'left') {
      // No more items to the left: return to sidebar
      switchZone('sidebar')
    }
    // For 'right', 'up', 'down', stay on current element to avoid chaotic jumping
  }

  // ─── Action Handlers ──────────────────────────────────────────────────────

  function handleConfirm() {
    resetActivityTimer()
    const el = focusedEl.value
    if (!el) return

    if (currentZone.value === 'modal') {
      el.click()
      return
    }

    if (currentZone.value === 'sidebar') {
      el.click()
      // Wait for view transition to mount the new component
      nextTick(() => {
        scheduleNavigationTask(() => {
          rescanContent()
          if (contentItems.length > 0) {
            contentIndex = 0
            switchZone('content')
          }
        }, 120)
      })
      return
    }

    // Content zone: activate
    const tagName = el.tagName.toLowerCase()
    const inputType = el.getAttribute('type')

    if (tagName === 'input' && inputType === 'range') {
      el.focus()
      return
    }

    el.click()

    // If clicking opens a teleported dropdown / dialog, rescan shortly
    scheduleNavigationTask(() => {
      rescanContent()
    }, 80)
  }

  function handleBack() {
    resetActivityTimer()

    // Check if an open dropdown panel is present on the page (e.g., CsSelect)
    const openDropdown = document.querySelector('[data-gp-teleport-from]')
    if (openDropdown) {
      // Close dropdown by triggering Escape key on activeElement or document
      document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', code: 'Escape', bubbles: true }))
      // Also click outside to dismiss custom dropdowns
      document.dispatchEvent(new MouseEvent('mousedown', { bubbles: true }))
      scheduleNavigationTask(() => {
        rescanContent()
      }, 50)
      return
    }

    if (currentZone.value === 'modal') {
      const cancelBtn = modalItems.find(el => el.textContent?.includes(t ? t('dialog.cancel') : 'Cancel') || el.classList.contains('cs-btn-cancel'))
      if (cancelBtn) {
        cancelBtn.click()
      } else {
        modalItems[0]?.click()
      }
      return
    }

    if (currentZone.value === 'content') {
      // Go back to sidebar
      switchZone('sidebar')
      return
    }

    // Already in sidebar: return to default view
    const current = getCurrentView()
    if (current !== defaultView) {
      setCurrentView(defaultView)
      sidebarIndex = 0
      nextTick(() => {
        if (isDisposed) return
        rescanAll()
        applyFocus()
      })
    }
  }

  // ─── Key Repeat Logic ─────────────────────────────────────────────────────

  function startRepeat(key: string, action: () => void) {
    if (isDisposed) return
    stopRepeat(key)
    repeatTimers[key] = {
      timeout: setTimeout(() => {
        action()
        resetActivityTimer()
        const timer = repeatTimers[key]
        if (timer) {
          timer.interval = setInterval(() => {
            action()
            resetActivityTimer()
          }, REPEAT_INTERVAL)
        }
      }, REPEAT_INITIAL_DELAY),
      interval: null,
    }
  }

  function stopRepeat(key: string) {
    const timer = repeatTimers[key]
    if (timer) {
      clearTimeout(timer.timeout)
      if (timer.interval) clearInterval(timer.interval)
      delete repeatTimers[key]
    }
  }

  function stopAllRepeats() {
    Object.keys(repeatTimers).forEach(stopRepeat)
  }

  // ─── Button Processing (watch getButtons) ──────────────────────────────────

  function processButtons(buttons: number) {
    if (isDisposed) return
    if (isDisabled()) {
      if (isNavActive.value) {
        clearFocus()
        isNavActive.value = false
        stopAllRepeats()
      }
      prevButtons = buttons
      return
    }

    const justPressed = (btn: number) => (buttons & btn) !== 0 && (prevButtons & btn) === 0
    const justReleased = (btn: number) => (buttons & btn) === 0 && (prevButtons & btn) !== 0

    // Activate navigation on first gamepad input
    if (!isNavActive.value) {
      const navButtons = BTN.DPAD_UP | BTN.DPAD_DOWN | BTN.DPAD_LEFT | BTN.DPAD_RIGHT | BTN.A | BTN.B
      if (buttons & navButtons) {
        isNavActive.value = true
        resetActivityTimer()
        rescanAll()
        applyFocus()
      }
      prevButtons = buttons
      return
    }

    if (buttons !== 0) {
      resetActivityTimer()
    }

    // D-pad Up
    if (justPressed(BTN.DPAD_UP)) {
      navigateDirection('up')
      startRepeat('up', () => navigateDirection('up'))
    }
    if (justReleased(BTN.DPAD_UP)) stopRepeat('up')

    // D-pad Down
    if (justPressed(BTN.DPAD_DOWN)) {
      navigateDirection('down')
      startRepeat('down', () => navigateDirection('down'))
    }
    if (justReleased(BTN.DPAD_DOWN)) stopRepeat('down')

    // D-pad Left
    if (justPressed(BTN.DPAD_LEFT)) {
      navigateDirection('left')
      startRepeat('left', () => navigateDirection('left'))
    }
    if (justReleased(BTN.DPAD_LEFT)) stopRepeat('left')

    // D-pad Right
    if (justPressed(BTN.DPAD_RIGHT)) {
      navigateDirection('right')
      startRepeat('right', () => navigateDirection('right'))
    }
    if (justReleased(BTN.DPAD_RIGHT)) stopRepeat('right')

    // A button — confirm
    if (justPressed(BTN.A)) {
      handleConfirm()
    }

    // B button — back
    if (justPressed(BTN.B)) {
      handleBack()
    }

    prevButtons = buttons
  }

  // ─── Range Input Adjustment ───────────────────────────────────────────────

  function adjustRange(el: HTMLInputElement, direction: number) {
    const step = parseFloat(el.step) || 1
    const min = parseFloat(el.min) || 0
    const max = parseFloat(el.max) || 100
    let value = parseFloat(el.value) + step * direction
    value = Math.max(min, Math.min(max, value))
    el.value = String(value)
    el.dispatchEvent(new Event('input', { bubbles: true }))
  }

  // ─── Stick Navigation & Scroll Loop ───────────────────────────────────────

  function scrollLoop() {
    if (isDisposed) return
    scrollRafId = requestAnimationFrame(scrollLoop)

    if (isDisabled()) return

    const stick = getStick()
    const rawStickY = getStickY()
    const sx = stick.x
    // Invert Y for scroll: positive stick Y (up) -> negative scroll delta (up)
    const sy = stick.y !== 0 ? stick.y : -rawStickY

    const absX = Math.abs(sx)
    const absY = Math.abs(sy)

    // 1. Left Stick Navigation: push stick to navigate menus
    if (absX >= STICK_NAV_THRESHOLD || absY >= STICK_NAV_THRESHOLD) {
      if (!isNavActive.value) {
        isNavActive.value = true
        resetActivityTimer()
        rescanAll()
        applyFocus()
      }

      let targetDir: Direction
      if (absX >= absY) {
        targetDir = sx > 0 ? 'right' : 'left'
      } else {
        targetDir = sy > 0 ? 'up' : 'down'
      }

      if (currentStickNavDir !== targetDir) {
        currentStickNavDir = targetDir
        navigateDirection(targetDir)
        startRepeat('stick_nav', () => {
          if (currentStickNavDir) navigateDirection(currentStickNavDir)
        })
      }
    } else if (absX < STICK_RESET_THRESHOLD && absY < STICK_RESET_THRESHOLD) {
      if (currentStickNavDir !== null) {
        currentStickNavDir = null
        stopRepeat('stick_nav')
      }
    }

    // 2. Left Stick Smooth Scroll (only when deflection is within deadzone..1)
    const scrollInput = -sy // up deflection -> scroll up (negative)
    if (Math.abs(scrollInput) >= STICK_DEADZONE) {
      resetActivityTimer()
      const contentZone = document.querySelector('main[data-gp-zone="content"]')
      if (contentZone) {
        const scrollContainer = contentZone.querySelector('.overflow-y-auto') || contentZone
        const sign = scrollInput > 0 ? 1 : -1
        const magnitude = (Math.abs(scrollInput) - STICK_DEADZONE) / (1 - STICK_DEADZONE)
        const scrollAmount = sign * magnitude * magnitude * STICK_SCROLL_SPEED
        scrollContainer.scrollTop += scrollAmount
      }
    }
  }

  // ─── Lifecycle ────────────────────────────────────────────────────────────

  let stopWatchButtons: (() => void) | null = null
  let stopWatchView: (() => void) | null = null

  onMounted(() => {
    if (isDisposed) return
    rescanAll()
    scrollRafId = requestAnimationFrame(scrollLoop)

    // Observe DOM changes (view switches, dialog openings, dropdowns)
    contentObserver = new MutationObserver(() => {
      if (contentRescanTimer !== null) {
        clearTimeout(contentRescanTimer)
        delayedTasks.delete(contentRescanTimer)
      }
      contentRescanTimer = scheduleNavigationTask(() => {
        contentRescanTimer = null
        rescanContent()
      }, 25)
    })
    contentObserver.observe(document.body, { childList: true, subtree: true })

    // Watch button bitmask
    stopWatchButtons = watch(getButtons, (newVal) => {
      processButtons(newVal)
    })

    // Watch view transitions to smoothly refresh focus across fade animation
    stopWatchView = watch(getCurrentView, () => {
      const delays = [60, 160, 320]
      delays.forEach(d => {
        scheduleNavigationTask(() => {
          rescanContent()
          if (currentZone.value === 'content') {
            if (!focusedEl.value || !document.body.contains(focusedEl.value)) {
              contentIndex = 0
              applyFocus()
            }
          }
        }, d)
      })
    })
  })

  onBeforeUnmount(() => {
    cleanup()
  })

  function cleanup() {
    if (isDisposed) return
    isDisposed = true
    isNavActive.value = false
    clearFocus()
    stopAllRepeats()
    for (const handle of delayedTasks) clearTimeout(handle)
    delayedTasks.clear()
    contentRescanTimer = null
    if (activityTimer !== null) {
      clearTimeout(activityTimer)
      activityTimer = null
    }
    if (scrollRafId !== null) {
      cancelAnimationFrame(scrollRafId)
      scrollRafId = null
    }
    if (contentObserver) {
      contentObserver.disconnect()
      contentObserver = null
    }
    if (stopWatchButtons) {
      stopWatchButtons()
      stopWatchButtons = null
    }
    if (stopWatchView) {
      stopWatchView()
      stopWatchView = null
    }
  }

  return {
    focusedEl,
    isNavActive,
    currentZone,
    rescanAll,
    rescanContent,
    cleanup,
  }
}
