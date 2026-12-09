import { onUnmounted } from 'vue'
import type { ToolEventEnvelope, ToolResponseEnvelope, ToolSubscription } from './types'
import { getWebView2Bridge, subscribeWebView2Messages } from './webviewBridge.ts'

export interface ToolIpcTransport {
  postMessage: (message: Record<string, unknown>) => void
  subscribe: (listener: (msg: unknown) => void) => () => void
}

interface PendingRequest {
  resolve: (value: unknown) => void
  reject: (reason: Error) => void
  timer: ReturnType<typeof setTimeout>
}

/**
 * 创建默认 WebView2 传输层；在非 WebView2 浏览器开发态下安全降级为空操作
 */
function createDefaultTransport(): ToolIpcTransport {
  return {
    postMessage(message) {
      const webview = getWebView2Bridge()
      if (webview) {
        webview.postMessage(message)
      } else {
        console.debug('[ToolIPC] Mock postMessage (non-WebView2):', message)
      }
    },
    subscribe: subscribeWebView2Messages,
  }
}

export interface ToolIpcClient {
  /** 发起带超时的 tool_request 异步请求 */
  request: <TResponse = unknown>(
    action: string,
    payload?: Record<string, unknown>,
    timeoutMs?: number,
  ) => Promise<TResponse>
  /** 监听后端主动推送的 tool_event */
  onEvent: <TPayload = unknown>(
    eventName: string,
    handler: (payload: TPayload) => void,
  ) => () => void
  /** 动态更新当前工具窗口的数据流订阅 */
  updateSubscriptions: (subscriptions: ToolSubscription[]) => void
  /** 释放监听并拒绝全部未决请求 */
  dispose: () => void
}

/**
 * 底层纯工厂函数（便于单元测试注入自定义 transport）
 */
export function createToolIpcClient(
  toolId: string,
  windowId: string,
  transport: ToolIpcTransport = createDefaultTransport(),
): ToolIpcClient {
  let reqSeq = 0
  const pending = new Map<string, PendingRequest>()
  const eventListeners = new Map<string, Set<(payload: unknown) => void>>()

  const unsubscribe = transport.subscribe((raw) => {
    if (!raw || typeof raw !== 'object') return
    const msg = raw as Record<string, unknown>

    if (msg.type === 'tool_response' && msg.toolId === toolId && typeof msg.requestId === 'string') {
      const resp = msg as unknown as ToolResponseEnvelope
      const entry = pending.get(resp.requestId)
      if (!entry) return
      clearTimeout(entry.timer)
      pending.delete(resp.requestId)

      if (resp.ok) {
        entry.resolve(resp.data)
      } else {
        entry.reject(new Error(resp.error || `Tool request failed: ${resp.requestId}`))
      }
      return
    }

    if (msg.type === 'tool_event' && msg.toolId === toolId && typeof msg.event === 'string') {
      const ev = msg as unknown as ToolEventEnvelope
      const handlers = eventListeners.get(ev.event)
      if (!handlers) return
      for (const handler of handlers) {
        handler(ev.payload)
      }
    }
  })

  function request<TResponse = unknown>(
    action: string,
    payload: Record<string, unknown> = {},
    timeoutMs = 8000,
  ): Promise<TResponse> {
    const requestId = `${toolId}-${++reqSeq}-${Date.now()}`

    return new Promise<TResponse>((resolve, reject) => {
      const timer = setTimeout(() => {
        pending.delete(requestId)
        reject(new Error(`Tool request "${action}" timed out after ${timeoutMs}ms`))
      }, timeoutMs)

      pending.set(requestId, {
        resolve: resolve as (value: unknown) => void,
        reject,
        timer,
      })

      transport.postMessage({
        type: 'tool_request',
        windowId,
        toolId,
        requestId,
        action,
        payload,
      })
    })
  }

  function onEvent<TPayload = unknown>(
    eventName: string,
    handler: (payload: TPayload) => void,
  ): () => void {
    let set = eventListeners.get(eventName)
    if (!set) {
      set = new Set()
      eventListeners.set(eventName, set)
    }
    const wrapped = handler as (payload: unknown) => void
    set.add(wrapped)

    return () => {
      const current = eventListeners.get(eventName)
      if (!current) return
      current.delete(wrapped)
      if (current.size === 0) {
        eventListeners.delete(eventName)
      }
    }
  }

  function updateSubscriptions(subscriptions: ToolSubscription[]) {
    transport.postMessage({
      type: 'tool_update_subscriptions',
      windowId,
      toolId,
      subscriptions,
    })
  }

  function dispose() {
    unsubscribe()
    for (const [id, entry] of pending) {
      clearTimeout(entry.timer)
      entry.reject(new Error(`Tool IPC disposed before response for ${id}`))
    }
    pending.clear()
    eventListeners.clear()
  }

  return {
    request,
    onEvent,
    updateSubscriptions,
    dispose,
  }
}

/**
 * Vue Composable：供独立工具组件使用，卸载时自动清理监听与计时器
 */
export function useToolIpc(toolId: string, windowId: string): ToolIpcClient {
  const client = createToolIpcClient(toolId, windowId)
  onUnmounted(() => {
    client.dispose()
  })
  return client
}
