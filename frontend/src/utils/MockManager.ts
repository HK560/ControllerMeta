/**
 * MockManager.ts
 * Generates interface-level mock data for various controller profiles.
 */

import { CM_BTN } from './GamepadButtons';
import type { ControllerLayout } from './buttonDetection';
import type { BackendMessage, GamepadDataPayload, IMUDataPayload, LogPayload, SteamStatusPayload, DeviceListPayload, DeviceInfo } from '../types/ipc';

export interface MockProfile extends DeviceInfo {
  deviceName: string;
  customName?: string;
  reportRate: number;
  latency: number;
  jitter: number;
  stickResolution: number;
  triggerResolution: number;
  layoutType: ControllerLayout;
  hasXInput: boolean;
  hasHID: boolean;
  hasDInput: boolean;
  hasMotion?: boolean;
  isSteam?: boolean;
  connected: boolean; // Added connected property
}

export const MOCK_PROFILES: Record<string, MockProfile> = {
  XBOX: {
    id: 'xbox',
    name: 'Xbox Controller (Mock)',
    deviceName: 'Xbox Wireless Controller',
    reportRate: 125,
    latency: 8,
    jitter: 0.5,
    stickResolution: 32768,
    triggerResolution: 255,
    layoutType: 'xbox',
    hasXInput: true,
    hasHID: true,
    hasDInput: false,
    connected: true
  },
  DUALSENSE: {
    id: 'dualsense',
    name: 'DualSense (Mock)',
    deviceName: 'Wireless Controller',
    reportRate: 1000,
    latency: 1,
    jitter: 0.1,
    stickResolution: 128,
    triggerResolution: 255,
    layoutType: 'playstation',
    hasXInput: false,
    hasHID: true,
    hasDInput: true,
    hasMotion: true,
    connected: true
  },
  DUALSENSE_EDGE: {
    id: 'dualsense_edge',
    name: 'DualSense Edge (Mock)',
    deviceName: 'DualSense Edge Wireless Controller',
    reportRate: 1000,
    latency: 1,
    jitter: 0.1,
    stickResolution: 128,
    triggerResolution: 255,
    layoutType: 'dse',
    hasXInput: false,
    hasHID: true,
    hasDInput: true,
    hasMotion: true,
    connected: true
  },
  SWITCH_PRO: {
    id: 'switch_pro',
    name: 'Switch Pro (Mock)',
    deviceName: 'Nintendo Switch Pro Controller',
    reportRate: 120,
    latency: 8.33,
    jitter: 0.2,
    stickResolution: 2048,
    triggerResolution: 1, // Digital
    layoutType: 'nintendo',
    hasXInput: false,
    hasHID: true,
    hasDInput: true,
    hasMotion: true,
    connected: true
  },
  STEAM_INPUT: {
    id: 'steam',
    name: 'Steam Deck (Mock)',
    deviceName: 'Steam Deck Controller',
    reportRate: 500,
    latency: 2,
    jitter: 0.1,
    stickResolution: 32768,
    triggerResolution: 255,
    layoutType: 'xbox',
    hasXInput: false,
    hasHID: false,
    hasDInput: false,
    isSteam: true,
    hasMotion: true,
    connected: true
  }
};

export class MockManager {
  private activeProfileId: string;
  private angle: number;
  private time: number;
  public running: boolean;
  private lastProfileId: string | null;

  constructor() {
    this.activeProfileId = MOCK_PROFILES.XBOX.id;
    this.angle = 0;
    this.time = 0;
    this.running = false;
    this.lastProfileId = null;
  }

  get currentProfile(): MockProfile {
    return Object.values(MOCK_PROFILES).find(p => p.id === this.activeProfileId) || MOCK_PROFILES.XBOX;
  }

  setActiveProfile(profileId: string): void {
    this.setActiveDevice(profileId);
  }

  setActiveDevice(profileId: string): void {
    const exists = Object.values(MOCK_PROFILES).some(p => p.id === profileId);
    if (exists) this.activeProfileId = profileId;
  }

  /** Returns a device_list message listing all mock profiles, with current selection. */
  getDeviceListMessage(): DeviceListPayload {
    return {
      type: 'device_list',
      devices: Object.values(MOCK_PROFILES).map(p => ({ id: p.id, name: p.name, connected: p.connected, layoutType: p.layoutType })),
      selectedId: this.activeProfileId,
    };
  }

  generateFrames(): BackendMessage[] {
    // 生成动画帧数据
    this.angle += 0.05;
    this.time++;

    const messages: BackendMessage[] = [];
    const profile = this.currentProfile;

    // 当切换到 Steam 设备或首次运行时，发送 steam_status
    if (this.activeProfileId !== this.lastProfileId) {
       messages.push({
         type: 'steam_status',
         available: profile.isSteam || false,
         isSteamBuild: profile.isSteam || false,
       } as SteamStatusPayload);
       this.lastProfileId = this.activeProfileId;
    }

    const numSamples = Math.ceil(profile.reportRate / 60);
    const leftStick: { x: number; y: number; t: number }[] = [];
    const rightStick: { x: number; y: number; t: number }[] = [];

    for (let i = 0; i < numSamples; i++) {
        const subAngle = this.angle + (i * 0.01);

        let rx: number, ry: number, lx: number, ly: number;

        // 不同设备的摇杆运动轨迹不同
        if (profile.id === 'dualsense' || profile.id === 'dualsense_edge' || profile.id === 'steam') {
            const radius = 0.9 + Math.sin(this.time * 0.05) * 0.05;
            lx = Math.cos(subAngle) * radius;
            ly = Math.sin(subAngle) * radius;
            rx = Math.sin(subAngle * 0.5) * 0.8;
            ry = Math.cos(subAngle * 0.8) * 0.8;
        } else if (profile.id === 'switch_pro') {
            const radius = 0.8;
            lx = Math.cos(subAngle) * radius;
            ly = Math.sin(subAngle) * radius;
            // 量化到Switch Pro的分辨率
            lx = Math.round(lx * 127) / 127;
            ly = Math.round(ly * 127) / 127;
            rx = Math.sin(subAngle * 0.6) * 0.7;
            ry = Math.cos(subAngle * 0.9) * 0.7;
            rx = Math.round(rx * 127) / 127;
            ry = Math.round(ry * 127) / 127;
        } else {
            // Xbox默认配置
            const radius = 0.7 + Math.sin(this.time * 0.02) * 0.25;
            lx = Math.cos(subAngle) * radius;
            ly = Math.sin(subAngle) * radius;
            rx = Math.sin(subAngle * 0.7) * 0.5;
            ry = Math.sin(subAngle * 1.4) * 0.4;
        }

        // 添加抖动噪声
        const jitterVal = profile.jitter * 0.01;
        lx += (Math.random() - 0.5) * jitterVal;
        ly += (Math.random() - 0.5) * jitterVal;
        rx += (Math.random() - 0.5) * jitterVal;
        ry += (Math.random() - 0.5) * jitterVal;

        leftStick.push({ x: lx, y: ly, t: performance.now() + (i * (1000 / profile.reportRate)) });
        rightStick.push({ x: rx, y: ry, t: performance.now() + (i * (1000 / profile.reportRate)) });
    }

    // 扳机模拟
    const triggerL = profile.triggerResolution > 1
        ? Math.floor((Math.sin(this.time * 0.03) + 1) * (profile.triggerResolution / 2))
        : (Math.sin(this.time * 0.1) > 0 ? 255 : 0);

    const triggerR = profile.triggerResolution > 1
        ? Math.floor((Math.cos(this.time * 0.04) + 1) * (profile.triggerResolution / 2))
        : (Math.cos(this.time * 0.15) > 0 ? 255 : 0);

    // 按钮序列动画 (支持根据手柄特性模拟静音键、Fn 与背部拨片键)
    const buttonSequence = [
      CM_BTN.A, CM_BTN.B, CM_BTN.X, CM_BTN.Y,
      CM_BTN.LB, CM_BTN.RB, CM_BTN.START, CM_BTN.BACK,
      CM_BTN.L3, CM_BTN.R3, CM_BTN.UP, CM_BTN.DOWN, CM_BTN.LEFT, CM_BTN.RIGHT
    ];
    if (profile.id === 'dualsense_edge') {
      buttonSequence.push(
        CM_BTN.MUTE,
        CM_BTN.EXTRA_1,
        CM_BTN.EXTRA_2,
        CM_BTN.PADDLE_1,
        CM_BTN.PADDLE_2
      );
    } else if (profile.id === 'dualsense') {
      buttonSequence.push(CM_BTN.MUTE);
    }
    const buttonIndex = Math.floor(this.time / 30) % buttonSequence.length;
    const isPressed = (this.time % 30) < 15;
    const buttons = isPressed ? buttonSequence[buttonIndex] : 0;

    // 创建调试轴信息（模拟HID原始数据）
    const createDebugAxis = (p: number, u: number, val: number, role: string, bits = 16) => {
      const max = (1 << bits) - 1;
      const raw = Math.floor((val + 1) / 2 * max);
      return {
        page: p,
        usage: u,
        raw: raw,
        norm: val,
        min: 0,
        max: max,
        bits: bits,
        role
      };
    };

    const gamepadData: GamepadDataPayload = {
      type: 'gamepad_data',
      connected: true,
      deviceName: profile.deviceName,
      customName: profile.customName,
      profileName: profile.deviceName,
      layoutType: profile.layoutType,
      reportRate: profile.reportRate + (Math.random() - 0.5) * (profile.reportRate * 0.02),
      latency: profile.latency + (Math.random() - 0.5) * profile.jitter,
      jitter: profile.jitter + (Math.random() - 0.5) * 0.05,
      buttons: buttons,
      triggerL: triggerL,
      triggerR: triggerR,
      hidActive: profile.hasHID,
      xinputActive: profile.hasXInput,
      dinputActive: profile.hasDInput,
      steamInputType: profile.isSteam ? 'Steam Deck' : '',
      batteryPercent: (profile.connected && (profile.id === 'dualsense' || profile.id === 'dualsense_edge')) ? 85 : -1,
      batteryCharging: false,
      hasIMU: profile.hasMotion || false,
      hasAdaptiveTriggers: profile.id === 'dualsense' || profile.id === 'dualsense_edge',
      triggerStopL: profile.id === 'dualsense_edge' ? 1 : undefined,
      triggerStopR: profile.id === 'dualsense_edge' ? 2 : undefined,
      touchpad: (() => {
        if (profile.id !== 'dualsense' && profile.id !== 'dualsense_edge') return undefined;
        const t1Active = true;
        const t2Active = (this.time % 300) < 200;
        const t1X = Math.floor(960 + Math.sin(this.time * 0.03) * 600);
        const t1Y = Math.floor(540 + Math.cos(this.time * 0.04) * 350);
        const t2X = Math.floor(960 - Math.cos(this.time * 0.05) * 500);
        const t2Y = Math.floor(540 - Math.sin(this.time * 0.06) * 300);
        return [
          { active: t1Active, id: 0x0A, x: t1X, y: t1Y },
          { active: t2Active, id: 0x0D, x: t2X, y: t2Y }
        ];
      })(),
      leftStick: leftStick,
      rightStick: rightStick,
      debugAxes: [
        createDebugAxis(0x01, 0x30, leftStick[numSamples-1].x, 'LeftStickX'), // X
        createDebugAxis(0x01, 0x31, leftStick[numSamples-1].y, 'LeftStickY'), // Y
        createDebugAxis(0x01, 0x32, rightStick[numSamples-1].x, 'RightStickX'), // Z
        createDebugAxis(0x01, 0x35, rightStick[numSamples-1].y, 'RightStickY'), // Rz
        createDebugAxis(0x01, 0x33, (triggerL / 127.5) - 1, 'TriggerLeft', 8),   // Rx
        createDebugAxis(0x01, 0x34, (triggerR / 127.5) - 1, 'TriggerRight', 8)    // Ry
      ]
    };
    messages.push(gamepadData);

    // 模拟 IMU 数据 (Gyro/Accel)
    if (profile.hasMotion) {
        const imuSamples: { gx: number; gy: number; gz: number; ax: number; ay: number; az: number; t: number }[] = [];
        const tStart = performance.now();
        const imuRate = 250; // 250Hz IMU
        const samplesPerFrame = Math.ceil(imuRate / 60);
        
        for (let j = 0; j < samplesPerFrame; j++) {
            const t = tStart + (j * (1000 / imuRate));
            const subTime = (this.time / 60) + (j * 0.004);
            
            // 陀螺仪：模拟一个缓速旋转 (单位 dps)
            const gx = Math.sin(subTime * 2) * 50; 
            const gy = Math.cos(subTime * 3) * 30;
            const gz = Math.sin(subTime * 1.5) * 10;
            
            // 加速度计：模拟重力 (单位 G)
            // 基础重力在 Z 轴 (平放)
            const ax = Math.sin(subTime * 0.5) * 0.1;
            const ay = Math.cos(subTime * 0.5) * 0.1;
            const az = 1.0 + (Math.random() - 0.5) * 0.02; // 稍微有点地噪
            
            imuSamples.push({ gx, gy, gz, ax, ay, az, t });
        }
        
        messages.push({
            type: 'imu_data',
            samples: imuSamples
        } as IMUDataPayload);
    }

    // 模拟系统日志
    if (this.time % 300 === 1) {
       messages.push({
         type: 'log',
         level: 'info',
         message: `Mock: ${profile.deviceName} is performing optimally.`
       } as LogPayload);
    }
    if (this.time % 1000 === 500) {
       messages.push({
         type: 'log',
         level: 'warn',
         message: `Mock: Simulated jitter spike detected (${(profile.jitter * 2).toFixed(2)}ms)`
       } as LogPayload);
    }

    return messages;
  }
}

