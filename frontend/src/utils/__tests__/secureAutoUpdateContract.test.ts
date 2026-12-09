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

test('automatic update download is selected by backend policy instead of renderer URL', () => {
  const router = readRepoFile('src/IpcRouter.cpp')
  const dialog = readRepoFile('frontend/src/components/UpdateDialog.vue')
  const checkerHeader = readRepoFile('include/UpdateChecker.h')

  assert.match(router, /StartDownloadUpdateAsync\(useMirror\)/)
  assert.doesNotMatch(router, /StartDownloadUpdateAsync\(url\)/)
  assert.doesNotMatch(dialog, /type:\s*['"]start_download_update['"][\s\S]{0,160}\burl\s*:/)
  assert.match(dialog, /type:\s*['"]start_download_update['"][\s\S]{0,160}useMirror/)
  assert.match(checkerHeader, /void StartDownloadUpdateAsync\(bool useMirror\);/)
})

test('release metadata supplies an exact asset digest and size', () => {
  const checkerHeader = readRepoFile('include/UpdateChecker.h')
  const checker = readRepoFile('src/UpdateChecker.cpp')

  assert.match(checkerHeader, /std::string downloadDigest;/)
  assert.match(checkerHeader, /uint64_t downloadSize\s*=\s*0;/)
  assert.match(checker, /assetName\s*!=\s*"ControllerMeta\.exe"[\s\S]{0,40}continue/)
  assert.doesNotMatch(checker, /assetName\.rfind\("\.exe"\)/)
  assert.match(checker, /"digest"/)
  assert.match(checker, /"size"/)
})

test('remote version is compared before update metadata is moved into the callback', () => {
  const checker = readRepoFile('src/UpdateChecker.cpp')

  assert.match(
    checker,
    /const bool hasUpdate\s*=\s*IsNewerVersion\(currentVersion, info\.latestVersion\);/,
  )
  assert.match(checker, /callback\(hasUpdate, std::move\(info\), ""\);/)
  assert.doesNotMatch(
    checker,
    /callback\(IsNewerVersion\(currentVersion, info\.latestVersion\), std::move\(info\), ""\);/,
  )
})

test('download pipeline keeps TLS validation and verifies every installed byte', () => {
  const checker = readRepoFile('src/UpdateChecker.cpp')
  const digest = readRepoFile('src/FileDigest.cpp')

  assert.doesNotMatch(checker, /INTERNET_FLAG_IGNORE_CERT_(?:CN|DATE)_INVALID/)
  assert.doesNotMatch(checker, /InternetOpenUrlW|InternetReadFile|#include <wininet\.h>/)
  assert.match(checker, /WinHttpCrackUrl/)
  assert.match(checker, /if \(!WriteFile\([\s\S]{0,180}bytesWritten\s*!=\s*bytesRead/)
  assert.match(checker, /totalRead\s*!=\s*candidate\.downloadSize/)
  assert.match(digest, /BCryptOpenAlgorithmProvider/)
  assert.match(digest, /BCRYPT_SHA256_ALGORITHM/)
  assert.match(digest, /FILE_SHARE_READ/)
  assert.match(checker, /IMAGE_DOS_SIGNATURE/)
  assert.match(checker, /IMAGE_NT_SIGNATURE/)
})

test('updater state and verified path are synchronized', () => {
  const checker = readRepoFile('src/UpdateChecker.cpp')

  assert.match(checker, /enum class UpdateDownloadState/)
  assert.match(checker, /std::mutex/)
  assert.match(checker, /std::lock_guard|std::scoped_lock/)
  assert.doesNotMatch(checker, /static std::wstring g_tempDownloadedExePath/)
  assert.match(checker, /UpdateDownloadState::ready/)
  assert.match(checker, /UpdateDownloadState::applying/)
})

test('self replacement waits for the old process and does not use a delayed command shell', () => {
  const checker = readRepoFile('src/UpdateChecker.cpp')
  const controllerMeta = readRepoFile('src/ControllerMeta.cpp')
  const installer = readRepoFile('src/UpdateInstaller.cpp')
  const project = readRepoFile('ControllerMeta.vcxproj')

  assert.doesNotMatch(checker, /cmd\.exe|ping 127\.0\.0\.1|PostQuitMessage\(0\)/)
  assert.match(checker, /RequestAppExit\(\)/)
  assert.match(controllerMeta, /RunUpdateInstallerMode/)
  assert.match(installer, /WaitForSingleObject/)
  assert.match(installer, /MoveFileExW/)
  assert.match(installer, /MOVEFILE_REPLACE_EXISTING/)
  assert.match(installer, /MOVEFILE_WRITE_THROUGH/)
  assert.match(project, /src\\UpdateInstaller\.cpp/)
})

test('verified update is staged beside the target before replacement', () => {
  const installer = readRepoFile('src/UpdateInstaller.cpp')

  assert.match(installer, /CreateStagedUpdatePath/)
  assert.match(
    installer,
    /CopyFileW\(verifiedSourcePath\.c_str\(\), stagedUpdatePath\.c_str\(\), TRUE\)/,
  )
  assert.match(installer, /--update-source "? \+ QuoteCommandLineArgument\(stagedUpdatePath\)/)
  assert.doesNotMatch(
    installer,
    /--update-source "? \+ QuoteCommandLineArgument\(verifiedSourcePath\)/,
  )
  assert.match(installer, /DeleteFileW\(stagedUpdatePath\.c_str\(\)\)/)
})

test('all update download messages are part of the frontend backend-message union', () => {
  const ipcTypes = readRepoFile('frontend/src/types/ipc.ts')
  const unionStart = ipcTypes.indexOf('export type BackendMessage =')
  const unionEnd = ipcTypes.indexOf('export interface AppState', unionStart)
  assert.notEqual(unionStart, -1)
  assert.notEqual(unionEnd, -1)
  const backendMessageUnion = ipcTypes.slice(unionStart, unionEnd)

  assert.match(backendMessageUnion, /UpdateDownloadProgressPayload/)
  assert.match(backendMessageUnion, /UpdateDownloadCompletePayload/)
  assert.match(backendMessageUnion, /UpdateDownloadCancelledPayload/)
  assert.match(backendMessageUnion, /UpdateDownloadErrorPayload/)
  assert.doesNotMatch(ipcTypes, /interface UpdateDownloadCompletePayload[\s\S]{0,120}tempPath/)
})
