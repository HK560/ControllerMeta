import type { Component } from 'vue'
import type { DeviceInfo, GamepadDataPayload } from '../types/ipc'

/**
 * 小工具分类（用于未来抽屉分组与筛选）
 */
export type ToolCategory = 'diagnostics' | 'hardware' | 'calibration' | 'utilities'

/**
 * 独立工具窗口可向后端按需订阅的数据流类型
 */
export type ToolSubscription = 'device_list' | 'gamepad_stream' | 'hid_raw'

/**
 * 独立工具窗口的默认尺寸与实例策略
 */
export interface ToolWindowConfig {
  defaultWidth: number
  defaultHeight: number
  minWidth: number
  minHeight: number
  /** 默认 true：再次点击时激活已有窗口而非重复创建 */
  singleton?: boolean
}

/**
 * 前端工具注册清单（每个小工具通过自身的 manifest.ts 声明）
 */
export interface ToolManifest {
  /** 全局唯一 ID（小写短横线，需与后端 ToolRegistry 保持一致） */
  id: string
  /** 标题 i18n key */
  titleKey: string
  /** 悬停描述 i18n key */
  descriptionKey: string
  /** 工具分类 */
  category: ToolCategory
  /**
   * 工具图标组件（强制规范：使用 Lucide 图标或基于 currentColor 的纯矢量 SVG Vue 组件，
   * 自动适配深浅色与玻璃拟态主题，禁止硬编码背景色块或位图）
   */
  icon: Component
  /** 工具主页面懒加载工厂（代码分割，不影响主窗口首屏） */
  component: () => Promise<{ default: Component }>
  /** 窗口建议尺寸与单实例配置 */
  window: ToolWindowConfig
  /** 启动时默认向后端订阅的数据流（默认 ['device_list']） */
  subscriptions?: ToolSubscription[]
}

/**
 * 外部网站快捷跳转项声明
 */
export interface QuickLinkItem {
  /** 全局唯一 ID（小写短横线） */
  id: string
  /** 标题 i18n key */
  titleKey: string
  /** 悬停描述 i18n key */
  descriptionKey: string
  /** 目标外部网站 URL（仅允许 https/http） */
  url: string
  /** 网站图标静态资源路径 */
  iconSrc: string
}

/**
 * 后端返回给独立工具窗口的 tool_response 信封
 */
export interface ToolResponseEnvelope<T = unknown> {
  type: 'tool_response'
  toolId: string
  requestId: string
  ok: boolean
  data?: T
  error?: string
}

/**
 * 后端主动推送给独立工具窗口的 tool_event 信封
 */
export interface ToolEventEnvelope<T = unknown> {
  type: 'tool_event'
  toolId: string
  event: string
  payload?: T
}

/**
 * ToolHostShell 注入给子工具组件的运行时上下文
 */
export interface ToolHostContext {
  toolId: string
  windowId: string
  devices: DeviceInfo[]
  selectedDeviceId: string
  latestGamepadData: GamepadDataPayload | null
}
