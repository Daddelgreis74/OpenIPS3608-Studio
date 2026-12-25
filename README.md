# OpenIPS3608 Studio & Open-Source Firmware ⚡

[![Build & Release](https://github.com/Daddelgreis74/OpenIPS3608-Studio/actions/workflows/build-and-release.yml/badge.svg)](https://github.com/Daddelgreis74/OpenIPS3608-Studio/actions/workflows/build-and-release.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%20x64-brightgreen.svg)]()
[![MCU: AT32F415CCT7](https://img.shields.io/badge/MCU-AT32F415CCT7-orange.svg)](firmware/README.md)
[![Electron: v45](https://img.shields.io/badge/Electron-v45-cyan.svg)](https://www.electronjs.org/)

Unified monorepo containing both:
1. **OpenIPS3608 Studio (`v2.0.0`)** — Modern Windows Desktop Control Suite for the **FNIRSI IPS3608** Programmable DC Power Supply (0–36 V / 0–8.2 A).
2. **OpenIPS3608 Open-Source Firmware (`v1.0.0`, [`firmware/`](firmware/README.md))** — Clean-room bare-metal C firmware for the Artery `AT32F415CCT7` with a pro obsidian/graphite UI, anti-aliased fonts, live mini-scope, standalone thermal short-circuit pulser, and 100% USB-CDC compatibility with OpenIPS3608 Studio.

---

## 🖥️ Studio App Highlights (`v2.0.0`)

- **🛡️ Rock-Solid Serial Engine:** Seamless USB-CDC auto-detection & reconnection (distinguishes IPS3608 from other `2E3C:5740` devices such as OpenDWS-200).
- **📊 60 FPS Live Oscilloscope:** Dual-trace real-time canvas graph plotting Voltage (Cyan) and Current (Emerald Green) with dynamic auto-scaling.
- **🔥 Thermal Short-Circuit Pulser:** Dedicated `Pulser` tab with Ramp & Square waveforms to pulse faulty components for thermal camera inspection.
- **🔁 Sweep & Sequencer:** Automated voltage/current sweeps and programmable multi-step test sequences with cycle limits & auto-off.
- **🚨 Dynamic Protection Controls:** Read/write hardware thresholds for OVP, OCP, OPP, OTP, and LVP with real-time trip badges.
- **🎛️ Hardware Presets (M1–M6) & Controls:** Instant recall/save for device preset slots, display brightness, buzzer volume, capacity/energy metering reset, and 1-click USB Bootloader entry.
- **📝 CSV Data Logger & Multi-Language UI:** Export recorded telemetry sessions to CSV; full **DE / EN / FR** interface.

---

## 🔧 Open-Source Firmware Highlights (`v1.0.0`)

- **Pure Bare-Metal C (Zero FPU / `VFP_COUNT=0`):** Built for Artery `AT32F415CCT7` (`-mfloat-abi=soft`, `-nostdlib`, ~32 KB / 14.5% of the 222 KB app flash).
- **Calibrated Closed-Loop Control:** Uses the read-only 3-segment factory calibration at `0x0803F000–0x0803FFFF`, 10-step soft-start, anti-windup trim, and hardware fault monitoring (`OVP/OCP/SCP`).
- **Obsidian/Graphite Pro UI (`320×240` ST7789V):** Native 2-bit anti-aliased DIN/Bahnschrift fonts, rounded cards & status pills, live level bars, active-digit underline cursor, and flicker-free differential updates.
- **Connected Live Mini-Scope:** Auto-scaled dual-trace waveform with connected vertical spans for crisp ramp & square edges.
- **Standalone Thermal Pulser & Menu:** On-device Ramp/Square pulser, DE/EN settings menu, M1–M6 preset loading, and 2-stage accelerated key repeat.
- **Persistent Settings & Safe Flashing:** CRC32-protected settings page at `0x0803E000` (separate from factory calibration). Drag-and-drop flashing via the stock USB-MSC bootloader with instant rollback to original firmware anytime.
- **100% Studio Compatible:** Implements the `0xF1/0xF0` USB-CDC protocol (`OVP/OCP/OPP/OTP/LVP`, `maxLimits`, Ah/Wh metering reset, `M1–M6`, bootloader trigger).

See [`firmware/README.md`](firmware/README.md) for controls, flash map, flashing instructions, and build details.

---

## 📦 Download & Installation

Download the latest artifacts directly from [GitHub Releases](https://github.com/Daddelgreis74/OpenIPS3608-Studio/releases):

- **Studio Installer:** `OpenIPS3608.Studio.Setup.<version>.exe`
- **Studio Portable:** `OpenIPS3608-Studio-Portable-<version>.exe`
- **Open-Source Firmware:** `IPS3608_OpenFW.bin` / `IPS3608_OpenFW.hex` (+ `SHA256SUMS.txt`)

> Both Studio binaries and firmware images are automatically built, verified (`npm test`, `VFP_COUNT=0`, `verify_bin.js`), and published via GitHub Actions on every `v*` tag.

---

## 🛠️ Development & Building from Source

```bash
# Clone the repository
git clone https://github.com/Daddelgreis74/OpenIPS3608-Studio.git
cd OpenIPS3608-Studio

# Studio App
npm ci
npm test
npm start

# Firmware (requires arm-none-eabi-gcc & make)
make -C firmware
node firmware/scripts/verify_bin.js firmware/build/IPS3608_OpenFW.bin
```

---

## 📄 License

This project is open-source under the [MIT License](LICENSE).
