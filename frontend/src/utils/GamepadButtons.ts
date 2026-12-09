/**
 * GamepadButtons.ts
 * Frontend definitions for ControllerMeta Unified Button Masks 
 * Maps directly to backend `include/GamepadButtons.h` CM_BTN_* values.
 */

export const CM_BTN = {
  UP:         1 << 0,
  DOWN:       1 << 1,
  LEFT:       1 << 2,
  RIGHT:      1 << 3,
  START:      1 << 4,  // Options / Menu
  BACK:       1 << 5,  // Share / View
  L3:         1 << 6,  // Left Stick Click
  R3:         1 << 7,  // Right Stick Click
  LB:         1 << 8,  // L1 / L
  RB:         1 << 9,  // R1 / R
  GUIDE:      1 << 10, // PS / Xbox Home
  TOUCHPAD:   1 << 11, // PS Touchpad Click
  A:          1 << 12, // Cross (PS) / B (Nintendo) / A (Xbox)
  B:          1 << 13, // Circle (PS) / A (Nintendo) / B (Xbox)
  X:          1 << 14, // Square (PS) / Y (Nintendo) / X (Xbox)
  Y:          1 << 15, // Triangle (PS) / X (Nintendo) / Y (Xbox)

  // Reserved for future expansion (Paddles, Extra bumpers, etc.)
  PADDLE_1:   1 << 16,
  PADDLE_2:   1 << 17,
  PADDLE_3:   1 << 18,
  PADDLE_4:   1 << 19,
  EXTRA_1:    1 << 20, // e.g. M1
  EXTRA_2:    1 << 21, // e.g. M2
  MUTE:       1 << 22, // DualSense Mute button
} as const;

export type CM_BTN_TYPE = typeof CM_BTN;
export type CM_BTN_KEY = keyof CM_BTN_TYPE;
