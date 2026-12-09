#include "tools/IToolBackend.h"
#include "tools/ds_info/DsHidSession.h"
#include "tools/ds_info/DsInfoProtocolParser.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;

namespace {

// DualSense 厂测命令枚举
constexpr uint8_t kDevSystem = 1;
constexpr uint8_t kDevAnalogData = 4;
constexpr uint8_t kDevTouch = 5;
constexpr uint8_t kDevBluetooth = 9;
constexpr uint8_t kDevTelemetry = 0x70;

constexpr uint8_t kActGetInfo = 1;
constexpr uint8_t kActReadBdAddr = 2;
constexpr uint8_t kActSolomonUid = 2;
constexpr uint8_t kActBattery = 3;
constexpr uint8_t kActReadPcbaId = 4;
constexpr uint8_t kActSolomonVersion = 4;
constexpr uint8_t kActGetMcuUniqueId = 9;
constexpr uint8_t kActReadPcbaIdFull = 17;
constexpr uint8_t kActReadSerialNumber = 19;
constexpr uint8_t kActReadAssemblePartsInfo = 21;
constexpr uint8_t kActReadBatteryBarcode = 24;
constexpr uint8_t kActReadVcmLeftBarcode = 26;
constexpr uint8_t kActReadVcmRightBarcode = 28;

void AddNonEmptyString(Value& obj, const char* key, const std::string& val, Document::AllocatorType& a) {
    if (!val.empty()) {
        obj.AddMember(Value(key, a), Value(val.c_str(), a), a);
    }
}

std::string SerializeDocument(const Document& doc) {
    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    doc.Accept(writer);
    return buf.GetString();
}

Value BuildHardwareSectionJson(const DsHidSession& session,
                               const DiscoveredDsDevice& target,
                               const DsFirmwareInfo& fwInfo,
                               Document::AllocatorType& a) {
    Value hw(kObjectType);

    if (fwInfo.valid) {
        AddNonEmptyString(hw, "buildTime", fwInfo.buildTimeText, a);
        AddNonEmptyString(hw, "hwInfoHex", fwInfo.hwInfoHex, a);
        AddNonEmptyString(hw, "deviceInfoHex", fwInfo.deviceInfoHex, a);
        AddNonEmptyString(hw, "fwTypeHex", fwInfo.fwTypeHex, a);
        AddNonEmptyString(hw, "swSeriesHex", fwInfo.swSeriesHex, a);
        AddNonEmptyString(hw, "updateVersion", fwInfo.updateVersionText, a);
        AddNonEmptyString(hw, "sblFwVersion", fwInfo.sblFwVersionText, a);
        AddNonEmptyString(hw, "mainFwVersion", fwInfo.mainFwVersionText, a);
        AddNonEmptyString(hw, "dspFwVersion", fwInfo.dspFwVersionText, a);
        AddNonEmptyString(hw, "mcuDspFwVersion", fwInfo.mcuDspFwVersionText, a);
    }

    std::vector<uint8_t> report22;
    if (session.GetFeature(0x22, report22) && report22.size() >= 35 && report22[0] == 0x22) {
        char patchBuf[32]{};
        snprintf(patchBuf, sizeof(patchBuf), "0x%08X", DsInfoParser::ReadU32LE(report22.data() + 31));
        AddNonEmptyString(hw, "btPatchVersion", patchBuf, a);
    }

    std::vector<uint8_t> resp;
    const bool newTraceability = !fwInfo.valid ||
        (((fwInfo.hwInfo & 0xFFFFu) >= 777u && fwInfo.mainFwVersion >= 65655u) || target.isEdge);

    if (newTraceability) {
        if (session.SendTestCommand(kDevSystem, kActReadPcbaIdFull, 24, resp)) {
            std::string pcba = DsInfoParser::ExtractCleanAscii(resp.data(), resp.size());
            std::reverse(pcba.begin(), pcba.end());
            AddNonEmptyString(hw, "pcbaId", pcba, a);
        }
        if (session.SendTestCommand(kDevSystem, kActReadSerialNumber, 32, resp)) {
            const std::string serial = DsInfoParser::ExtractCleanAscii(resp.data(), resp.size());
            AddNonEmptyString(hw, "serialNumber", serial, a);
            AddNonEmptyString(hw, "colorCode", DsInfoParser::InferColorCodeFromSerial(serial), a);
            AddNonEmptyString(hw, "boardModel", DsInfoParser::InferBoardModelFromSerial(serial, target.isEdge), a);
        }
        if (session.SendTestCommand(kDevSystem, kActReadAssemblePartsInfo, 32, resp)) {
            AddNonEmptyString(hw, "assemblePartsInfo", "0x" + DsInfoParser::BytesToHex(resp.data(), resp.size(), true), a);
        }
        if (session.SendTestCommand(kDevSystem, kActReadBatteryBarcode, 32, resp)) {
            AddNonEmptyString(hw, "batteryBarcode", DsInfoParser::ExtractCleanAscii(resp.data(), resp.size()), a);
        }
        if (session.SendTestCommand(kDevSystem, kActReadVcmLeftBarcode, 32, resp)) {
            AddNonEmptyString(hw, "vcmLeftBarcode", DsInfoParser::ExtractCleanAscii(resp.data(), resp.size()), a);
        }
        if (session.SendTestCommand(kDevSystem, kActReadVcmRightBarcode, 32, resp)) {
            AddNonEmptyString(hw, "vcmRightBarcode", DsInfoParser::ExtractCleanAscii(resp.data(), resp.size()), a);
        }
    } else if (session.SendTestCommand(kDevSystem, kActReadPcbaId, 6, resp)) {
        AddNonEmptyString(hw, "pcbaId", "0x" + DsInfoParser::BytesToHex(resp.data(), 6, true), a);
    }

    if (session.SendTestCommand(kDevSystem, kActGetMcuUniqueId, 9, resp) && resp.size() >= 9 && resp[0] == 0) {
        char uidBuf[32]{};
        snprintf(uidBuf, sizeof(uidBuf), "0x%016llX", static_cast<unsigned long long>(DsInfoParser::ReadU64LE(resp.data() + 1)));
        AddNonEmptyString(hw, "uniqueId", uidBuf, a);
    }

    std::string btMac;
    if (session.SendTestCommand(kDevBluetooth, kActReadBdAddr, 6, resp) && resp.size() >= 6) {
        char macBuf[32]{};
        snprintf(macBuf, sizeof(macBuf), "%02X:%02X:%02X:%02X:%02X:%02X",
                 resp[5], resp[4], resp[3], resp[2], resp[1], resp[0]);
        btMac = macBuf;
    } else {
        std::vector<uint8_t> report09;
        if (session.GetFeature(0x09, report09)) {
            btMac = DsInfoParser::ParseBtMacReport0x09(report09.data(), report09.size());
        }
    }
    AddNonEmptyString(hw, "btMacAddress", btMac, a);

    if (!target.isBluetooth) {
        if (session.SendTestCommand(kDevTouch, kActSolomonUid, 8, resp)) {
            AddNonEmptyString(hw, "touchpadId", "0x" + DsInfoParser::BytesToHex(resp.data(), 8, false), a);
        }
        if (session.SendTestCommand(kDevTouch, kActSolomonVersion, 8, resp)) {
            AddNonEmptyString(hw, "touchpadFwVersion", "0x" + DsInfoParser::BytesToHex(resp.data(), 8, false), a);
        }
    }

    if (session.SendTestCommand(kDevAnalogData, kActBattery, 4, resp) && resp.size() >= 2) {
        const uint16_t mv = DsInfoParser::ReadU16LE(resp.data());
        if (mv > 0) {
            char voltBuf[32]{};
            snprintf(voltBuf, sizeof(voltBuf), "%.2f V", static_cast<double>(mv) / 1000.0);
            AddNonEmptyString(hw, "batteryVoltage", voltBuf, a);
        }
    }

    return hw;
}

Value BuildButtonCountsJson(const DsTelemetryInfo& tel, bool isEdge, Document::AllocatorType& a) {
    Value btns(kObjectType);
    btns.AddMember("dpadUp", tel.buttonDPadUp, a);
    btns.AddMember("dpadDown", tel.buttonDPadDown, a);
    btns.AddMember("dpadLeft", tel.buttonDPadLeft, a);
    btns.AddMember("dpadRight", tel.buttonDPadRight, a);
    btns.AddMember("triangle", tel.buttonTriangle, a);
    btns.AddMember("cross", tel.buttonCross, a);
    btns.AddMember("square", tel.buttonSquare, a);
    btns.AddMember("circle", tel.buttonCircle, a);
    btns.AddMember("l1", tel.buttonL1, a);
    btns.AddMember("l2", tel.buttonL2, a);
    btns.AddMember("l3", tel.buttonL3, a);
    btns.AddMember("r1", tel.buttonR1, a);
    btns.AddMember("r2", tel.buttonR2, a);
    btns.AddMember("r3", tel.buttonR3, a);
    btns.AddMember("touchpadTouch", tel.touchpadTouchDetect, a);
    btns.AddMember("touchpadPress", tel.touchpadPress, a);
    btns.AddMember("options", tel.buttonOption, a);
    btns.AddMember("create", tel.buttonCreate, a);
    btns.AddMember("ps", tel.buttonPs, a);
    btns.AddMember("mute", tel.buttonMute, a);
    if (isEdge) {
        btns.AddMember("l2ShortStroke", tel.buttonL2ShortStroke, a);
        btns.AddMember("l2MiddleStroke", tel.buttonL2MiddleStroke, a);
        btns.AddMember("l2FullStroke", tel.buttonL2FullStroke, a);
        btns.AddMember("r2ShortStroke", tel.buttonR2ShortStroke, a);
        btns.AddMember("r2MiddleStroke", tel.buttonR2MiddleStroke, a);
        btns.AddMember("r2FullStroke", tel.buttonR2FullStroke, a);
        btns.AddMember("backLeft", tel.buttonBackLeft, a);
        btns.AddMember("backRight", tel.buttonBackRight, a);
    }
    return btns;
}

Value BuildDiagnosticsSectionJson(const DsHidSession& session,
                                  bool isEdge,
                                  uint16_t updateVersion,
                                  Document::AllocatorType& a) {
    Value diag(kObjectType);
    std::vector<uint8_t> telemetryRaw;
    DsTelemetryInfo tel;
    const size_t maxPages = isEdge ? 6 : 4;
    if (session.ReadPagedTestBlock(kDevTelemetry, kActGetInfo, maxPages, telemetryRaw) && telemetryRaw.size() > 1) {
        tel = DsInfoParser::ParseTelemetryBlock(telemetryRaw.data() + 1, telemetryRaw.size() - 1, isEdge, updateVersion);
    }

    diag.AddMember("available", tel.valid, a);
    diag.AddMember("fullBlock", tel.fullBlock, a);
    if (!tel.valid) {
        return diag;
    }

    diag.AddMember("totalRecordCount", tel.totalRecordCount, a);
    diag.AddMember("totalActiveTime", tel.totalActiveTime, a);
    diag.AddMember("totalChargeTime", tel.totalChargeTime, a);
    diag.AddMember("hapticDeviceActiveTime", tel.hapticDeviceActiveTime, a);
    diag.AddMember("adaptiveTriggerLeftActiveTime", tel.adaptiveTriggerLeftActiveTime, a);
    diag.AddMember("adaptiveTriggerRightActiveTime", tel.adaptiveTriggerRightActiveTime, a);

    if (tel.fullBlock) {
        diag.AddMember("usbConnectCount", tel.usbConnectCount, a);
        diag.AddMember("bluetoothConnectCount", tel.bluetoothConnectCount, a);
        diag.AddMember("bluetoothConnectTimeoutCount", tel.bluetoothConnectTimeoutCount, a);
        diag.AddMember("usbSdpDetectCount", tel.usbSdpDetectCount, a);
        diag.AddMember("usbCdpDetectCount", tel.usbCdpDetectCount, a);
        diag.AddMember("usbDcpDetectCount", tel.usbDcpDetectCount, a);
        diag.AddMember("usbTypec15DetectCount", tel.usbTypec15DetectCount, a);
        diag.AddMember("usbTypec30DetectCount", tel.usbTypec30DetectCount, a);
        diag.AddMember("usbUnknownDetectCount", tel.usbUnknownDetectCount, a);
        diag.AddMember("batteryChargerConnectCount", tel.batteryChargerConnectCount, a);
        diag.AddMember("batteryChargeCount", tel.batteryChargeCount, a);
        diag.AddMember("batteryFullChargeCount", tel.batteryFullChargeCount, a);
        diag.AddMember("headsetDetectCount", tel.headsetDetectCount, a);
        diag.AddMember("headphoneDetectCount", tel.headphoneDetectCount, a);
        diag.AddMember("batteryChargeVoltageErrorCount", tel.batteryChargeVoltageErrorCount, a);
        diag.AddMember("batteryChargeTemperatureErrorCount", tel.batteryChargeTemperatureErrorCount, a);
        diag.AddMember("batteryChargePmicErrorCount", tel.batteryChargePmicErrorCount, a);
        diag.AddMember("subcpuStartupErrorCount", tel.subcpuStartupErrorCount, a);
        diag.AddMember("authChallengeCount", tel.authChallengeCount, a);
        diag.AddMember("authSuccessCount", tel.authSuccessCount, a);
        diag.AddMember("authFailCount", tel.authFailCount, a);
        diag.AddMember("buttons", BuildButtonCountsJson(tel, isEdge, a), a);
    }

    return diag;
}

} // namespace

class DsInfoToolBackend final : public IToolBackend {
public:
    const char* GetToolId() const override { return "ds-info"; }

    void HandleRequest(const ToolRequestContext& ctx, const Value& payload) override {
        if (ctx.action != "read_ds_info") {
            ctx.reply(false, "{}", "unsupported_action");
            return;
        }

        std::string requestedDeviceId;
        if (payload.IsObject() && payload.HasMember("deviceId") && payload["deviceId"].IsString()) {
            requestedDeviceId = payload["deviceId"].GetString();
        }

        std::thread([this, ctx, requestedDeviceId]() {
            std::lock_guard<std::mutex> lock(m_ioMutex);
            ctx.reply(true, CollectDiagnosticsJson(requestedDeviceId), "");
        }).detach();
    }

private:
    std::mutex m_ioMutex;

    static std::string CollectDiagnosticsJson(const std::string& requestedDeviceId) {
        Document doc;
        doc.SetObject();
        auto& a = doc.GetAllocator();

        DiscoveredDsDevice target;
        if (!DsHidSession::DiscoverDevice(requestedDeviceId, target)) {
            doc.AddMember("connected", false, a);
            return SerializeDocument(doc);
        }

        DsHidSession session;
        const bool opened = session.Open(target);

        doc.AddMember("connected", true, a);
        doc.AddMember("deviceName", Value(target.displayName.c_str(), a), a);
        doc.AddMember("model", Value(target.isEdge ? "DualSense Edge" : "DualSense", a), a);
        doc.AddMember("isEdge", target.isEdge, a);
        doc.AddMember("connectionType", Value(target.isBluetooth ? "Bluetooth" : "USB", a), a);

        if (!opened) {
            doc.AddMember("error", "open_hid_failed", a);
            return SerializeDocument(doc);
        }

        doc.AddMember("vendorId", static_cast<int>(target.vendorId), a);
        doc.AddMember("productId", static_cast<int>(target.productId), a);

        std::vector<uint8_t> report20;
        DsFirmwareInfo fwInfo;
        if (session.GetFeature(0x20, report20)) {
            fwInfo = DsInfoParser::ParseFirmwareReport0x20(report20.data(), report20.size());
        }

        doc.AddMember("hardware", BuildHardwareSectionJson(session, target, fwInfo, a), a);
        doc.AddMember("diagnostics", BuildDiagnosticsSectionJson(session, target.isEdge, fwInfo.valid ? fwInfo.updateVersion : 0xFFFFu, a), a);
        return SerializeDocument(doc);
    }
};

std::unique_ptr<IToolBackend> CreateDsInfoToolBackend() {
    return std::make_unique<DsInfoToolBackend>();
}
