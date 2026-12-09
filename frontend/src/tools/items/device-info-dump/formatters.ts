import type {
  DeviceDumpReport,
  DumpEnvironment,
  HidButtonCapDump,
  HidInterfaceDump,
  HidValueCapDump,
  PhysicalDeviceDump,
  PnpNodeDump,
} from './types.ts'

export function formatHex(value: number | undefined, width = 4): string {
  const n = typeof value === 'number' && Number.isFinite(value) ? value >>> 0 : 0
  return `0x${n.toString(16).toUpperCase().padStart(width, '0')}`
}

/**
 * 根据 NT 内核版本号与 Build 号识别直观的 Windows 发行版名称（Windows 11 内核版本仍为 10.0，Build >= 22000）
 */
export function formatWindowsVersion(
  env: Pick<DumpEnvironment, 'osMajor' | 'osMinor' | 'osBuild' | 'pointerBits'>,
): string {
  const bits = env.pointerBits ?? 64
  const buildText = env.osBuild ?? '?'
  if (env.osMajor === undefined) {
    return `Windows ? (Build ${buildText}, ${bits}-bit)`
  }

  const major = env.osMajor
  const minor = env.osMinor ?? 0
  let productName: string
  if (major === 10 && minor === 0) {
    productName = (env.osBuild ?? 0) >= 22000 ? 'Windows 11' : 'Windows 10'
  } else if (major === 6 && minor === 3) {
    productName = 'Windows 8.1'
  } else if (major === 6 && minor === 2) {
    productName = 'Windows 8'
  } else if (major === 6 && minor === 1) {
    productName = 'Windows 7'
  } else {
    productName = `Windows ${major}.${minor}`
  }

  return `${productName} (Build ${buildText}, ${bits}-bit)`
}

export interface AsciiTreeOptions {
  includeInstanceId?: boolean
  includeDriverDetails?: boolean
}

/**
 * 将嵌套 PnP 设备树渲染为带 ├─ / └─ / │ 连线的 ASCII 树形文本
 */
export function renderAsciiDeviceTree(
  roots: readonly PnpNodeDump[],
  options: AsciiTreeOptions = {},
): string {
  if (!roots || roots.length === 0) {
    return '(no PnP device tree nodes)'
  }

  const includeInstanceId = options.includeInstanceId ?? true
  const includeDriverDetails = options.includeDriverDetails ?? true
  const lines: string[] = []

  const formatNodeSummary = (node: PnpNodeDump): string => {
    const title = node.friendlyName || node.busReportedDeviceDesc || node.deviceDesc || node.instanceId || '(unnamed)'
    const tags: string[] = []
    if (node.service) tags.push(`svc=${node.service}`)
    if (node.upperFilters?.length) tags.push(`upper=[${node.upperFilters.join(',')}]`)
    if (node.lowerFilters?.length) tags.push(`lower=[${node.lowerFilters.join(',')}]`)
    if (node.className) tags.push(`class=${node.className}`)
    if (node.inContainer) tags.push('IN_CONTAINER')
    if (!node.isPresent) {
      tags.push('OFFLINE/PHANTOM')
    } else if (node.isStarted === false && node.problemCode === 0) {
      tags.push('NOT_STARTED')
    }
    if (node.problemCode !== 0) tags.push(`PROBLEM=${node.problemCode}(${node.problemName})`)
    const meta = tags.length > 0 ? `  [${tags.join(' | ')}]` : ''
    return `${title}${meta}`
  }

  const walk = (node: PnpNodeDump, prefix: string, isLast: boolean, isRoot: boolean) => {
    const branch = isRoot ? '' : isLast ? '└─ ' : '├─ '
    lines.push(`${prefix}${branch}${formatNodeSummary(node)}`)
    const childPrefix = isRoot ? prefix : `${prefix}${isLast ? '   ' : '│  '}`

    if (includeInstanceId && node.instanceId) {
      lines.push(`${childPrefix}   ID: ${node.instanceId}`)
    }
    if (includeDriverDetails && (node.driverVersion || node.driverProvider || node.driverInfPath)) {
      const drvParts = [
        node.driverVersion ? `ver=${node.driverVersion}` : '',
        node.driverDate ? `date=${node.driverDate}` : '',
        node.driverProvider ? `provider=${node.driverProvider}` : '',
        node.driverInfPath ? `inf=${node.driverInfPath}` : '',
      ].filter(Boolean)
      if (drvParts.length > 0) {
        lines.push(`${childPrefix}   Driver: ${drvParts.join(', ')}`)
      }
    }

    const children = node.children ?? []
    children.forEach((child, idx) => {
      walk(child, childPrefix, idx === children.length - 1, false)
    })
  }

  roots.forEach((root, idx) => {
    if (idx > 0) lines.push('')
    walk(root, '', idx === roots.length - 1, true)
  })

  return lines.join('\n')
}

function appendValueCapsTable(lines: string[], label: string, caps: readonly HidValueCapDump[]): void {
  if (!caps.length) return
  lines.push(`    ${label} Value Caps (${caps.length}):`)
  caps.forEach((c, idx) => {
    const usageHex = c.isRange
      ? `${formatHex(c.usageMin)}..${formatHex(c.usageMax)}`
      : formatHex(c.usageMin)
    lines.push(
      `      #${idx} ReportID=${c.reportId} Page=${formatHex(c.usagePage)}(${c.usagePageName}) ` +
        `Usage=${usageHex}(${c.usageName}) Bits=${c.bitSize}x${c.reportCount} ` +
        `Log=[${c.logicalMin}..${c.logicalMax}] Phys=[${c.physicalMin}..${c.physicalMax}] ` +
        `LC=${c.linkCollection}${c.isAbsolute ? ' Abs' : ' Rel'}${c.hasNull ? ' Null' : ''}`,
    )
  })
}

function appendButtonCapsTable(lines: string[], label: string, caps: readonly HidButtonCapDump[]): void {
  if (!caps.length) return
  lines.push(`    ${label} Button Caps (${caps.length}):`)
  caps.forEach((c, idx) => {
    const usageHex = c.isRange
      ? `${formatHex(c.usageMin)}..${formatHex(c.usageMax)}`
      : formatHex(c.usageMin)
    lines.push(
      `      #${idx} ReportID=${c.reportId} Page=${formatHex(c.usagePage)}(${c.usagePageName}) ` +
        `Usage=${usageHex}(${c.usageName}) Count=${c.count} DataIdx=[${c.dataIndexMin}..${c.dataIndexMax}] LC=${c.linkCollection}`,
    )
  })
}

function appendHidSection(lines: string[], h: HidInterfaceDump, index: number): void {
  const tag = h.isGamepadClass ? '[GAMEPAD]' : h.usagePage >= 0xFF00 ? '[VENDOR]' : '[SIBLING]'
  lines.push(`  -- HID Interface #${index + 1} ${tag} --`)
  lines.push(`    Usage:            ${formatHex(h.usagePage)}:${formatHex(h.usage)} (${h.usagePageName} / ${h.usageName})`)
  lines.push(`    VID/PID/Ver:      ${formatHex(h.vendorId)}:${formatHex(h.productId)}  Rev=${formatHex(h.versionNumber)}`)
  lines.push(`    Strings:          Mfr="${h.manufacturerString || '-'}"  Prod="${h.productString || '-'}"  Serial="${h.serialNumberString || '-'}"`)
  lines.push(`    Query / Read:     Query=${h.queryOpenOk ? 'OK' : h.queryOpenError}  ReadProbe=${h.readAccessOk ? 'OK' : h.readAccessError}  RawInput=${h.inRawInput ? 'YES' : 'NO'}  InputBufs=${h.inputBufferCount}`)
  if (h.hasCaps) {
    lines.push(
      `    Report Lengths:   Input=${h.inputReportByteLength}B  Output=${h.outputReportByteLength}B  Feature=${h.featureReportByteLength}B`,
    )
    lines.push(
      `    Report IDs:       In=[${h.inputReportIds.join(',') || '-'}]  Out=[${h.outputReportIds.join(',') || '-'}]  Feat=[${h.featureReportIds.join(',') || '-'}]`,
    )
    lines.push(
      `    Cap Counts:       LinkCol=${h.numberLinkCollectionNodes}  In(Val=${h.numberInputValueCaps},Btn=${h.numberInputButtonCaps},Idx=${h.numberInputDataIndices})  Out(Val=${h.numberOutputValueCaps},Btn=${h.numberOutputButtonCaps})  Feat(Val=${h.numberFeatureValueCaps},Btn=${h.numberFeatureButtonCaps})`,
    )
  }
  lines.push(`    Instance ID:      ${h.instanceId || '(unknown)'}`)
  lines.push(`    Device Path:      ${h.path}`)

  if (h.linkCollections?.length) {
    lines.push(`    Link Collections (${h.linkCollections.length}):`)
    h.linkCollections.forEach((lc) => {
      lines.push(
        `      [${lc.index}] ${lc.collectionTypeName} Page=${formatHex(lc.usagePage)}(${lc.usagePageName}) ` +
          `Usage=${formatHex(lc.usage)}(${lc.usageName}) Parent=${lc.parent} Children=${lc.numberOfChildren}`,
      )
    })
  }

  appendValueCapsTable(lines, 'Input', h.inputValueCaps ?? [])
  appendButtonCapsTable(lines, 'Input', h.inputButtonCaps ?? [])
  appendValueCapsTable(lines, 'Output', h.outputValueCaps ?? [])
  appendButtonCapsTable(lines, 'Output', h.outputButtonCaps ?? [])
  appendValueCapsTable(lines, 'Feature', h.featureValueCaps ?? [])
  appendButtonCapsTable(lines, 'Feature', h.featureButtonCaps ?? [])
}

function appendPhysicalDeviceSection(lines: string[], dev: PhysicalDeviceDump, idx: number): void {
  lines.push(`================================================================================`)
  lines.push(`DEVICE #${idx + 1}: ${dev.displayName}`)
  lines.push(`================================================================================`)
  lines.push(`  VID / PID:          ${dev.vidHex} / ${dev.pidHex}  (bcdDevice: ${dev.bcdDeviceStr})`)
  lines.push(`  Transport:          ${dev.transport}`)
  lines.push(`  Manufacturer:       ${dev.manufacturer || '(not reported)'}`)
  lines.push(`  Serial Number:      ${dev.serialNumber || '(not reported)'}`)
  lines.push(`  Container ID:       ${dev.containerId || '(none)'}${dev.containerIdGuid ? `  ${dev.containerIdGuid}` : ''}`)

  const pc = dev.protocolCapabilities
  if (pc) {
    lines.push(`  Active Protocol:    ${pc.activeProtocol || 'None'}`)
    lines.push(`  Driver Protocols:   ${pc.driverProtocols?.length ? pc.driverProtocols.join(', ') : '(none)'}`)
    lines.push(`  HID Private Proto:  ${pc.hidProtocol || 'none'} (${pc.hidProtocolReason || 'none'})`)
    lines.push(`  Supported APIs:     ${pc.apiSupport?.length ? pc.apiSupport.join(', ') : '(none)'}`)
  }
  if (dev.notableDrivers?.length) {
    lines.push(`  Notable Drivers:    ${dev.notableDrivers.map((d) => `${d.driver} [${d.category}]`).join('; ')}`)
  }
  lines.push('')

  if (dev.diagnostics?.length) {
    lines.push(`[Diagnostic Hints]`)
    dev.diagnostics.forEach((hint) => {
      const paramStr = Object.entries(hint.params ?? {})
        .map(([k, v]) => `${k}=${v}`)
        .join(', ')
      lines.push(`  [${hint.severity.toUpperCase()}] ${hint.code}${paramStr ? ` (${paramStr})` : ''}`)
    })
    lines.push('')
  }

  lines.push(`[USB Bus & Endpoints]`)
  if (dev.usbInfo?.available) {
    const u = dev.usbInfo
    lines.push(`  Speed:              ${u.speedName}  |  USB Spec: ${u.bcdUsbStr}  |  Device Rev: ${u.bcdDeviceStr}`)
    lines.push(`  Hub Port / Addr:    Port #${u.portNumber}  |  USB Addr: ${u.deviceAddress}  |  Status: ${u.connectionStatusName}`)
    lines.push(`  Device Class:       Class=${formatHex(u.deviceClass, 2)} Sub=${formatHex(u.deviceSubClass, 2)} Proto=${formatHex(u.deviceProtocol, 2)}  EP0 MaxPacket=${u.maxPacketSize0}B  Configs=${u.numConfigurations}(Active=${u.currentConfigurationValue})`)
    lines.push(`  USB DevNode:        ${u.usbDeviceInstanceId}`)
    lines.push(`  Parent Hub:         ${u.hubInstanceId}`)
    if (u.endpoints?.length) {
      lines.push(`  Endpoints (${u.endpoints.length}):`)
      u.endpoints.forEach((ep) => {
        const rateStr = ep.nominalPollingRateHz > 0
          ? `  |  bInterval=${ep.bInterval} -> ${ep.pollingIntervalMs}ms (~${Math.round(ep.nominalPollingRateHz)} Hz)`
          : `  |  bInterval=${ep.bInterval}`
        lines.push(`    EP ${ep.endpointAddressHex} ${ep.direction.padEnd(3)} ${ep.transferType.padEnd(11)} MaxPacket=${String(ep.maxPacketSize).padStart(4)}B${rateStr}`)
      })
    }
  } else {
    lines.push(`  Unavailable (${dev.usbInfo?.reason || 'non_usb'})`)
  }
  lines.push('')

  lines.push(`[ControllerMeta Runtime]`)
  if (dev.controllerMetaDevices?.length) {
    dev.controllerMetaDevices.forEach((cm, i) => {
      lines.push(
        `  #${i + 1} Protocol=${cm.protocol} Source=${cm.dataSource} Layout=${cm.layoutType} ` +
          `Profile="${cm.matchedProfile || '-'}"(${cm.matchMode || '-'}) ` +
          `Rate=${cm.reportRateHz ? cm.reportRateHz.toFixed(1) + 'Hz' : 'N/A'} ` +
          `Jitter=${cm.jitterMs ? cm.jitterMs.toFixed(3) + 'ms' : 'N/A'} ` +
          `DirectPoll=${cm.directPollActive ? 'ON' : 'OFF'} ` +
          `IMU=${cm.hasIMU ? 'YES' : 'NO'} Rumble=${cm.hasNativeRumble ? 'YES' : 'NO'} ` +
          `AdaptiveTrig=${cm.hasAdaptiveTriggers ? 'YES' : 'NO'} XInputSlot=${cm.resolvedXInputIndex >= 0 ? cm.resolvedXInputIndex : 'None'}`,
      )
    })
  } else {
    lines.push(`  (Not actively managed by ControllerMeta)`)
  }
  lines.push('')

  lines.push(`[Input APIs]`)
  if (dev.xinputSlots?.length) {
    dev.xinputSlots.forEach((xi) => {
      lines.push(
        `  XInput Slot #${xi.userIndex}: SubType=${xi.subTypeName} Flags=${xi.flagsHex}[${xi.flagNames.join(',') || '-'}] ` +
          `Buttons=${xi.supportedButtonsHex} Vibration=${xi.supportsVibration ? 'YES' : 'NO'} ` +
          `Battery=${xi.batteryQueryAvailable ? `${xi.batteryType}/${xi.batteryLevel}` : 'N/A'}`,
      )
    })
  }
  if (dev.directInputDevices?.length) {
    dev.directInputDevices.forEach((di) => {
      lines.push(
        `  DirectInput: "${di.productName}" (Inst="${di.instanceName}") Type=${di.devTypeName} ` +
          `Axes=${di.axes} Btns=${di.buttons} POVs=${di.povs} IG=${di.isXInputIG ? 'YES' : 'NO'} ` +
          `Flags=[${di.capsFlagNames.join(',')}] InstanceGUID=${di.instanceGuid} ProductGUID=${di.productGuid}`,
      )
    })
  }
  if (dev.gameInputDevices?.length) {
    dev.gameInputDevices.forEach((gi) => {
      lines.push(
        `  GameInput: "${gi.displayName}" Inputs=[${gi.supportedInputNames.join(',')}] ` +
          `Rumble=[${gi.supportedRumbleNames.join(',') || 'None'}] Motion=${gi.hasMotion ? 'YES' : 'NO'} PnP=${gi.pnpPath || '-'}`,
      )
    })
  }
  if (dev.steamInputDevices?.length) {
    dev.steamInputDevices.forEach((si) => {
      lines.push(
        `  SteamInput: Type="${si.typeName}"(typeId=${si.typeId}) Handle=${si.handleHex} ` +
          `XInputSlot=${si.gamepadIndex >= 0 ? si.gamepadIndex : 'None'} Motion=${si.hasMotion ? 'YES' : 'NO'}`,
      )
    })
  }
  if (
    !dev.xinputSlots?.length &&
    !dev.directInputDevices?.length &&
    !dev.gameInputDevices?.length &&
    !dev.steamInputDevices?.length
  ) {
    lines.push(`  (No higher-level API endpoints matched)`)
  }
  lines.push('')

  lines.push(`[PnP Device Tree]`)
  lines.push(renderAsciiDeviceTree(dev.deviceTree ?? []))
  lines.push('')

  if (dev.pnpNodes?.length) {
    lines.push(`[PnP Node Property Details (${dev.pnpNodes.length})]`)
    dev.pnpNodes.forEach((n, i) => {
      lines.push(`  Node #${i + 1}: ${n.instanceId}`)
      lines.push(`    Name: ${n.friendlyName || n.deviceDesc || '(none)'}  |  BusDesc: ${n.busReportedDeviceDesc || '-'}`)
      lines.push(`    Class: ${n.className || '-'} ${n.classGuid || ''}  |  Enum: ${n.enumerator || '-'}  |  Service: ${n.service || '-'}`)
      if (n.upperFilters?.length || n.lowerFilters?.length) {
        lines.push(`    Filters: Upper=[${n.upperFilters?.join(', ') || '-'}]  Lower=[${n.lowerFilters?.join(', ') || '-'}]`)
      }
      lines.push(`    Driver: ver=${n.driverVersion || '-'} date=${n.driverDate || '-'} provider=${n.driverProvider || '-'} inf=${n.driverInfPath || '-'} (${n.driverInfSection || '-'})`)
      lines.push(`    Status: ${n.statusHex} [${n.statusFlags?.join(', ') || '-'}]  Problem: ${n.problemCode} (${n.problemName})`)
      if (n.locationInfo) lines.push(`    Location: ${n.locationInfo}`)
      if (n.hardwareIds?.length) lines.push(`    HardwareIDs: ${n.hardwareIds.join(' | ')}`)
      if (n.compatibleIds?.length) lines.push(`    CompatibleIDs: ${n.compatibleIds.join(' | ')}`)
    })
    lines.push('')
  }

  lines.push(`[HID Interfaces & Report Descriptors (${dev.hidInterfaces?.length ?? 0})]`)
  if (!dev.hidInterfaces?.length) {
    lines.push(`  (No HID interfaces associated with this device)`)
  } else {
    dev.hidInterfaces.forEach((h, i) => appendHidSection(lines, h, i))
  }
  lines.push('')
}

export interface FormatDumpTextOptions {
  scope: 'all' | 'single'
  deviceKey?: string
}

export function countTreeNodes(roots: readonly PnpNodeDump[]): number {
  let count = 0
  const walk = (node: PnpNodeDump) => {
    count++
    node.children?.forEach(walk)
  }
  roots.forEach(walk)
  return count
}

/**
 * 生成开发者友好的纯文本硬件与协议诊断报告（支持单设备或全设备，直接用于复制或导出 .txt）
 */
export function formatDeviceDumpText(
  report: DeviceDumpReport,
  options: FormatDumpTextOptions = { scope: 'all' },
): string {
  const lines: string[] = []
  lines.push('ControllerMeta — Gamepad Device Info Dump')
  lines.push(`Generated:      ${report.generatedAt}`)
  lines.push(`Scan Duration:  ${report.scanDurationMs.toFixed(1)} ms`)
  lines.push(`Phantom Nodes:  ${report.includePhantomNodes ? 'Included' : 'Excluded'}`)
  lines.push(
    `Summary:        Devices=${report.summary.physicalDeviceCount}, HID=${report.summary.hidInterfaceCount}, ` +
      `XInput=${report.summary.xinputSlotCount}, DirectInput=${report.summary.directInputCount}, ` +
      `GameInput=${report.summary.gameInputCount}, SteamInput=${report.summary.steamInputCount}, Blocked=${report.summary.blockedDeviceCount}`,
  )
  lines.push('')

  const targets = options.scope === 'single' && options.deviceKey
    ? report.devices.filter((d) => d.key === options.deviceKey)
    : report.devices

  if (targets.length === 0) {
    lines.push('(No matching gamepad devices detected)')
    lines.push('')
  } else {
    targets.forEach((dev, idx) => appendPhysicalDeviceSection(lines, dev, idx))
  }

  if (options.scope === 'all' || !options.deviceKey) {
    lines.push(`================================================================================`)
    lines.push(`SYSTEM INPUT ENVIRONMENT`)
    lines.push(`================================================================================`)
    const env = report.environment
    if (env.osMajor !== undefined) {
      lines.push(`  OS Version:     ${formatWindowsVersion(env)}`)
    }
    if (env.xinput) {
      lines.push(
        `  XInput Runtime: ${env.xinput.available ? `${env.xinput.loadedDll} (${env.xinput.dllVersion || 'unknown'})` : 'Unavailable'}  ` +
          `GuideBtn=${env.xinput.supportsGuideButton ? 'YES' : 'NO'}  BatteryAPI=${env.xinput.supportsBatteryQuery ? 'YES' : 'NO'}`,
      )
    }
    if (env.directInput) {
      lines.push(`  DirectInput 8:  ${env.directInput.available ? `Available (${env.directInput.attachedCount} attached)` : 'Unavailable'}`)
    }
    if (env.gameInput) {
      lines.push(`  GameInput:      ${env.gameInput.runtimeUnsupported ? 'Unsupported' : 'Available'} (${env.gameInput.deviceCount} devices)`)
    }
    if (env.steam) {
      lines.push(`  Steam Input:    SteamBuild=${env.steam.isSteamBuild ? 'YES' : 'NO'}  Available=${env.steam.isAvailable ? 'YES' : 'NO'}  Controllers=${env.steam.controllerCount}`)
    }
    if (env.controllerMeta) {
      const cm = env.controllerMeta
      lines.push(
        `  ControllerMeta: Unified=${cm.unifiedRecognitionEnabled ? 'ON' : 'OFF'}${cm.unifiedRecognitionDegraded ? '(DEGRADED)' : ''}  ` +
          `DirectHID=${cm.directHidMode ? 'ON' : 'OFF'}  FilterRules=${cm.filterRuleCount}  ActiveManaged=${cm.activeManagedCount}`,
      )
    }
    if (env.loadedModules?.entries?.length) {
      lines.push(`  Loaded Input DLLs:`)
      env.loadedModules.entries.forEach((m) => {
        lines.push(`    - ${m.name} (${m.version || 'unknown'}) : ${m.path}`)
      })
    }
    if (env.gameInputServices?.entries?.length) {
      lines.push(`  GameInput Services:`)
      env.gameInputServices.entries.forEach((s) => {
        lines.push(`    - ${s.name} [${s.stateName}] PID=${s.processId} ${s.binaryPath || ''}`)
      })
    }
    if (report.unpairedApis?.xinput?.length || report.unpairedApis?.steamInput?.length) {
      lines.push(`  Unpaired API Entries:`)
      report.unpairedApis.xinput.forEach((xi) => {
        lines.push(`    - XInput Slot #${xi.userIndex} (${xi.subTypeName}) Flags=${xi.flagsHex}`)
      })
      report.unpairedApis.steamInput.forEach((si) => {
        lines.push(`    - SteamInput "${si.typeName}" Handle=${si.handleHex} Slot=${si.gamepadIndex}`)
      })
    }
  }

  return lines.join('\n')
}

export function filterDevices(
  devices: readonly PhysicalDeviceDump[],
  query: string,
): PhysicalDeviceDump[] {
  const q = query.trim().toLowerCase()
  if (!q) return [...devices]

  return devices.filter((dev) => {
    const tokens: string[] = [
      dev.displayName,
      dev.manufacturer,
      dev.serialNumber,
      dev.vidHex,
      dev.pidHex,
      `${dev.vidHex}:${dev.pidHex}`,
      dev.containerId,
      dev.transport,
      dev.protocolCapabilities?.activeProtocol ?? '',
      dev.protocolCapabilities?.hidProtocol ?? '',
      ...(dev.protocolCapabilities?.driverProtocols ?? []),
      ...(dev.protocolCapabilities?.apiSupport ?? []),
      ...(dev.notableDrivers ?? []).map((d) => d.driver),
      ...(dev.pnpNodes ?? []).flatMap((n) => [
        n.instanceId,
        n.service,
        n.friendlyName,
        ...(n.upperFilters ?? []),
        ...(n.lowerFilters ?? []),
        ...(n.hardwareIds ?? []),
      ]),
      ...(dev.hidInterfaces ?? []).flatMap((h) => [h.path, h.usagePageName, h.usageName]),
    ]
    return tokens.some((t) => t && t.toLowerCase().includes(q))
  })
}

export function buildExportFilename(
  scope: 'all' | 'single',
  deviceName: string,
  ext: 'txt' | 'json',
  date: Date = new Date(),
): string {
  const pad2 = (n: number) => String(n).padStart(2, '0')
  const stamp = [
    date.getFullYear(),
    pad2(date.getMonth() + 1),
    pad2(date.getDate()),
    '-',
    pad2(date.getHours()),
    pad2(date.getMinutes()),
    pad2(date.getSeconds()),
  ].join('')

  const rawLabel = scope === 'all' ? 'all-devices' : (deviceName || 'gamepad')
  const safeLabel = rawLabel
    .toLowerCase()
    .replace(/[^a-z0-9-_]+/g, '-')
    .replace(/^-+|-+$/g, '')
    .slice(0, 40) || 'gamepad'

  return `controllermeta-dump-${safeLabel}-${stamp}.${ext}`
}

export async function copyTextToClipboard(text: string): Promise<boolean> {
  try {
    if (typeof navigator !== 'undefined' && navigator.clipboard?.writeText) {
      await navigator.clipboard.writeText(text)
      return true
    }
  } catch {
    // 回退至 textarea 拷贝
  }

  try {
    const textarea = document.createElement('textarea')
    textarea.value = text
    textarea.style.position = 'fixed'
    textarea.style.opacity = '0'
    document.body.appendChild(textarea)
    textarea.select()
    const ok = document.execCommand('copy')
    document.body.removeChild(textarea)
    return ok
  } catch {
    return false
  }
}

export function downloadTextFile(filename: string, content: string, mimeType = 'text/plain;charset=utf-8'): void {
  const blob = new Blob([content], { type: mimeType })
  const url = URL.createObjectURL(blob)
  try {
    const a = document.createElement('a')
    a.href = url
    a.download = filename
    document.body.appendChild(a)
    a.click()
    document.body.removeChild(a)
  } finally {
    setTimeout(() => URL.revokeObjectURL(url), 1000)
  }
}
