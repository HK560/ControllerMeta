#pragma once
#include <stdint.h>

// ControllerMeta Unified Button Masks
// 32-bit mask to support future expansions (e.g. paddles, extra system buttons)
enum CMButtonMask : uint32_t {
    CM_BTN_UP         = 1 << 0,
    CM_BTN_DOWN       = 1 << 1,
    CM_BTN_LEFT       = 1 << 2,
    CM_BTN_RIGHT      = 1 << 3,
    CM_BTN_START      = 1 << 4,
    CM_BTN_BACK       = 1 << 5,
    CM_BTN_L3         = 1 << 6,
    CM_BTN_R3         = 1 << 7,
    CM_BTN_LB         = 1 << 8,
    CM_BTN_RB         = 1 << 9,
    CM_BTN_GUIDE      = 1 << 10,
    CM_BTN_TOUCHPAD   = 1 << 11,
    CM_BTN_A          = 1 << 12, // Cross (PS) / B (Nintendo)
    CM_BTN_B          = 1 << 13, // Circle (PS) / A (Nintendo)
    CM_BTN_X          = 1 << 14, // Square (PS) / Y (Nintendo)
    CM_BTN_Y          = 1 << 15, // Triangle (PS) / X (Nintendo)

    // Reserved for future expansion (Paddles, Extra bumpers, etc.)
    CM_BTN_PADDLE_1   = 1 << 16,
    CM_BTN_PADDLE_2   = 1 << 17,
    CM_BTN_PADDLE_3   = 1 << 18,
    CM_BTN_PADDLE_4   = 1 << 19,
    CM_BTN_EXTRA_1    = 1 << 20, // e.g. M1
    CM_BTN_EXTRA_2    = 1 << 21, // e.g. M2
    CM_BTN_MUTE       = 1 << 22, // DualSense Mute button
};
