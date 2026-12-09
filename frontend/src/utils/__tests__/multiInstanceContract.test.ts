import test from 'node:test'
import assert from 'node:assert/strict'
import { existsSync, readFileSync } from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const __dirname = path.dirname(fileURLToPath(import.meta.url))
const repoRoot = path.resolve(__dirname, '../../../..')

function readRepoFile(relativePath: string): string {
  return readFileSync(path.join(repoRoot, relativePath), 'utf8')
}

test('single-instance mutex is checked before initializing directories, logs, or crash reporter', () => {
  const controller = readRepoFile('src/ControllerMeta.cpp')

  const buildConfigPos = controller.indexOf('g_instanceConfig = BuildInstanceConfig(')
  const createMutexPos = controller.indexOf('g_singleInstanceMutex = CreateMutexW(')
  const ensureDirPos = controller.indexOf('EnsureDirectoryExists(g_instanceConfig.appDataDir')
  const crashInitPos = controller.indexOf('CrashReporter::Initialize(g_instanceConfig.appDataDir)')
  const loggerInitPos = controller.indexOf('AppHost::Get().InitFileLogger(g_instanceConfig.appDataDir)')

  assert.notEqual(buildConfigPos, -1)
  assert.notEqual(createMutexPos, -1)
  assert.notEqual(ensureDirPos, -1)
  assert.notEqual(crashInitPos, -1)
  assert.notEqual(loggerInitPos, -1)

  assert.ok(buildConfigPos < createMutexPos, 'BuildInstanceConfig must precede CreateMutexW')
  assert.ok(createMutexPos < ensureDirPos, 'CreateMutexW must precede EnsureDirectoryExists')
  assert.ok(createMutexPos < crashInitPos, 'CreateMutexW must precede CrashReporter::Initialize')
  assert.ok(createMutexPos < loggerInitPos, 'CreateMutexW must precede InitFileLogger')
})

test('overlay server binds loopback ports exclusively so collisions trigger random fallback', () => {
  const overlay = readRepoFile('src/OverlayServer.cpp')

  assert.match(overlay, /SO_EXCLUSIVEADDRUSE/)
  assert.doesNotMatch(overlay, /setsockopt\([\s\S]{0,80}SO_REUSEADDR/)
  assert.match(overlay, /addr\.sin_port\s*=\s*0;/)
})

test('auto-update blocks installation when another instance runs from the same executable', () => {
  const checker = readRepoFile('src/UpdateChecker.cpp')
  const ipcTypes = readRepoFile('frontend/src/types/ipc.ts')
  const dialog = readRepoFile('frontend/src/components/UpdateDialog.vue')
  const enLocale = readRepoFile('frontend/src/i18n/locales/en.json')
  const zhLocale = readRepoFile('frontend/src/i18n/locales/zh.json')

  assert.match(checker, /HasOtherRunningInstanceForExecutable/)
  assert.match(checker, /CreateToolhelp32Snapshot\(TH32CS_SNAPPROCESS, 0\)/)
  assert.match(checker, /entry\.th32ParentProcessID == currentPid/)
  assert.match(checker, /QueryFullProcessImageNameW/)
  assert.match(checker, /"other_instances_running"/)
  assert.match(ipcTypes, /interface UpdateDownloadErrorPayload[\s\S]{0,120}code\?: string;/)
  assert.match(dialog, /other_instances_running/)
  assert.match(dialog, /update\.install_blocked_title/)
  assert.match(dialog, /update\.other_instances_running/)
  assert.match(enLocale, /"other_instances_running":/)
  assert.match(zhLocale, /"other_instances_running":/)
})

test('user-facing multi-instance guide exists in repo docs and bilingual website docs', () => {
  const guide = readRepoFile('docs/product-specs/multi_instance.md')
  const readme = readRepoFile('README.md')

  assert.match(guide, /--instance/)
  assert.match(guide, /SO_EXCLUSIVEADDRUSE/)
  assert.match(guide, /Steam/)
  assert.match(readme, /docs\/product-specs\/multi_instance\.md/)

  const specsIndexPath = path.join(repoRoot, 'docs/product-specs/index.md')
  if (existsSync(specsIndexPath)) {
    const specsIndex = readRepoFile('docs/product-specs/index.md')
    assert.match(specsIndex, /multi_instance\.md/)
  }

  if (existsSync(path.join(repoRoot, 'website'))) {
    const webZh = readRepoFile('website/src/docs/zh/multi-instance.md')
    const webEn = readRepoFile('website/src/docs/en/multi-instance.md')
    const sitemap = readRepoFile('website/public/sitemap.xml')
    assert.match(webZh, /--instance/)
    assert.match(webEn, /--instance/)
    assert.match(sitemap, /\/docs\/multi-instance<\/loc>/)
  }
})
