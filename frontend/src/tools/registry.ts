import type { ToolManifest } from './types'
import { dsInfoManifest } from './items/ds-info/manifest'
import { stickDeadzoneManifest } from './items/stick-deadzone/manifest'
import { deviceInfoDumpManifest } from './items/device-info-dump/manifest'

/**
 * 前端小工具注册表（抽屉视图与独立工具窗口的唯一 UI 清单）
 * 新增小工具只需在 items/<tool-id>/ 下编写模块，并在此数组登记即可。
 */
export const TOOL_REGISTRY: readonly ToolManifest[] = [
  dsInfoManifest,
  stickDeadzoneManifest,
  deviceInfoDumpManifest,
]

const registryMap = new Map<string, ToolManifest>(
  TOOL_REGISTRY.map((tool) => [tool.id, tool]),
)

export function getToolManifest(toolId: string): ToolManifest | undefined {
  return registryMap.get(toolId)
}
