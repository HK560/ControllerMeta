import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { resolve } from 'node:path'
import test from 'node:test'

const repoRoot = resolve(import.meta.dirname, '../../../..')
const readRepoFile = (path: string) => readFileSync(resolve(repoRoot, path), 'utf8')

test('hotplug callers retain device ownership outside the manager lock', () => {
  const header = readRepoFile('include/GamepadManager.h')
  const manager = readRepoFile('src/GamepadManager.cpp')
  const pipeline = readRepoFile('src/DataPipeline.cpp')
  const monitor = readRepoFile('src/HidMonitorService.cpp')

  assert.match(header, /std::shared_ptr<IGamepad> GetActiveDevice\(\)/)
  assert.match(header, /std::vector<std::shared_ptr<IGamepad>> GetAllDevices\(\) const/)
  assert.match(header, /std::unordered_map<void\*, std::shared_ptr<GamepadHID>> m_hidDevices/)
  assert.match(header, /std::shared_ptr<IGamepad> m_xinputSlots\[4\]/)
  assert.match(header, /std::unordered_map<std::string, std::shared_ptr<GamepadGameInput>> m_gameInputDevices/)
  assert.match(header, /std::unordered_map<uint64_t, std::shared_ptr<GamepadSteamInput>> m_steamInputDevices/)
  assert.match(manager, /std::shared_ptr<GamepadHID> device;/)
  assert.match(manager, /std::vector<std::shared_ptr<GamepadHID>> devices;/)
  assert.match(pipeline, /auto device = m_gamepadManager->GetActiveDevice\(\)/)
  assert.match(monitor, /std::shared_ptr<IGamepad> FindMonitorDevice/)
})
