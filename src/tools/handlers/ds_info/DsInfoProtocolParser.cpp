#include "tools/ds_info/DsInfoProtocolParser.h"

#include <cstdio>
#include <mutex>

namespace {

constexpr uint16_t kFullTelemetryMinUpdateVer = 1106;
constexpr uint16_t kFullTelemetryMinUpdateVerEdge = 374;

uint32_t ReadButtonCount(const uint8_t* d, size_t off, size_t size) {
    if (off + 4 > size) return 0;
    const uint32_t v = DsInfoParser::ReadU32LE(d + off);
    const uint32_t low = v & 0xFFFFu;
    const uint32_t high = (v >> 16) & 0xFFFFu;
    if (high == 0) return low;
    if (high >= 0xFF00u && low >= 0xFF00u) return 0;
    return low;
}

uint32_t ReadButtonCountHigh(const uint8_t* d, size_t off, size_t size) {
    if (off + 4 > size) return 0;
    const uint16_t v = DsInfoParser::ReadU16LE(d + off + 2);
    return v < 0xFF00u ? v : 0;
}

uint32_t ReadLow24(const uint8_t* d, size_t off, size_t size) {
    if (off + 4 > size) return 0;
    const uint32_t v = DsInfoParser::ReadU32LE(d + off) & 0xFFFFFFu;
    return v < 0xFFFF00u ? v : 0;
}

uint32_t ReadUshortCounter(const uint8_t* d, size_t off, size_t size) {
    if (off + 2 > size) return 0;
    return d[off + 1] < 0xE0u ? DsInfoParser::ReadU16LE(d + off) : d[off];
}

uint32_t ReadEdgeRecordCount(const uint8_t* d, size_t off, size_t size) {
    if (off + 4 > size) return 0;
    const uint32_t v = DsInfoParser::ReadU32LE(d + off);
    if (v == 0xFFFFFFFFu || v < 0xEDF00000u) return 0;
    return v - 0xEDF00000u;
}

uint32_t ReadEdgeStrokeCount(const uint8_t* d, size_t off, size_t size) {
    if (off + 4 > size) return 0;
    const uint32_t v = DsInfoParser::ReadU32LE(d + off);
    const uint32_t low = v & 0xFFFFu;
    const uint32_t high = (v >> 16) & 0xFFFFu;
    if (low >= 0xFF00u) {
        const int64_t decoded = static_cast<int64_t>(v) - static_cast<int64_t>(high * 0x10000u + 0xFF00u);
        if (decoded >= 0 && decoded < 100000) {
            return static_cast<uint32_t>(decoded);
        }
    }
    return high == 0 ? low : v;
}

std::string FormatUpdateVersion(uint16_t ver) {
    char buf[32]{};
    snprintf(buf, sizeof(buf), "%X.%02X", (ver >> 8) & 0xFFu, ver & 0xFFu);
    return buf;
}

std::string FormatThreePartVersion(uint32_t ver) {
    char buf[32]{};
    snprintf(buf, sizeof(buf), "%u.%u.%u",
             (ver >> 24) & 0xFFu,
             (ver >> 16) & 0xFFu,
             ver & 0xFFFFu);
    return buf;
}

std::string FormatDspVersion(uint32_t ver) {
    char buf[32]{};
    snprintf(buf, sizeof(buf), "%04X_%04X", (ver >> 16) & 0xFFFFu, ver & 0xFFFFu);
    return buf;
}

void ParseStandardTelemetryButtons(const uint8_t* d, size_t size, DsTelemetryInfo& t) {
    t.buttonDPadUp = ReadButtonCount(d, 110, size);
    t.buttonDPadDown = ReadButtonCount(d, 114, size);
    t.buttonDPadLeft = ReadButtonCount(d, 118, size);
    t.buttonDPadRight = ReadButtonCount(d, 122, size);
    t.buttonTriangle = ReadButtonCount(d, 126, size);
    t.buttonCross = ReadButtonCount(d, 130, size);
    t.buttonSquare = ReadButtonCount(d, 134, size);
    t.buttonCircle = ReadButtonCount(d, 138, size);
    t.buttonL1 = ReadButtonCount(d, 142, size);
    t.buttonL2 = ReadButtonCount(d, 146, size);
    t.buttonL3 = ReadButtonCount(d, 150, size);
    t.buttonR1 = ReadButtonCount(d, 154, size);
    t.buttonR2 = ReadButtonCount(d, 158, size);
    t.buttonR3 = ReadButtonCount(d, 162, size);
    t.touchpadTouchDetect = ReadButtonCount(d, 166, size);
    t.touchpadPress = ReadButtonCount(d, 170, size);
    t.buttonOption = ReadButtonCount(d, 174, size);
    t.buttonCreate = ReadButtonCount(d, 178, size);
    t.buttonPs = ReadButtonCount(d, 182, size);
    t.buttonMute = ReadButtonCount(d, 186, size);
}

void ParseEdgeTelemetryButtons(const uint8_t* d, size_t size, DsTelemetryInfo& t) {
    t.buttonDPadUp = ReadButtonCount(d, 86, size);
    t.buttonDPadDown = ReadButtonCount(d, 90, size);
    t.buttonDPadLeft = ReadButtonCount(d, 94, size);
    t.buttonDPadRight = ReadButtonCount(d, 98, size);
    t.buttonTriangle = ReadButtonCount(d, 102, size);
    t.buttonCross = ReadButtonCount(d, 106, size);
    t.buttonSquare = ReadButtonCount(d, 110, size);
    t.buttonCircle = ReadButtonCount(d, 114, size);
    t.buttonL1 = ReadButtonCount(d, 118, size);
    t.buttonL2ShortStroke = ReadEdgeStrokeCount(d, 122, size);
    t.buttonL2MiddleStroke = ReadEdgeStrokeCount(d, 126, size);
    t.buttonL2FullStroke = ReadEdgeStrokeCount(d, 130, size);
    t.buttonL2 = t.buttonL2ShortStroke + t.buttonL2MiddleStroke + t.buttonL2FullStroke;
    t.buttonR1 = ReadButtonCount(d, 134, size);
    t.buttonR2ShortStroke = ReadEdgeStrokeCount(d, 138, size);
    t.buttonR2MiddleStroke = ReadEdgeStrokeCount(d, 142, size);
    t.buttonR2FullStroke = ReadEdgeStrokeCount(d, 146, size);
    t.buttonR2 = t.buttonR2ShortStroke + t.buttonR2MiddleStroke + t.buttonR2FullStroke;
    t.touchpadTouchDetect = ReadButtonCount(d, 150, size);
    t.touchpadPress = ReadButtonCount(d, 154, size);
    t.buttonOption = ReadButtonCount(d, 158, size);
    t.buttonCreate = ReadButtonCount(d, 162, size);
    t.buttonPs = ReadButtonCount(d, 166, size);
    t.buttonMute = ReadButtonCountHigh(d, 170, size);
    t.buttonBackLeft = ReadButtonCountHigh(d, 174, size);
    t.buttonBackRight = ReadButtonCountHigh(d, 178, size);
    if (size >= 256) {
        t.buttonL3 = DsInfoParser::ReadU32LE(d + 211);
        t.buttonR3 = DsInfoParser::ReadU32LE(d + 248);
    }
}

} // namespace

namespace DsInfoParser {

uint16_t ReadU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t ReadU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t ReadU64LE(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (i * 8);
    }
    return v;
}

void FillBluetoothFeatureChecksum(uint8_t reportId, uint8_t* payloadWithoutId, size_t payloadLen) {
    if (!payloadWithoutId || payloadLen < 4) {
        return;
    }

    static uint32_t s_crcTable[256];
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            s_crcTable[i] = c;
        }
    });

    uint32_t crc = 0xFFFFFFFFu;
    const uint8_t prefix[2] = { 0x53, reportId };
    for (uint8_t b : prefix) {
        crc = (crc >> 8) ^ s_crcTable[(crc ^ b) & 0xFFu];
    }
    for (size_t i = 0; i < payloadLen - 4; ++i) {
        crc = (crc >> 8) ^ s_crcTable[(crc ^ payloadWithoutId[i]) & 0xFFu];
    }
    crc ^= 0xFFFFFFFFu;

    payloadWithoutId[payloadLen - 4] = static_cast<uint8_t>(crc & 0xFFu);
    payloadWithoutId[payloadLen - 3] = static_cast<uint8_t>((crc >> 8) & 0xFFu);
    payloadWithoutId[payloadLen - 2] = static_cast<uint8_t>((crc >> 16) & 0xFFu);
    payloadWithoutId[payloadLen - 1] = static_cast<uint8_t>((crc >> 24) & 0xFFu);
}

std::string ExtractCleanAscii(const uint8_t* data, size_t maxLen) {
    if (!data || maxLen == 0) {
        return {};
    }
    std::string out;
    out.reserve(maxLen);
    for (size_t i = 0; i < maxLen; ++i) {
        const uint8_t ch = data[i];
        if (ch == 0x00) {
            break;
        }
        if (ch >= 0x20 && ch <= 0x7E) {
            out.push_back(static_cast<char>(ch));
        }
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

std::string BytesToHex(const uint8_t* data, size_t len, bool reverseOrder) {
    if (!data || len == 0) {
        return {};
    }
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        const uint8_t b = reverseOrder ? data[len - 1 - i] : data[i];
        out.push_back(kHex[(b >> 4) & 0x0Fu]);
        out.push_back(kHex[b & 0x0Fu]);
    }
    return out;
}

std::string InferBoardModelFromSerial(const std::string& serialNumber, bool isEdge) {
    if (isEdge) {
        return "DualSense Edge";
    }
    if (serialNumber.size() >= 2 && serialNumber[1] >= '1' && serialNumber[1] <= '5') {
        return std::string("BDM-0") + serialNumber[1] + "0";
    }
    return {};
}

std::string InferColorCodeFromSerial(const std::string& serialNumber) {
    if (serialNumber.size() < 6) {
        return {};
    }
    const std::string code = serialNumber.substr(4, 2);
    if (code == "00") return "white";
    if (code == "01") return "midnight_black";
    if (code == "02") return "cosmic_red";
    if (code == "03") return "nova_pink";
    if (code == "04") return "galactic_purple";
    if (code == "05") return "starlight_blue";
    if (code == "06") return "grey_camouflage";
    if (code == "07") return "volcanic_red";
    if (code == "08") return "sterling_silver";
    if (code == "09") return "cobalt_blue";
    if (code == "10") return "chroma_teal";
    if (code == "11") return "chroma_indigo";
    if (code == "12") return "chroma_pearl";
    if (code == "30") return "edge_white";
    return {};
}

DsFirmwareInfo ParseFirmwareReport0x20(const uint8_t* data, size_t size) {
    DsFirmwareInfo info;
    if (!data || size < 60 || data[0] != 0x20) {
        return info;
    }

    info.valid = true;
    info.buildDate = ExtractCleanAscii(data + 1, 11);
    info.buildTime = ExtractCleanAscii(data + 12, 8);
    info.buildTimeText = info.buildDate + " " + info.buildTime;
    info.fwType = ReadU16LE(data + 20);
    info.swSeries = ReadU16LE(data + 22);
    info.hwInfo = ReadU32LE(data + 24);
    info.mainFwVersion = ReadU32LE(data + 28);
    info.deviceInfoHex = "0x" + BytesToHex(data + 32, 12, true);
    info.updateVersion = ReadU16LE(data + 44);
    info.sblFwVersion = ReadU32LE(data + 48);
    info.dspFwVersion = ReadU32LE(data + 52);
    info.spiderDspFwVersion = ReadU32LE(data + 56);

    char buf[32]{};
    snprintf(buf, sizeof(buf), "0x%08X", info.hwInfo);
    info.hwInfoHex = buf;

    snprintf(buf, sizeof(buf), "0x%04X", info.fwType);
    info.fwTypeHex = buf;

    snprintf(buf, sizeof(buf), "0x%04X", info.swSeries);
    info.swSeriesHex = buf;

    info.updateVersionText = FormatUpdateVersion(info.updateVersion);
    info.sblFwVersionText = FormatThreePartVersion(info.sblFwVersion);
    info.mainFwVersionText = FormatThreePartVersion(info.mainFwVersion);
    info.dspFwVersionText = FormatDspVersion(info.dspFwVersion);
    info.mcuDspFwVersionText = FormatThreePartVersion(info.spiderDspFwVersion);
    return info;
}

std::string ParseBtMacReport0x09(const uint8_t* data, size_t size) {
    if (!data || size < 7 || data[0] != 0x09) {
        return {};
    }
    char macBuf[32]{};
    snprintf(macBuf, sizeof(macBuf), "%02X:%02X:%02X:%02X:%02X:%02X",
             data[6], data[5], data[4], data[3], data[2], data[1]);
    return macBuf;
}

DsTelemetryInfo ParseTelemetryBlock(const uint8_t* d, size_t size, bool isEdge, uint16_t updateVersion) {
    DsTelemetryInfo t;
    if (!d || size < 25) {
        return t;
    }

    t.valid = true;
    const uint16_t minVer = isEdge ? kFullTelemetryMinUpdateVerEdge : kFullTelemetryMinUpdateVer;
    if (updateVersion <= minVer || size < 190) {
        t.fullBlock = false;
        t.totalActiveTime = ReadLow24(d, 21, size);
        return t;
    }

    t.fullBlock = true;
    t.totalRecordCount = isEdge ? ReadEdgeRecordCount(d, 17, size) : ReadU32LE(d + 17);
    t.totalActiveTime = ReadLow24(d, 21, size);
    t.totalChargeTime = ReadLow24(d, 25, size);
    t.hapticDeviceActiveTime = ReadLow24(d, 29, size);
    t.adaptiveTriggerLeftActiveTime = ReadButtonCount(d, 33, size);
    t.adaptiveTriggerRightActiveTime = ReadButtonCount(d, 37, size);

    t.batteryChargeCount = ReadUshortCounter(d, 41, size);
    t.usbSdpDetectCount = ReadU16LE(d + 43);
    t.usbCdpDetectCount = ReadUshortCounter(d, 45, size);
    t.usbDcpDetectCount = ReadU16LE(d + 47);
    t.usbTypec15DetectCount = ReadU16LE(d + 49);
    t.usbTypec30DetectCount = ReadU16LE(d + 51);
    t.usbUnknownDetectCount = ReadU16LE(d + 53);
    t.batteryChargerConnectCount = ReadU16LE(d + 55);
    t.batteryChargeVoltageErrorCount = d[57];
    t.batteryChargeTemperatureErrorCount = d[58];
    t.batteryChargePmicErrorCount = d[59];
    t.batteryFullChargeCount = ReadU16LE(d + 60);
    t.headsetDetectCount = ReadU16LE(d + 62);
    t.headphoneDetectCount = ReadU16LE(d + 64);
    t.usbConnectCount = ReadU16LE(d + 66);
    t.bluetoothConnectCount = ReadU16LE(d + 68);
    t.bluetoothConnectTimeoutCount = ReadU16LE(d + 70);
    t.subcpuStartupErrorCount = ReadU16LE(d + 72);
    t.authChallengeCount = ReadButtonCount(d, 74, size);
    t.authSuccessCount = ReadButtonCount(d, 78, size);
    t.authFailCount = ReadButtonCount(d, 82, size);

    if (isEdge) {
        ParseEdgeTelemetryButtons(d, size, t);
    } else {
        ParseStandardTelemetryButtons(d, size, t);
    }
    return t;
}

} // namespace DsInfoParser
