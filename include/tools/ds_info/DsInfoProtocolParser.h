#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// DualSense / DualSense Edge 固件 Report 0x20 解析结果（纯数据结构，无平台依赖）
struct DsFirmwareInfo {
    bool valid = false;
    std::string buildDate;
    std::string buildTime;
    uint16_t fwType = 0;
    uint16_t swSeries = 0;
    uint32_t hwInfo = 0;
    uint32_t mainFwVersion = 0;
    uint32_t sblFwVersion = 0;
    uint32_t dspFwVersion = 0;
    uint32_t spiderDspFwVersion = 0;
    uint16_t updateVersion = 0;

    std::string buildTimeText;
    std::string hwInfoHex;
    std::string deviceInfoHex;
    std::string fwTypeHex;
    std::string swSeriesHex;
    std::string updateVersionText;
    std::string sblFwVersionText;
    std::string mainFwVersionText;
    std::string dspFwVersionText;
    std::string mcuDspFwVersionText;
};

// DualSense / DualSense Edge 遥测诊断块（0x70 / 0x01）解析结果
struct DsTelemetryInfo {
    bool valid = false;
    bool fullBlock = false;

    // 使用时间（单位：秒）
    uint32_t totalRecordCount = 0;
    uint32_t totalActiveTime = 0;
    uint32_t totalChargeTime = 0;
    uint32_t hapticDeviceActiveTime = 0;
    uint32_t adaptiveTriggerLeftActiveTime = 0;
    uint32_t adaptiveTriggerRightActiveTime = 0;

    // 连接与电池统计
    uint32_t usbConnectCount = 0;
    uint32_t bluetoothConnectCount = 0;
    uint32_t bluetoothConnectTimeoutCount = 0;
    uint32_t usbSdpDetectCount = 0;
    uint32_t usbCdpDetectCount = 0;
    uint32_t usbDcpDetectCount = 0;
    uint32_t usbTypec15DetectCount = 0;
    uint32_t usbTypec30DetectCount = 0;
    uint32_t usbUnknownDetectCount = 0;
    uint32_t batteryChargerConnectCount = 0;
    uint32_t batteryChargeCount = 0;
    uint32_t batteryFullChargeCount = 0;
    uint32_t headsetDetectCount = 0;
    uint32_t headphoneDetectCount = 0;
    uint32_t batteryChargeVoltageErrorCount = 0;
    uint32_t batteryChargeTemperatureErrorCount = 0;
    uint32_t batteryChargePmicErrorCount = 0;
    uint32_t subcpuStartupErrorCount = 0;
    uint32_t authChallengeCount = 0;
    uint32_t authSuccessCount = 0;
    uint32_t authFailCount = 0;

    // 历史按键按压次数
    uint32_t buttonDPadUp = 0;
    uint32_t buttonDPadDown = 0;
    uint32_t buttonDPadLeft = 0;
    uint32_t buttonDPadRight = 0;
    uint32_t buttonTriangle = 0;
    uint32_t buttonCross = 0;
    uint32_t buttonSquare = 0;
    uint32_t buttonCircle = 0;
    uint32_t buttonL1 = 0;
    uint32_t buttonL2 = 0;
    uint32_t buttonL3 = 0;
    uint32_t buttonR1 = 0;
    uint32_t buttonR2 = 0;
    uint32_t buttonR3 = 0;
    uint32_t touchpadTouchDetect = 0;
    uint32_t touchpadPress = 0;
    uint32_t buttonOption = 0;
    uint32_t buttonCreate = 0;
    uint32_t buttonPs = 0;
    uint32_t buttonMute = 0;

    // Edge 专属扩展计数
    uint32_t buttonL2ShortStroke = 0;
    uint32_t buttonL2MiddleStroke = 0;
    uint32_t buttonL2FullStroke = 0;
    uint32_t buttonR2ShortStroke = 0;
    uint32_t buttonR2MiddleStroke = 0;
    uint32_t buttonR2FullStroke = 0;
    uint32_t buttonBackLeft = 0;
    uint32_t buttonBackRight = 0;
};

namespace DsInfoParser {

uint16_t ReadU16LE(const uint8_t* p);
uint32_t ReadU32LE(const uint8_t* p);
uint64_t ReadU64LE(const uint8_t* p);

DsFirmwareInfo ParseFirmwareReport0x20(const uint8_t* data, size_t size);
std::string ParseBtMacReport0x09(const uint8_t* data, size_t size);
DsTelemetryInfo ParseTelemetryBlock(const uint8_t* data, size_t size, bool isEdge, uint16_t updateVersion);

std::string InferBoardModelFromSerial(const std::string& serialNumber, bool isEdge);
std::string InferColorCodeFromSerial(const std::string& serialNumber);
std::string ExtractCleanAscii(const uint8_t* data, size_t maxLen);
std::string BytesToHex(const uint8_t* data, size_t len, bool reverseOrder = false);
void FillBluetoothFeatureChecksum(uint8_t reportId, uint8_t* payloadWithoutId, size_t payloadLen);

} // namespace DsInfoParser
