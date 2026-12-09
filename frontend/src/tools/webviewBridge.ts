/**
 * WebView2 消息桥接轻量封装（供 ToolHostShell 与 useToolIpc 共享，消除重复类型断言与 JSON 解析）
 */
export interface WebView2Bridge {
  postMessage: (message: unknown) => void
  addEventListener: (event: 'message', listener: (event: { data: unknown }) => void) => void
  removeEventListener: (event: 'message', listener: (event: { data: unknown }) => void) => void
}

export function getWebView2Bridge(): WebView2Bridge | undefined {
  return (window as unknown as { chrome?: { webview?: WebView2Bridge } }).chrome?.webview
}

export function subscribeWebView2Messages(listener: (msg: unknown) => void): () => void {
  const webview = getWebView2Bridge()
  if (!webview) {
    return () => {}
  }

  const handler = (event: { data: unknown }) => {
    let payload = event.data
    if (typeof payload === 'string') {
      try {
        payload = JSON.parse(payload)
      } catch {
        return
      }
    }
    listener(payload)
  }

  webview.addEventListener('message', handler)
  return () => {
    webview.removeEventListener('message', handler)
  }
}
