"""逐报文扳机批次的契约测试。

两部分：
1. 行为：编译并运行 include/TriggerSampleRing.h 的真实实现（环形覆盖、取走顺序、JSON 形态）。
2. 静态：四条数据源都接入了采样点与批次字段，覆盖值为权威值时不下发 HID 批次，
   占位包带 inputPending，前端优先使用批次而不是单值。

不连接设备、不启动应用、不依赖前端构建产物。
"""

from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include "TriggerSampleRing.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <mutex>

using namespace rapidjson;
struct XInputDataProvider {
    std::mutex m_mutex;
    bool m_hasTarget = true, m_hasData = true, m_connected = true;
    uint8_t m_triggerLRaw = 255, m_triggerRRaw = 0;
    TriggerSampleRing m_triggerSamplesL, m_triggerSamplesR;
    bool PopulateTriggerDocument(Document& doc);
};
// 生产函数插入点

namespace {

void TestAutoTriggerBatches() {
    XInputDataProvider provider;
    Document doc;
    doc.SetObject();
    auto& allocator = doc.GetAllocator();
    doc.AddMember("reportRate", 1000, allocator);
    doc.AddMember("triggerL", 99, allocator);
    doc.AddMember("triggerR", 99, allocator);
    TriggerSampleBatch stale;
    stale.values[0] = 99;
    stale.count = 1;
    AddTriggerBatchMember(doc, "triggerBatchL", stale, allocator);
    AddTriggerBatchMember(doc, "triggerBatchR", stale, allocator);
    AddTriggerBatchDroppedMember(doc, 8, allocator);
    // 模拟两次 UI 推送之间发生的完整行程，重复值也必须保留。
    for (int i = 0; i < 256; ++i) {
        provider.m_triggerSamplesL.Push(static_cast<uint8_t>(i));
        provider.m_triggerSamplesR.Push(static_cast<uint8_t>(255 - i));
    }
    assert(provider.PopulateTriggerDocument(doc));
    assert(doc["reportRate"].GetInt() == 1000);
    assert(doc["triggerL"].GetInt() == 255);
    assert(doc["triggerR"].GetInt() == 0);
    assert(doc["triggerBatchL"].Size() == 256);
    assert(doc["triggerBatchR"].Size() == 256);
    for (unsigned i = 0; i < 256; ++i) {
        assert(doc["triggerBatchL"][i].GetUint() == i);
        assert(doc["triggerBatchR"][i].GetUint() == 255 - i);
    }
    assert(!doc.HasMember("triggerBatchDropped"));
    // 已消费批次不可重发；空数组不能退回按 UI 推送计数。
    assert(provider.PopulateTriggerDocument(doc));
    assert(doc["triggerBatchL"].Empty());
    assert(doc["triggerBatchR"].Empty());
    provider.m_connected = false;
    assert(!provider.PopulateTriggerDocument(doc));
}


void TestOrderAndDrain() {
    TriggerSampleRing ring;
    for (int i = 0; i < 5; ++i) ring.Push(static_cast<uint8_t>(i));
    assert(ring.Size() == 5);

    TriggerSampleBatch batch = ExtractTriggerBatch(ring);
    assert(batch.count == 5);
    assert(batch.dropped == 0);
    for (int i = 0; i < 5; ++i) assert(batch.values[i] == static_cast<uint8_t>(i));
    assert(ring.Size() == 0);

    ring.Push(9);
    batch = ExtractTriggerBatch(ring);
    assert(batch.count == 1 && batch.values[0] == 9 && batch.dropped == 0);
}

void TestWrapAroundKeepsNewest() {
    TriggerSampleRing ring;
    const size_t over = TriggerSampleRing::kCapacity + 7;
    for (size_t i = 0; i < over; ++i) ring.Push(static_cast<uint8_t>(i & 0xFF));

    TriggerSampleBatch batch = ExtractTriggerBatch(ring);
    assert(batch.count == TriggerSampleRing::kCapacity);
    assert(batch.dropped == 7);
    assert(batch.values[0] == static_cast<uint8_t>((over - TriggerSampleRing::kCapacity) & 0xFF));
    assert(batch.values[batch.count - 1] == static_cast<uint8_t>((over - 1) & 0xFF));

    // 清空后 dropped 归零，避免一次积压污染后续推送
    ring.Clear();
    ring.Push(1);
    batch = ExtractTriggerBatch(ring);
    assert(batch.count == 1 && batch.dropped == 0);
}

void TestPartialDrainKeepsNewest() {
    TriggerSampleRing ring;
    for (int i = 0; i < 10; ++i) ring.Push(static_cast<uint8_t>(i));

    uint8_t small[4] = {};
    const size_t taken = ring.DrainTo(small, 4);
    assert(taken == 4);
    assert(small[0] == 6 && small[3] == 9);
    assert(ring.Size() == 0);
}

void TestJsonShape() {
    rapidjson::Document doc;
    doc.SetObject();

    // 空批次也必须写出数组：前端据此区分"本周期没有新样本"与"数据源不支持批次"
    TriggerSampleBatch empty;
    AddTriggerBatchMember(doc, "triggerBatchL", empty, doc.GetAllocator());
    assert(doc.HasMember("triggerBatchL"));
    assert(doc["triggerBatchL"].IsArray());
    assert(doc["triggerBatchL"].Empty());

    TriggerSampleBatch two;
    two.values[0] = 3;
    two.values[1] = 200;
    two.count = 2;
    AddTriggerBatchMember(doc, "triggerBatchR", two, doc.GetAllocator());
    assert(doc["triggerBatchR"].Size() == 2);
    assert(doc["triggerBatchR"][0].GetInt() == 3);
    assert(doc["triggerBatchR"][1].GetInt() == 200);

    AddTriggerBatchDroppedMember(doc, 0, doc.GetAllocator());
    assert(!doc.HasMember("triggerBatchDropped"));
    AddTriggerBatchDroppedMember(doc, 3, doc.GetAllocator());
    assert(doc["triggerBatchDropped"].GetUint() == 3);
}

} // namespace

int main() {
    TestOrderAndDrain();
    TestWrapAroundKeepsNewest();
    TestPartialDrainKeepsNewest();
    TestJsonShape();
    TestAutoTriggerBatches();
    std::printf("trigger sample ring tests passed\n");
    return 0;
}
"""


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def assert_contract(condition, message):
    if not condition:
        raise AssertionError("trigger batch contract failed: " + message)


def build_and_run_ring_tests():
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = subprocess.check_output([
        str(vswhere), "-latest", "-products", "*",
        "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
        "-property", "installationPath",
    ], text=True).strip()
    if not installation:
        raise RuntimeError("MSVC C++ tools were not found")

    setup = Path(installation) / "Common7/Tools/VsDevCmd.bat"
    output = subprocess.check_output(
        f'cmd.exe /d /s /c ""{setup}" -no_logo -arch=x64 >nul && set"',
        text=True, errors="replace",
    )
    environment = dict(os.environ)
    for line in output.splitlines():
        key, separator, value = line.partition("=")
        if separator and key:
            environment[key] = value

    compiler = sorted((Path(installation) / "VC/Tools/MSVC").glob("*/bin/Hostx64/x64/cl.exe"))[-1]
    with tempfile.TemporaryDirectory(prefix="cm-trigger-batch-") as directory:
        source = Path(directory) / "trigger_ring_tests.cpp"
        production = read("src/protocols/XInputDataProvider.cpp")
        start = production.index("bool XInputDataProvider::PopulateTriggerDocument(")
        end = production.index("\n}", start) + 2
        source.write_text(HARNESS.replace("// 生产函数插入点", production[start:end]), encoding="utf-8")
        subprocess.run([
            str(compiler), "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/W4", "/WX",
            "/I" + str(ROOT / "include"), "/Fetrigger_ring_tests.exe", str(source),
        ], cwd=directory, env=environment, check=True)
        subprocess.run([str(Path(directory) / "trigger_ring_tests.exe")], check=True)


def test_ring_is_allocation_free():
    ring = read("include/TriggerSampleRing.h")
    assert_contract("std::array<uint8_t, kCapacity>" in ring, "ring must use a fixed-size array")
    for banned in ("std::vector", "push_back", "std::deque", "make_unique", "make_shared"):
        assert_contract(banned not in ring, f"ring hot path must not use {banned}")
    assert_contract(re.search(r"\bnew\b", ring) is None, "ring hot path must not allocate")


def test_every_data_source_records_and_emits():
    hid = read("src/GamepadHID.cpp")
    assert_contract(hid.count("PushTriggerSampleLocked();") >= 2,
                    "HID must push a sample on both the protocol-handler and generic parse paths")
    assert_contract('AddTriggerBatchMember(d, "triggerBatchL"' in hid,
                    "HID must emit triggerBatchL")

    xinput = read("src/protocols/XInputDataProvider.cpp")
    assert_contract("m_triggerSamplesL.Push(m_triggerLRaw)" in xinput,
                    "XInput must push one sample per new dwPacketNumber")
    assert_contract('AddTriggerBatchMember(d, "triggerBatchL"' in xinput,
                    "XInput must emit triggerBatchL")

    game_input = read("src/protocols/GameInputDataProvider.cpp")
    assert_contract(game_input.count("m_triggerSamplesL.Push(") >= 2,
                    "GameInput must push samples in both polling and callback modes")
    assert_contract('AddTriggerBatchMember(d, "triggerBatchL"' in game_input,
                    "GameInput must emit triggerBatchL")

    steam_poller = read("src/protocols/SteamInputPoller.cpp")
    steam_provider = read("src/protocols/SteamInputDataProvider.cpp")
    assert_contract("m_triggerSamplesL.Push(triggerByteL)" in steam_poller,
                    "SteamInput must push a sample when the trigger value changes")
    assert_contract('AddTriggerBatchMember(d, "triggerBatchL"' in steam_provider,
                    "SteamInput must emit triggerBatchL")


def test_authoritative_overrides_keep_the_batch_but_mark_it():
    """Xbox 类设备在 Auto 下使用 XInput/GameInput 补强：丢弃合轴 HID 批次以避免矛盾，并置 triggerAssisted。"""
    pipeline = read("src/DataPipeline.cpp")
    assert_contract('UpsertBoolMember(d, "triggerAssisted", true)' in pipeline,
                    "independent-trigger assists must mark the payload as assisted")
    assert_contract('d.RemoveMember("triggerBatchL");' in pipeline,
                    "assists must drop the combined-axis HID batch so records match XInput live data")

    auto_route = pipeline[pipeline.index("// Route 4:"):pipeline.index("// Inject global app-level metadata")]
    assert_contract("m_xinputProvider->Update(" in auto_route,
                    "Auto must start XInput acquisition rather than just read UI snapshots")
    assert_contract("m_xinputProvider->PopulateTriggerDocument(d)" in pipeline,
                    "Auto must consume XInput batches after replacing HID data")

    hid = read("src/GamepadHID.cpp")
    emit_block = hid.split("if (hasOverrideTriggers)")[-1]
    assert_contract('AddTriggerBatchMember(d, "triggerBatchL"' in emit_block,
                    "HID must emit the batch for non-assisted reports")

    pending = pipeline.count('d.AddMember("inputPending", true, a);')
    assert_contract(pending >= 2, "placeholder payloads must be marked inputPending")

    ipc = read("frontend/src/types/ipc.ts")
    assert_contract("triggerBatchL?: number[]" in ipc, "frontend payload type must carry the batch")
    assert_contract("inputPending?: boolean" in ipc, "frontend payload type must carry inputPending")
    assert_contract("triggerAssisted?: boolean" in ipc, "frontend payload type must carry triggerAssisted")
    assert_contract("triggerCombinedAxis?: boolean" in ipc, "frontend payload type must carry triggerCombinedAxis")


def test_frontend_prefers_batches():
    composable = read("frontend/src/composables/useTriggerInspection.ts")
    assert_contract("payload.triggerBatchL" in composable, "frontend must read the batched samples")
    assert_contract("if (payload.inputPending) return" in composable,
                    "frontend must not record placeholder payloads")
    assert_contract("payload.triggerL" in composable,
                    "frontend must keep the scalar fallback for sources without batches")


def main():
    build_and_run_ring_tests()
    test_ring_is_allocation_free()
    test_every_data_source_records_and_emits()
    test_authoritative_overrides_keep_the_batch_but_mark_it()
    test_frontend_prefers_batches()
    print("Trigger batch contract checks passed.")


if __name__ == "__main__":
    main()
