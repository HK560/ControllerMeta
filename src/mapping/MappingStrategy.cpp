#include "mapping/MappingStrategy.h"
#include "protocols/IHidProtocolHandler.h"
#include "GameInputHelper.h"
#include "GamepadButtons.h"
#include <algorithm>

namespace {

// 标准 HID 默认按钮布局：usage 1→A, 2→B, 3→X, 4→Y, 5→LB, 6→RB, 7→Back, 8→Start, 9→L3, 10→R3
// 为 Xbox 设备应用标准的 XInput 物理索引映射（0:A, 1:B, 2:X, 3:Y, 4:LB, 5:RB, 6:Back, 7:Start, 8:LSB, 9:RSB）
void BuildXInputHIDButtonMap(ControllerProfile& profile) {
    profile.buttonMap = {
        CM_BTN_A,       // 0
        CM_BTN_B,       // 1
        CM_BTN_X,       // 2
        CM_BTN_Y,       // 3
        CM_BTN_LB,      // 4
        CM_BTN_RB,      // 5
        CM_BTN_BACK,    // 6
        CM_BTN_START,   // 7
        CM_BTN_L3,      // 8
        CM_BTN_R3,      // 9
        CM_BTN_GUIDE    // 10
    };
}

void BuildDefaultButtonMap(ControllerProfile& profile) {
    static const DWORD kDefaultMap[] = {
        CM_BTN_A, CM_BTN_B, CM_BTN_X, CM_BTN_Y,
        CM_BTN_LB, CM_BTN_RB,
        CM_BTN_BACK, CM_BTN_START,
        CM_BTN_L3, CM_BTN_R3,
    };
    profile.buttonMap.assign(32, 0);
    for (size_t i = 0; i < std::size(kDefaultMap); i++)
        profile.buttonMap[i] = kDefaultMap[i];
}

// 根据 HID Usage 语义构建轴映射（仅依赖 HID 规范定义，不依赖任何数据库）
void BuildHIDSemanticMapping(ControllerProfile& profile, const std::vector<HIDP_VALUE_CAPS>& axisCaps) {
    profile.axes.clear();
    profile.matchByAxisIndex = false;
    bool assignedRX = false, assignedRY = false;
    for (const auto& cap : axisCaps) {
        USAGE u = cap.IsRange ? cap.Range.UsageMin : cap.NotRange.Usage;
        AxisRole role = AxisRole::Ignored;
        if (cap.UsagePage == 0x0001) {
            switch (u) {
                case 0x30: role = AxisRole::LeftStickX;  break;
                case 0x31: role = AxisRole::LeftStickY;  break;
                case 0x32: if (!assignedRX) { role = AxisRole::RightStickX; assignedRX = true; } break;
                case 0x33: if (!assignedRX) { role = AxisRole::RightStickX; assignedRX = true; } break;
                case 0x34: if (!assignedRY) { role = AxisRole::RightStickY; assignedRY = true; } break;
                case 0x35: if (!assignedRY) { role = AxisRole::RightStickY; assignedRY = true; } break;
                default: break;
            }
        } else if (cap.UsagePage == 0x0002) {
            switch (u) {
                case 0x00C4: role = AxisRole::TriggerLeft;  break;
                case 0x00C5: role = AxisRole::TriggerRight; break;
                default: break;
            }
        }
        if (role != AxisRole::Ignored)
            profile.axes.push_back({ u, role, false });
    }
}

// 将 GameInput controllerButtonLabels 翻译为按钮映射（index i = HID button usage i+1）
void BuildGameInputButtonMapping(const GameInputHelper::GameInputLabels& gi, ControllerProfile& profile) {
    using namespace GameInput::v3;
    struct LabelToCMBtn { GameInputLabel label; DWORD cmbtn; };
    static const LabelToCMBtn kMap[] = {
        { GameInputLabelXboxA,                CM_BTN_A              },
        { GameInputLabelXboxB,                CM_BTN_B              },
        { GameInputLabelXboxX,                CM_BTN_X              },
        { GameInputLabelXboxY,                CM_BTN_Y              },
        { GameInputLabelIconCross,            CM_BTN_A              },
        { GameInputLabelIconCircle,           CM_BTN_B              },
        { GameInputLabelIconSquare,           CM_BTN_X              },
        { GameInputLabelIconTriangle,         CM_BTN_Y              },

        { GameInputLabelXboxLeftShoulder,     CM_BTN_LB             },
        { GameInputLabelXboxRightShoulder,    CM_BTN_RB             },
        { GameInputLabelL1,                   CM_BTN_LB             },
        { GameInputLabelR1,                   CM_BTN_RB             },
        { GameInputLabelLB,                   CM_BTN_LB             },
        { GameInputLabelRB,                   CM_BTN_RB             },

        { GameInputLabelXboxBack,             CM_BTN_BACK           },
        { GameInputLabelXboxView,             CM_BTN_BACK           },
        { GameInputLabelXboxStart,            CM_BTN_START          },
        { GameInputLabelXboxMenu,             CM_BTN_START          },
        { GameInputLabelXboxGuide,            CM_BTN_GUIDE          },
        { GameInputLabelView,                 CM_BTN_BACK           },
        { GameInputLabelMenu,                 CM_BTN_START          },
        { GameInputLabelBack,                 CM_BTN_BACK           },
        { GameInputLabelStart,                CM_BTN_START          },
        { GameInputLabelSelect,               CM_BTN_BACK           },
        { GameInputLabelOptions,              CM_BTN_START          },
        { GameInputLabelShare,                CM_BTN_BACK           },
        { GameInputLabelHome,                 CM_BTN_GUIDE          },
        { GameInputLabelGuide,                CM_BTN_GUIDE          },

        { GameInputLabelXboxLeftStickButton,  CM_BTN_L3             },
        { GameInputLabelXboxRightStickButton, CM_BTN_R3             },
        { GameInputLabelL3,                   CM_BTN_L3             },
        { GameInputLabelR3,                   CM_BTN_R3             },
        { GameInputLabelLSB,                  CM_BTN_L3             },
        { GameInputLabelRSB,                  CM_BTN_R3             },

        { GameInputLabelXboxPaddle1,          CM_BTN_PADDLE_1       },
        { GameInputLabelXboxPaddle2,          CM_BTN_PADDLE_2       },
        { GameInputLabelXboxPaddle3,          CM_BTN_PADDLE_3       },
        { GameInputLabelXboxPaddle4,          CM_BTN_PADDLE_4       },
        { GameInputLabelPaddleLeft1,          CM_BTN_PADDLE_1       },
        { GameInputLabelPaddleLeft2,          CM_BTN_PADDLE_2       },
        { GameInputLabelPaddleRight1,         CM_BTN_PADDLE_3       },
        { GameInputLabelPaddleRight2,         CM_BTN_PADDLE_4       },
        
        { GameInputLabelXboxDPadUp,           CM_BTN_UP             },
        { GameInputLabelXboxDPadDown,         CM_BTN_DOWN           },
        { GameInputLabelXboxDPadLeft,         CM_BTN_LEFT           },
        { GameInputLabelXboxDPadRight,        CM_BTN_RIGHT          },
        { GameInputLabelUp,                   CM_BTN_UP             },
        { GameInputLabelDown,                 CM_BTN_DOWN           },
        { GameInputLabelLeft,                 CM_BTN_LEFT           },
        { GameInputLabelRight,                CM_BTN_RIGHT          },
    };

    size_t count = std::max<size_t>(32, gi.buttonLabels.size());
    profile.buttonMap.assign(count, 0);
    for (size_t i = 0; i < gi.buttonLabels.size(); ++i) {
        for (const auto& m : kMap) {
            if (gi.buttonLabels[i] == m.label) {
                profile.buttonMap[i] = m.cmbtn;
                break;
            }
        }
    }
}

// 根据 GameInput semantic mapper 构建轴映射
void BuildGameInputAxisMapping(const GUID& containerId, ControllerProfile& profile, const std::vector<HIDP_VALUE_CAPS>& axisCaps) {
    using namespace GameInput::v3;
    profile.axes.clear();
    profile.matchByAxisIndex = false;
    
    struct AxisMap { GameInputGamepadAxes axis; AxisRole role; };
    static const AxisMap kMap[] = {
        { GameInputGamepadLeftThumbstickX,  AxisRole::LeftStickX },
        { GameInputGamepadLeftThumbstickY,  AxisRole::LeftStickY },
        { GameInputGamepadRightThumbstickX, AxisRole::RightStickX },
        { GameInputGamepadRightThumbstickY, AxisRole::RightStickY },
        { GameInputGamepadLeftTrigger,      AxisRole::TriggerLeft },
        { GameInputGamepadRightTrigger,     AxisRole::TriggerRight },
    };

    for (const auto& m : kMap) {
        uint32_t idx = 0;
        if (GameInputHelper::Instance().GetGamepadAxisMapping(containerId, m.axis, idx)) {
            if (idx < axisCaps.size()) {
                USAGE u = axisCaps[idx].IsRange ? axisCaps[idx].Range.UsageMin : axisCaps[idx].NotRange.Usage;
                profile.axes.push_back({ u, m.role, false });
            }
        }
    }
}

// ─── Concrete Strategies ──────────────────────────────────────

class ProtocolHandlerStrategy : public IMappingStrategy {
public:
    bool BuildProfile(const MappingContext& ctx, ControllerProfile& profile) override {
        if (ctx.protocolHandler) {
            ctx.protocolHandler->BuildProfile(profile, ctx.driverFriendlyName);
            return true;
        }
        return false;
    }
    std::string GetName() const override { return "Protocol Handler"; }
};

class PlayStationStrategy : public IMappingStrategy {
public:
    bool BuildProfile(const MappingContext& ctx, ControllerProfile& profile) override {
        // Sony 控制器使用 PlayStation HID 轴布局：
        //   X(0x30)=LX, Y(0x31)=LY, Z(0x32)=RX,
        //   Rx(0x33)=LT, Ry(0x34)=RT, Rz(0x35)=RY   ← 触发器在 Page 0x01 Rx/Ry，非 Page 0x02
        bool isSonyDS4 = (ctx.vendorId == 0x054C && (ctx.productId == 0x05C4 || ctx.productId == 0x09CC));
        bool isSonyDS5 = (ctx.vendorId == 0x054C && (ctx.productId == 0x0CE6 || ctx.productId == 0x0DF2));
        
        // This strategy works for BOTH forced PS mode and autodetected Sony modes.
        const char* sonyName = isSonyDS5 ? "DualSense" : "DualShock 4";
        profile.name    = ctx.driverFriendlyName.empty() ? sonyName : ctx.driverFriendlyName;
        profile.hatBase = HatBase::ZeroBased;
        profile.axes    = {
            { 0x30, AxisRole::LeftStickX,   false },
            { 0x31, AxisRole::LeftStickY,   false },
            { 0x32, AxisRole::RightStickX,  false },
            { 0x33, AxisRole::TriggerLeft,  false },  // Rx → LT
            { 0x34, AxisRole::TriggerRight, false },  // Ry → RT
            { 0x35, AxisRole::RightStickY,  false },  // Rz → RY
        };
        profile.matchByAxisIndex = false;
        profile.buttonMap.assign(32, 0);
        static const DWORD kSonyBtns[] = {
            CM_BTN_X, CM_BTN_A, CM_BTN_B, CM_BTN_Y,
            CM_BTN_LB, CM_BTN_RB, 0, 0,
            CM_BTN_BACK, CM_BTN_START, CM_BTN_L3, CM_BTN_R3, CM_BTN_GUIDE,
        };
        for (size_t i = 0; i < std::size(kSonyBtns); i++) profile.buttonMap[i] = kSonyBtns[i];
        return true;
    }
    std::string GetName() const override { return "PlayStation Layout"; }
};

class GameInputStrategy : public IMappingStrategy {
public:
    bool BuildProfile(const MappingContext& ctx, ControllerProfile& profile) override {
        if (ctx.containerId == GUID_NULL) return false;
        GameInputHelper::GameInputLabels gi;
        if (!GameInputHelper::Instance().GetLabels(ctx.containerId, gi)) return false;

        bool useGameInputMapping = false;
        if (gi.supportedInput & GameInput::v3::GameInputKindGamepad) {
            ctx.isGInputIG = true;
            ctx.isXInputIG = true; // Xbox-compatible via GameInput
            profile.name = ctx.driverFriendlyName.empty() ? "GameInput Gamepad" : ctx.driverFriendlyName;
            useGameInputMapping = true;
        } else if (gi.supportedInput & GameInput::v3::GameInputKindController) {
            profile.name = ctx.driverFriendlyName.empty() ? "GameInput Controller" : ctx.driverFriendlyName;
            useGameInputMapping = true;
        }
        
        if (useGameInputMapping) {
            // Xbox controllers via GameInput typically report Hat Switch with North=1 (One-Based)
            if (gi.supportedInput & GameInput::v3::GameInputKindGamepad) {
                profile.hatBase = HatBase::OneBased;
            } else {
                profile.hatBase = HatBase::ZeroBased;
            }

            BuildGameInputAxisMapping(ctx.containerId, profile, ctx.axisCaps);

            // ─── Better Button Mapping ───
            if (ctx.isXInputIG) {
                // 如果是 Xbox 设备，强制使用物理对应关系，
                // 避开 GameInput 语义索引 (A=2, Menu=0) 与硬件索引 (A=0, Menu=7) 的冲突。
                BuildXInputHIDButtonMap(profile);
            } 
            else if (!gi.buttonLabels.empty()) {
                BuildGameInputButtonMapping(gi, profile);
            } else {
                BuildDefaultButtonMap(profile);
            }
            return true;
        }
        return false;
    }
    std::string GetName() const override { return "GameInput Map"; }
};

class XInputIGStrategy : public IMappingStrategy {
public:
    bool BuildProfile(const MappingContext& ctx, ControllerProfile& profile) override {
        profile.name     = ctx.driverFriendlyName.empty() ? "XInput IG" : ctx.driverFriendlyName;
        profile.hatBase  = HatBase::ZeroBased;
        
        // 标准 Xbox HID 轴布局：
        // 0x30=LX, 0x31=LY, 0x32=LT(或合轴), 0x33=RX, 0x34=RY, 0x35=RT
        profile.axes     = {
            { 0x30, AxisRole::LeftStickX,  false },
            { 0x31, AxisRole::LeftStickY,  false },
            { 0x33, AxisRole::RightStickX, false },
            { 0x34, AxisRole::RightStickY, false },
        };

        bool hasZ = false, hasRz = false;
        for (const auto& cap : ctx.axisCaps) {
            USAGE u = cap.IsRange ? cap.Range.UsageMin : cap.NotRange.Usage;
            if (u == 0x32) hasZ = true;
            if (u == 0x35) hasRz = true;
        }

        if (hasZ && hasRz) {
            profile.axes.push_back({ 0x32, AxisRole::TriggerLeft,  false });
            profile.axes.push_back({ 0x35, AxisRole::TriggerRight, false });
        } else if (hasZ) {
            profile.axes.push_back({ 0x32, AxisRole::TriggerCombined, false });
        }

        profile.matchByAxisIndex = false;
        
        // 按钮映射
        BuildDefaultButtonMap(profile);
        if (profile.buttonMap.size() > 10) {
            profile.buttonMap[10] = CM_BTN_GUIDE; // Usage 11
        }

        return true;
    }
    std::string GetName() const override { return "XInput IG/Xbox"; }
};

class GenericHIDStrategy : public IMappingStrategy {
public:
    bool BuildProfile(const MappingContext& ctx, ControllerProfile& profile) override {
        profile.name    = ctx.driverFriendlyName.empty() ? "HID Gamepad" : ctx.driverFriendlyName;
        profile.hatBase = HatBase::ZeroBased;
        BuildHIDSemanticMapping(profile, ctx.axisCaps);
        BuildDefaultButtonMap(profile);
        return true;
    }
    std::string GetName() const override { return "Generic HID Semantic"; }
};

} // namespace

bool MappingStrategyFactory::BuildProfile(MappingMode mode, const MappingContext& ctx, ControllerProfile& profile, std::string& outMessage) {
    if (mode == MappingMode::Auto) {
        // 自动优先级探测系统

        // 0. Protocols (Switch Pro, special Xbox, etc. that have specialized handlers)
        ProtocolHandlerStrategy protoStrat;
        if (protoStrat.BuildProfile(ctx, profile)) {
            outMessage = "Using protocol handler: " + ctx.protocolHandler->GetProtocolName();
            return true;
        }

        // 1. Sony DS4/DS5 explicitly over game input (for PS layout support on PC)
        bool isSony = (ctx.vendorId == 0x054C && 
                      (ctx.productId == 0x05C4 || ctx.productId == 0x09CC || ctx.productId == 0x0CE6 || ctx.productId == 0x0DF2));
        if (isSony) {
            PlayStationStrategy psStrat;
            psStrat.BuildProfile(ctx, profile);
            outMessage = std::string(profile.name) + ": applying PlayStation HID axis layout.";
            return true;
        }

        // 2. GameInput Mapping System (Modern Microsoft API)
        GameInputStrategy giStrat;
        if (giStrat.BuildProfile(ctx, profile)) {
            outMessage = "GameInput assisted mapping applied.";
            return true;
        }

        // 3. XInput IG specific layout (Xbox 360 / One / Series)
        if (ctx.isXInputIG) {
            XInputIGStrategy xigStrat;
            xigStrat.BuildProfile(ctx, profile);
            outMessage = "XInput IG: using Xbox HID axis layout.";
            return true;
        }

        // 4. Default wrapper using HID semantics
        GenericHIDStrategy hidStrat;
        hidStrat.BuildProfile(ctx, profile);
        outMessage = "Using HID Usage semantic mapping.";
        return true;
    }
    
    // Explicit / Forced Selection Modes
    IMappingStrategy* strategy = nullptr;
    ProtocolHandlerStrategy protoStrat;
    PlayStationStrategy psStrat;
    GameInputStrategy giStrat;
    XInputIGStrategy xigStrat;
    GenericHIDStrategy hidStrat;

    switch (mode) {
        case MappingMode::ProtocolHandler: strategy = &protoStrat; break;
        case MappingMode::PlayStation:     strategy = &psStrat; break;
        case MappingMode::GameInput:       strategy = &giStrat; break;
        case MappingMode::XInputIG:        strategy = &xigStrat; break;
        case MappingMode::GenericHID:      strategy = &hidStrat; break;
        default: break;
    }

    if (strategy && strategy->BuildProfile(ctx, profile)) {
        outMessage = "Forced Mode applied: " + strategy->GetName();
        return true;
    }

    // When forcing fails, fallback safely to Generic Semantic
    hidStrat.BuildProfile(ctx, profile);
    outMessage = "Forced mode failed, fallback to Generic HID Semantic.";
    return true;
}
