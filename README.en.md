[简体中文](README.md) | English

# ControllerMeta

> A high-precision, low-latency gamepad diagnostic, testing, and configuration tool for Windows.

ControllerMeta is built with a hybrid **C++20 / Win32 native backend + embedded WebView2 + Vue 3 (Vite + Tailwind CSS v4) SPA frontend** architecture. The native backend captures high-frequency controller input via Windows Raw Input, Direct HID, Microsoft GameInput, and XInput, while the frontend provides microsecond-level latency telemetry, stick trajectory & deadzone visualization, button/trigger inspection, curve editing, and transparent OBS / desktop overlays.

---

## Key Features

- **Multi-Protocol Hardware Acquisition**
  - **Raw Input & Direct HID**: Native protocol handlers for DualSense (PS5), DualSense Edge, DualShock 4 (PS4), Switch Pro / Joy-Con, plus generic HID fallback. Dedicated high-priority Direct HID polling thread with an ultra-light **Stats-Only** mode for 1000Hz–8000Hz devices.
  - **Microsoft GameInput & XInput**: Supports modern GameInput (polling & callback modes, quad-motor rumble) and XInput slot pairing / cross-protocol trigger assists.
  - **Device Filtering & Recognition Modes**: Block unwanted interfaces/containers and toggle between unified or protocol-split recognition.
- **Professional Telemetry & Diagnostics**
  - **Polling Rate (Hz), Latency (ms) & Jitter**: QPC (`QueryPerformanceCounter`) timestamps with both Mean (Legacy) and Median/MAD (Decent) statistical pipelines.
  - **Stick Plot & Resolution Analysis**: High-FPS Canvas rendering, pan/zoom, circularity error measurement, step resolution stats, and a dedicated inner-deadzone measurement tool.
  - **Trigger & Button Inspection**: Per-packet 256-step trigger sampling, D-pad crosstalk checks, and input logs.
  - **3D Motion Visualization**: Madgwick AHRS sensor fusion paired with Three.js WebGL rendering.
- **Stick Curve Tool**
  - Bidirectional Bezier and polyline fitting, adaptive sampling, and inner/outer deadzone compression.
  - Supports local curve libraries and optional remote JSON / community endpoints (can be fully disabled via env vars for offline builds).
- **Transparent Overlay System (OBS & Desktop Windows)**
  - Embedded loopback HTTP/SSE server (`OverlayServer`) for zero-overhead OBS Browser Source capture.
  - Independent always-on-top transparent desktop overlays and standalone tool windows.

---

## Repository Structure

```text
src/                      # C++20 / Win32 native backend source
include/                  # C++ headers, protocol interfaces, and data pipeline
frontend/                 # Vue 3 + Vite + TypeScript + Tailwind CSS v4 SPA
scripts/                  # Build, resource embedding, and automated verification scripts
docs/                     # Build guide, architecture, protocol specs, and design docs
```

See [ARCHITECTURE.md](ARCHITECTURE.md) for the full module topology and data flow.

---

## Quick Start (Build from Source)

### Prerequisites

- **OS**: Windows 10 (1809+) or Windows 11
- **Toolchain**: Visual Studio 2022 or Visual Studio 2026 with *Desktop development with C++* and Windows 10/11 SDK
  - Default platform toolset is `v145` (VS 2026); pass `-PlatformToolset v143` on VS 2022
- **Frontend**: Node.js `>= 22.12.0` and `pnpm` 10
- **Scripting & Tests**: PowerShell 7 (`pwsh`), Python `3.10+`
- **Native Dependencies**: NuGet restore (`Microsoft.Web.WebView2`, `Microsoft.GameInput`, `WebView2.Runtime.X64`) via Visual Studio or `nuget.exe` CLI

### Full Verification & Single-File Release Build

```powershell
# Runs: pnpm install -> frontend tests -> typecheck & Vite build -> NuGet restore -> backend tests -> MSBuild Release|x64
pwsh -NoProfile -File scripts\verify.ps1

# On Visual Studio 2022 (v143 toolset)
pwsh -NoProfile -File scripts\verify.ps1 -PlatformToolset v143
```

### Development Mode (Hot Reload)

```powershell
# 1. Start the Vite dev server (default: http://localhost:5173)
pnpm -C frontend install
pnpm -C frontend run dev

# 2. Open ControllerMeta.slnx in Visual Studio, run NuGet Restore,
#    select Debug | x64, and press F5.
```

> Detailed build options, offline `.env` configuration, standalone MSBuild instructions, and troubleshooting are documented in **[docs/build.md](docs/build.md)** (Chinese).

---

## License

- This project is licensed under the **[GNU General Public License v3.0 (GPL-3.0)](LICENSE)**.
- The public repository contains the standalone open-source desktop client. Proprietary Steamworks SDK headers and binaries are excluded; standard builds compile with the no-op `SteamServiceNull` facade without any Steam dependency.
