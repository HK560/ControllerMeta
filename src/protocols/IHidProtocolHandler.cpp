#include "../include/protocols/IHidProtocolHandler.h"
#include "../include/protocols/HidProtocolSwitchPro.h"
#include "../include/protocols/HidProtocolDS5.h"
#include "../include/protocols/HidProtocolDS4.h"

// ═══════════════════════════════════════════════════════════════
// Factory Method — Create protocol handler based on VID:PID
// ═══════════════════════════════════════════════════════════════

std::unique_ptr<IHidProtocolHandler> IHidProtocolHandler::Create(DWORD vendorId,
                                                                   DWORD productId) {
    // 0x2009 = Switch Pro, 0x2006 = Joy-Con (L), 0x2007 = Joy-Con (R), 0x200e = Joy-Con Charging Grip
    if (vendorId == 0x057E && (productId == 0x2009 || productId == 0x2006 || productId == 0x2007 || productId == 0x200E)) {
        return std::make_unique<HidProtocolSwitchPro>();
    }

    // Sony DualSense (PS5) / DualSense Edge
    // PID 0x0CE6: DualSense
    // PID 0x0DF2: DualSense Edge
    if (vendorId == 0x054C && (productId == 0x0CE6 || productId == 0x0DF2)) {
        return std::make_unique<HidProtocolDS5>(productId == 0x0DF2);
    }

    // Sony DualShock 4 (PS4)
    // PID 0x05C4: original DS4
    // PID 0x09CC: DS4 v2
    if (vendorId == 0x054C && (productId == 0x05C4 || productId == 0x09CC)) {
        return std::make_unique<HidProtocolDS4>();
    }

    // No specialized handler for this device → use generic HID path
    return nullptr;
}
