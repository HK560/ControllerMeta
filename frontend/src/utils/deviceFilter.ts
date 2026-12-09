// 设备屏蔽过滤辅助工具（纯函数，便于单测与前端复用）

export interface DeviceTreeNodeInfo {
  instanceId: string
  service?: string
  description?: string
}

export interface DeviceTreeInfo {
  vendorId?: number
  productId?: number
  usagePage?: number
  usage?: number
  instanceId?: string
  containerId?: string
  service?: string
  hardwareId?: string
  description?: string
  ancestors?: DeviceTreeNodeInfo[]
}

export type DeviceFilterRuleMode = 'vid_pid' | 'container' | 'instance' | 'service' | 'ancestor'

export interface DeviceFilterRule {
  id: string
  mode: DeviceFilterRuleMode
  label: string
  vendorId: number
  productId: number
  matchUsage: boolean
  usagePage: number
  usage: number
  instanceId: string
  containerId: string
  service: string
  ancestorInstanceId: string
  enabled: boolean
}

export interface ActiveFilterDevice {
  id: string
  name: string
  protocol: string
  treeInfo?: DeviceTreeInfo
}

export interface BlockedFilterDevice {
  protocol: string
  name: string
  matchedRuleId: string
  blockReason?: 'direct' | 'container_linked' | 'xinput_linked' | string
  propagateToContainer?: boolean
  treeInfo?: DeviceTreeInfo
}

// Windows 通用系统总线/类驱动服务：误屏蔽会导致整机所有 USB/蓝牙手柄全部失联
const SYSTEM_GENERIC_SERVICES = new Set([
  'hidusb',
  'hidbth',
  'hidclass',
  'mshidkmdf',
  'hidparse',
  'hid_device',
  'usbccgp',
  'usbhub',
  'usbhub3',
  'usbxhci',
  'usbehci',
  'usbuhci',
  'usbohci',
  'bthusb',
  'bthport',
  'bthleenum',
  'rfcomm',
  'pci',
  'acpi',
  'acpi_hal',
  'compositebus',
  'umbus',
  'swenum',
  'root',
  'mouhid',
  'kbdhid',
  'xusb22',
  'xusb21',
  'xboxgip',
  'xboxgipsrv',
  'xinputhid',
  'winusb',
])

// 常见虚拟手柄或第三方过滤驱动服务名（用于高亮提示用户识别干扰源）
const KNOWN_VIRTUAL_DRIVER_KEYWORDS = [
  'vigembus',
  'vjoy',
  'hidhide',
  'hidguardian',
  'vmulti',
  'ds4windows',
  'rewasd',
  'x360ce',
  'parsec',
  'nefarius',
  'scpvbus',
  'vgamepad',
  'virtualgamepad',
  'bthps3',
  'dshidmini',
  'betterjoy',
  'monect',
  'droidjoy',
  'handheldcompanion',
  'joyxoff',
  'virtualbus',
]

const HIGH_RISK_ANCESTOR_PREFIXES = [
  'htree\\root\\',
  'acpi\\',
  'pci\\',
  'usb\\root_hub',
  'swd\\',
]

export function formatHex4(num: number | undefined | null): string {
  return Number(num || 0).toString(16).toUpperCase().padStart(4, '0')
}

export function formatVidPid(vid: number | undefined | null, pid: number | undefined | null): string {
  return `${formatHex4(vid)}:${formatHex4(pid)}`
}

export function isSystemGenericService(service: string | undefined | null): boolean {
  const normalized = (service || '').trim().toLowerCase()
  if (!normalized) return false
  return SYSTEM_GENERIC_SERVICES.has(normalized)
}

export function isKnownVirtualDriverService(service: string | undefined | null): boolean {
  const normalized = (service || '').trim().toLowerCase()
  if (!normalized) return false
  return KNOWN_VIRTUAL_DRIVER_KEYWORDS.some((kw) => normalized.includes(kw))
}

export function isHighRiskAncestor(ancestor: DeviceTreeNodeInfo | undefined | null): boolean {
  if (!ancestor) return false
  if (isSystemGenericService(ancestor.service)) return true
  const instanceLower = (ancestor.instanceId || '').trim().toLowerCase()
  if (HIGH_RISK_ANCESTOR_PREFIXES.some((prefix) => instanceLower.startsWith(prefix))) {
    return true
  }
  const descLower = (ancestor.description || '').trim().toLowerCase()
  if (descLower.includes('root hub') || descLower.includes('host controller') || descLower.includes('pci express')) {
    return true
  }
  return false
}

export function collectUniqueServices(treeInfo?: DeviceTreeInfo): string[] {
  if (!treeInfo) return []
  const seen = new Set<string>()
  const out: string[] = []
  const push = (svc?: string) => {
    const trimmed = (svc || '').trim()
    if (!trimmed) return
    const key = trimmed.toLowerCase()
    if (!seen.has(key)) {
      seen.add(key)
      out.push(trimmed)
    }
  }
  push(treeInfo.service)
  for (const anc of treeInfo.ancestors || []) {
    push(anc.service)
  }
  return out
}

export interface ClassifiedServices {
  virtualServices: string[]
  otherServices: string[]
  systemServices: string[]
}

export function classifyDeviceServices(treeInfo?: DeviceTreeInfo): ClassifiedServices {
  const all = collectUniqueServices(treeInfo)
  const virtualServices: string[] = []
  const otherServices: string[] = []
  const systemServices: string[] = []

  for (const svc of all) {
    if (isKnownVirtualDriverService(svc)) {
      virtualServices.push(svc)
    } else if (isSystemGenericService(svc)) {
      systemServices.push(svc)
    } else {
      otherServices.push(svc)
    }
  }

  return { virtualServices, otherServices, systemServices }
}

export interface ClassifiedAncestors {
  normalAncestors: DeviceTreeNodeInfo[]
  highRiskAncestors: DeviceTreeNodeInfo[]
}

export function classifyDeviceAncestors(treeInfo?: DeviceTreeInfo): ClassifiedAncestors {
  const normalAncestors: DeviceTreeNodeInfo[] = []
  const highRiskAncestors: DeviceTreeNodeInfo[] = []
  const candidates = (treeInfo?.ancestors || []).filter((a) => Boolean(a.instanceId))

  for (const anc of candidates.slice(0, 4)) {
    if (isHighRiskAncestor(anc)) {
      highRiskAncestors.push(anc)
    } else {
      normalAncestors.push(anc)
    }
  }

  return { normalAncestors, highRiskAncestors }
}

function equalsIgnoreCase(a?: string, b?: string): boolean {
  if (!a || !b) return false
  return a.trim().toLowerCase() === b.trim().toLowerCase()
}

export function doesActiveDeviceMatchRule(
  dev: ActiveFilterDevice,
  rule: Partial<DeviceFilterRule>,
): boolean {
  const tree = dev.treeInfo
  const mode = rule.mode
  if (!mode) return false

  if (mode === 'vid_pid') {
    if (!rule.vendorId || !tree?.vendorId) return false
    if (tree.vendorId !== rule.vendorId || (tree.productId || 0) !== (rule.productId || 0)) {
      return false
    }
    if (rule.matchUsage) {
      return (tree.usagePage || 0) === (rule.usagePage || 0) && (tree.usage || 0) === (rule.usage || 0)
    }
    return true
  }

  if (mode === 'container') {
    return Boolean(rule.containerId && tree?.containerId && equalsIgnoreCase(tree.containerId, rule.containerId))
  }

  if (mode === 'instance') {
    if (!rule.instanceId) return false
    return equalsIgnoreCase(tree?.instanceId, rule.instanceId) || equalsIgnoreCase(dev.id, rule.instanceId)
  }

  if (mode === 'service') {
    if (!rule.service || !tree) return false
    if (equalsIgnoreCase(tree.service, rule.service)) return true
    return (tree.ancestors || []).some((anc) => equalsIgnoreCase(anc.service, rule.service))
  }

  if (mode === 'ancestor') {
    if (!rule.ancestorInstanceId || !tree) return false
    if (equalsIgnoreCase(tree.instanceId, rule.ancestorInstanceId)) return true
    return (tree.ancestors || []).some((anc) => equalsIgnoreCase(anc.instanceId, rule.ancestorInstanceId))
  }

  return false
}

export function estimateAffectedActiveDevices(
  candidateRule: Partial<DeviceFilterRule>,
  activeDevices: ActiveFilterDevice[],
): ActiveFilterDevice[] {
  return activeDevices.filter((dev) => doesActiveDeviceMatchRule(dev, candidateRule))
}

export function countRuleBlockedMatches(
  ruleId: string,
  blockedDevices: BlockedFilterDevice[],
): number {
  if (!ruleId) return 0
  let count = 0
  for (const dev of blockedDevices) {
    if (dev.matchedRuleId === ruleId) {
      count += 1
    }
  }
  return count
}

export function describeRuleTarget(rule: DeviceFilterRule): string {
  if (rule.mode === 'vid_pid') {
    const base = formatVidPid(rule.vendorId, rule.productId)
    return rule.matchUsage
      ? `${base} (Usage ${formatHex4(rule.usagePage)}:${formatHex4(rule.usage)})`
      : base
  }
  if (rule.mode === 'container') return rule.containerId
  if (rule.mode === 'instance') return rule.instanceId
  if (rule.mode === 'service') return rule.service
  if (rule.mode === 'ancestor') return rule.ancestorInstanceId
  return ''
}

export function getProtocolBadgeClass(protocol: string | undefined | null): string {
  const normalized = (protocol || '').trim().toLowerCase()
  if (normalized === 'hid') {
    return 'text-(--cs-accent-blue) border-(--cs-accent-blue)/30 bg-(--cs-accent-blue)/10'
  }
  if (normalized === 'xinput') {
    return 'text-(--cs-accent-green) border-(--cs-accent-green)/30 bg-(--cs-accent-green)/10'
  }
  if (normalized === 'gameinput') {
    return 'text-(--cs-accent-orange) border-(--cs-accent-orange)/30 bg-(--cs-accent-orange)/10'
  }
  if (normalized === 'steaminput') {
    return 'text-(--cs-accent-purple) border-(--cs-accent-purple)/30 bg-(--cs-accent-purple)/10'
  }
  return 'text-(--cs-text-secondary) border-(--cs-border) bg-(--cs-bg-primary)/60'
}
