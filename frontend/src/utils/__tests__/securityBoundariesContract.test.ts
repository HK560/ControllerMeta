import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const repoRoot = path.resolve(__dirname, '../../../..')

function readRepoFile(relativePath: string): string {
  return readFileSync(path.join(repoRoot, relativePath), 'utf8')
}

test('overlay server keeps network I/O out of the capture path and bounds resources', () => {
  const overlay = readRepoFile('src/OverlayServer.cpp')
  const header = readRepoFile('include/OverlayServer.h')

  // 默认只监听回环地址，避免手柄实时状态暴露到局域网。
  assert.match(overlay, /INADDR_LOOPBACK/)
  assert.doesNotMatch(overlay, /INADDR_ANY/)

  // 采集热路径只入队；网络发送由 sender 线程串行执行。
  assert.match(header, /kMaxQueuedFrames/)
  assert.match(header, /std::deque<std::string> m_sendQueue/)
  assert.match(overlay, /void OverlayServer::SenderLoop\(\)/)
  assert.doesNotMatch(
    overlay,
    /void OverlayServer::BroadcastGamepadData[\s\S]{0,600}?\bsend\(/,
  )

  // 慢速客户端与半开连接都必须有界：发送超时、接收超时、并发上限。
  assert.match(overlay, /SO_SNDTIMEO/)
  assert.match(overlay, /SO_RCVTIMEO/)
  assert.match(overlay, /kMaxConnections/)

  // 停止时必须回收 accept / sender / 客户端工作线程。
  assert.match(overlay, /ReapClientWorkers\(true\)/)
  assert.match(overlay, /m_acceptThread\.join\(\)/)
  assert.match(overlay, /m_senderThread\.join\(\)/)
})

test('webview IPC is restricted to the trusted origin and a read-only overlay surface', () => {
  const controller = readRepoFile('src/ControllerMeta.cpp')
  const overlayWindow = readRepoFile('src/DesktopOverlayWindow.cpp')
  const router = readRepoFile('src/IpcRouter.cpp')
  const routerHeader = readRepoFile('include/IpcRouter.h')

  assert.match(routerHeader, /enum class Surface/)
  assert.match(routerHeader, /Surface surface = Surface::MainWindow/)
  assert.match(router, /surface == Surface::DesktopOverlay/)
  assert.match(overlayWindow, /IpcRouter::Surface::DesktopOverlay/)

  // 主 WebView 校验消息来源并阻断不受信任的导航/新窗口。
  assert.match(controller, /get_Source\(&sourceRaw\)/)
  assert.match(controller, /IsAllowedMainWebViewSource/)
  assert.match(controller, /add_NavigationStarting/)
  assert.match(controller, /put_Cancel\(TRUE\)/)
  assert.match(controller, /add_NewWindowRequested/)

  // 外链只允许 http/https，不再把原始字符串交给 ShellExecuteA。
  assert.match(router, /OpenExternalUrl\(wideUrl\)/)
  assert.doesNotMatch(router, /ShellExecuteA\(/)
})

test('updater re-verifies the package before and after replacement', () => {
  const checker = readRepoFile('src/UpdateChecker.cpp')
  const installer = readRepoFile('src/UpdateInstaller.cpp')

  assert.match(checker, /ComputeFileSha256/)
  assert.match(installer, /--update-digest/)
  assert.match(installer, /--update-size/)
  assert.match(installer, /VerifyPackageFile/)
  assert.match(installer, /CreateBackupPath/)
  assert.match(installer, /FILE_ATTRIBUTE_REPARSE_POINT/)
  assert.match(
    installer,
    /Installed executable failed post-replacement verification[\s\S]{0,120}return 8/,
  )
})

test('app-data cleanup is scoped by instance ownership marker', () => {
  const controller = readRepoFile('src/ControllerMeta.cpp')

  assert.match(controller, /\.cm-instance/)
  assert.match(controller, /ReadInstanceMarker/)
  assert.match(controller, /WriteInstanceMarker/)
  assert.match(controller, /preserveInstances/)
  assert.match(controller, /IsAllowedCleanupTarget\(targetDir, parameters\.instanceId, preserveInstances\)/)

  // Steam 与普通布局都必须可用，且默认实例清理时跳过 instances 子树。
  assert.match(controller, /L"ControllerMetaSteam"/)
  assert.match(
    controller,
    /if \(preserveInstances &&[\s\S]{0,120}_wcsicmp\(entry\.path\(\)\.filename\(\)\.c_str\(\), L"instances"\)/,
  )
})
