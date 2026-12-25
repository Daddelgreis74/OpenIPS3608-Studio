# OpenIPS3608 Open-Source Firmware (`v1.1.0`)

Clean-room bare-metal C firmware for the **FNIRSI IPS3608** programmable DC power supply (**Artery `AT32F415CCT7`**, ARM Cortex-M4 without hardware FPU, 256 KB Flash, 32 KB SRAM).

Built with `-mfloat-abi=soft -nostdlib -Wall -Wextra -Werror` and verified to contain **zero VFP/FPU instructions** (`VFP_COUNT=0`).

---

## Flash Memory Layout (256 KB)

| Address Range | Size | Purpose | Protection |
| :--- | :--- | :--- | :--- |
| `0x08000000 – 0x080067FF` | `26 KB` | Stock USB-MSC Bootloader | Untouched |
| `0x08006800 – 0x0803DFFF` | `222 KB` | **OpenIPS3608 Firmware App** | Linker limit (`at32f415cct7_app.ld`) |
| `0x0803E000 – 0x0803EFFF` | `4 KB` | OpenFW Settings (Magic `0x4F495053`, CRC32) | Auto-saved while output is OFF |
| `0x0803F000 – 0x0803FFFF` | `4 KB` | Factory Calibration (`0x0803FC00`) | **Strictly read-only** |

---

## Features (`v1.1.0`)

- **SW3518S USB-A / USB-C Fast-Charger Telemetry & Control (`PC2=SCL`, `PB7=SDA`, `0x3C`):**
  - Live voltage, USB-C current, USB-A current, total power, active port status, and protocol readout (`5V`, `QC2.0/3.0`, `FCP`, `SCP`, `PD-FIX`, `PD-PPS`, `PE1.1/2.0`, `AFC`, `SFCP`).
  - Selectable charging mode (`AUTO 20V`, `5V SAFE`, `PD 9V`, `PD 12V`, `PD 20V`), max current limit (`0.50–3.00 A`), and PD Hard Reset / renegotiation — persisted in flash and exposed via OpenFW registers `0xE4`/`0xE5` for OpenIPS3608 Studio.

- **Closed-Loop Buck Control:** 10-step soft-start, PB0 latch reset, anti-windup trim (`±600` with settle guard), 3-segment factory calibration support, and hardware fault monitoring (`OVP / OCP / SCP`).
- **Pro Obsidian/Graphite UI (`320×240` ST7789V @ 18 MHz SPI2):**
  - Native 2-bit anti-aliased fonts (`Bahnschrift Bold` `24×32`, `12×16`, `8×11` with native `°` symbol).
  - Rounded cards & status pills (`ON` / `OFF` / `OVP` / `OCP` / `OPP` / `OTP` / `SCP`), `CV`/`CC` and `LOCAL`/`USB`/`PC`/`PULSER` micro-pills.
  - Standby zeroing (`< 0.25 V` when OFF → `00.00 V`, idle `< 30 mA` → `0.00 A`).
  - Horizontal V/I meter bars, active-digit underline cursor, and full differential caching (0% flicker).
  - Clean ST7789V `SWRESET` + `SPI2/TMR4` reset and delayed backlight enable (eliminates post-flash white screen).
- **Connected Live Mini-Scope:** Auto-scaled dual-trace waveform with connected vertical spans and cached Y-axis max-scale labels.
- **Standalone Thermal Short-Circuit Pulser:** On-device Ramp & Square waveforms with configurable voltage, current limit, rise/pulse time, and fall/pause time.
- **Localized Settings Menu (DE / EN):** Pulser, USB Charger, Language, Buzzer, Preset Loader (`M1–M6`), Diagnostics footer toggle, and USB-Bootloader entry.
- **Full Studio Compatibility:** Implements the `0xF1/0xF0` USB-CDC protocol (`VID 0x2E3C / PID 0x5740`) including protection limits (`OVP/OCP/OPP/OTP/LVP`), `maxLimits`, `M1–M6` presets, brightness, buzzer, Ah/Wh metering reset (`0x00`/`0x02`), and bootloader command (`CMD_15`).

---

## Front-Panel Controls

| Control | Pin | Scope View | Menu / Pulser View |
| :--- | :--- | :--- | :--- |
| **`UP` (K1)** | `PB3` | Increase active setpoint (accelerated hold) | Move cursor up |
| **`DOWN` (K2)** | `PB5` | Decrease active setpoint (accelerated hold) | Move cursor down |
| **`LEFT` (K3)** | `PC12` | Coarser step (`1.00 / 0.10 / 0.01`) | Decrease / toggle value |
| **`RIGHT` (K4)** | `PC13` | Finer step (`1.00 / 0.10 / 0.01`) | Increase / toggle value |
| **`V/A` (K5)** | `PB4` | Switch active field (`U-SET` / `I-SET`) | — |
| **`RUN/STOP` (K6)** | `PC15` | Toggle output ON/OFF (clears fault) | Start/stop Pulser |
| **`BACK` (K7)** | `PC14` | Short: open Menu · **Hold 2 s: USB Bootloader** | Return to Scope |
| **`Encoder`** | `PC7/PC8` | Adjust active setpoint | Scroll Menu / adjust Pulser |
| **`ENC_SW` (K8)** | `PC9` | Cycle step size | Activate menu item / adjust Pulser |

---

## Flashing & Stock Rollback

The IPS3608 includes a permanent USB Mass-Storage bootloader (`0x08000000–0x080067FF`):

1. Enter bootloader mode either by clicking **Bootloader** in **OpenIPS3608 Studio**, holding **`BACK` (K7)** for 2 seconds, or powering on while holding the top key.
2. Connect the IPS3608 to your PC via USB — a removable drive appears.
3. Copy `IPS3608_OpenFW.bin` onto the bootloader drive.
4. Wait for the copy to complete; the device boots straight into OpenIPS3608 FW `v1.0.0`.

**Rollback to stock firmware:** Repeat the same drag-and-drop process with the official vendor `.bin` image. Both the bootloader and factory calibration remain intact.

---

## Building

Every push to `main` and every `v*` tag automatically compiles and verifies the firmware on GitHub Actions ([`.github/workflows/build-and-release.yml`](../.github/workflows/build-and-release.yml)).

To build locally (requires `arm-none-eabi-gcc`, `binutils-arm-none-eabi`, `make`, and Node.js):

```bash
make -C firmware
node firmware/scripts/verify_bin.js firmware/build/IPS3608_OpenFW.bin
```

To regenerate the 2-bit anti-aliased font header (`src/ui_fonts.h`) on Windows:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File firmware/scripts/gen_fonts.ps1
```

Hardware pinout and register documentation: [`docs/HARDWARE_PINOUT.md`](docs/HARDWARE_PINOUT.md).
